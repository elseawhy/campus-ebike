#include "RentalManagement.h"
#include "Query.h"
#include "Settings.h"
#include "UserManagement.h"
#include "Util.h"
#include "bike/BikeManagement.h"

using namespace std;

static string formatDuration(long long seconds) {
    return to_string(seconds / 3600) + "h " + to_string((seconds % 3600) / 60) + "m " + to_string(seconds % 60) + "s";
}

static string formatPricingTier(double discountPercent, const string& suffix) {
    return (discountPercent >= 0.0) ? ("Pricing Tier    : Student (" + Util::formatNumber(discountPercent, -1) + "% " + suffix + ")\n") : "Pricing Tier    : Standard (Non-Student)\n";
}

static string formatCostBreakdown(double hourlyRate, const RentalManagement::RentalCost& cost, double discountPercent, const string& totalLabel) {
    return "Standard Rate    : RM " + Util::formatNumber(hourlyRate) + " / hour\nStandard Charge  : RM " + Util::formatNumber(cost.standardFee) + "\n"
           + (discountPercent >= 0.0 ? ("Student Discount : -RM " + Util::formatNumber(cost.discount) + " (" + Util::formatNumber(discountPercent, -1) + "% off)\n") : "")
           + string(60, '-') + "\n" + totalLabel + ": RM " + Util::formatNumber(cost.totalPayable) + "\n";
}

static int createRental(int bikeID) {
    mysqlpp::Transaction transaction(Database::conn);
    mysqlpp::StoreQueryResult userResult = Database::query("SELECT Role FROM USER WHERE UserID = %0 AND DeletionDate IS NULL FOR UPDATE;", Database::currentUserID);
    if (userResult.empty()) return -1;
    if (Database::execute("UPDATE BIKE SET State = 'I' WHERE BikeID = %0 AND State = 'A' AND NOT EXISTS (SELECT 1 FROM RENTAL WHERE UserID = %1 AND EndTime IS NULL);", bikeID, Database::currentUserID).rows() == 0) return 0;
    int newRentalID = static_cast<int>(Database::execute(
        R"(INSERT INTO RENTAL (UserID, BikeID, DiscountID, RateID, StartTime) VALUES (%0, %1,
        CASE WHEN %2q = 'S' THEN (SELECT DiscountID FROM DISCOUNT_HISTORY WHERE EndDate IS NULL ORDER BY StartDate DESC, DiscountID DESC LIMIT 1) END,
        (SELECT rh.RateID FROM BIKE b JOIN RATE_HISTORY rh ON b.ModelID = rh.ModelID WHERE b.BikeID = %1 AND rh.EndDate IS NULL ORDER BY rh.StartDate DESC, rh.RateID DESC LIMIT 1), NOW());)",
        Database::currentUserID, bikeID, userResult[0]["Role"].at(0)).insert_id());
    transaction.commit();
    return newRentalID;
}

static long long returnBike(int rentalID, int dropOffStationID) {
    mysqlpp::Transaction transaction(Database::conn);
    if (int slotStatus = Query::checkLocationCapacity(dropOffStationID); slotStatus < 0) return slotStatus;
    if (Database::execute("UPDATE RENTAL r JOIN BIKE b ON r.BikeID = b.BikeID SET r.EndTime = NOW(), b.LocationID = %0, b.State = 'L' WHERE r.RentalID = %1 AND r.EndTime IS NULL AND b.State = 'I';",
                   dropOffStationID, rentalID).rows() == 0) return 0;
    long long elapsedSeconds = Database::query("SELECT GREATEST(0, TIMESTAMPDIFF(SECOND, StartTime, EndTime)) FROM RENTAL WHERE RentalID = %0;", rentalID)[0][0];
    transaction.commit();
    return elapsedSeconds + 1;
}

static int markBikeStolen(int rentalID, int bikeID, int banUserID) {
    mysqlpp::Transaction transaction(Database::conn);
    if (Database::execute(R"(UPDATE RENTAL r JOIN BIKE b ON r.BikeID = b.BikeID SET r.EndTime = NOW(), r.IsStolen = 1, b.State = 'S', b.DeletionReason = NULL, b.DeletionDate = NOW()
                   WHERE r.RentalID = %0 AND r.BikeID = %1 AND r.EndTime IS NULL AND b.State = 'I' AND TIMESTAMPDIFF(SECOND, r.StartTime, NOW()) >= %2;)",
                   rentalID, bikeID, static_cast<long long>(Settings::stolenHours) * 3600LL).rows() == 0) return 0;
    bool banned = (banUserID != 0) && Query::deactivateUserInTx(banUserID, "Banned for stealing Bike #" + to_string(bikeID) + " (Rental #" + to_string(rentalID) + ")");
    transaction.commit();
    return banned ? 2 : 1;
}

void RentalManagement::handleRental() {
    mysqlpp::StoreQueryResult activeResult;
    if (!verifySession() || !runQuery(activeResult, "Failed to verify rental state", Query::getRentalDetails, 0)) return;
    if (activeResult.empty()) {
        while (verifySession()) {
            string locationName;
            int locationID = BikeManagement::selectLocation(locationName, "Rent a Bike - Select Pick-up Location");
            if (locationID <= 0) return;

            string bikeListTitle = "Available Bikes at " + locationName;
            for (bool bikesNeedRefresh = true; ; ) {
                if (!verifySession()) return;
                Util::PageChoice bikePage = paginate(bikesNeedRefresh, activeResult,
                    { bikeListTitle, "Select Bike", 3, "No available bikes currently at this location." },
                    R"(SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', CONCAT('RM ', FORMAT(COALESCE(r.HourlyRate, 0.00), 2)) AS 'Rate (RM/hr)',
                    COALESCE(r.HourlyRate, 0.00) AS RawHourlyRate FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID
                    LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL
                    WHERE b.LocationID = %0 AND b.State = 'A' ORDER BY b.BikeID ASC;)", locationID);
                if (bikePage.id <= 0 || bikePage.rowIndex < 0) break;
                if (!verifySession()) return;

                int bikeID = bikePage.id, rentalID = 0;
                string modelName = string(activeResult[bikePage.rowIndex]["Model Name"]);
                double hourlyRate = static_cast<double>(activeResult[bikePage.rowIndex]["RawHourlyRate"]), activeDiscount = 0.0;
                bool isStudent = (Database::currentRole == 'S');
                if (isStudent && !runQuery(activeDiscount, "Failed to load student discount", Query::getActiveDiscount, 0.0)) continue;

                if (!Util::confirm("Rental Checkout Confirmation",
                        "Pick-up Location: " + locationName + "\nSelected Bike   : #" + to_string(bikeID) + " (" + modelName + ")\nStandard Rate   : RM " + Util::formatNumber(hourlyRate) + " / hour\n"
                        + formatPricingTier(isStudent ? activeDiscount : -1.0, "Discount Eligible!")
                        + (isStudent ? ("Discounted Rate : RM " + Util::formatNumber(calculateCost(3600, hourlyRate, activeDiscount).totalPayable) + " / hour\n") : ""),
                        "Confirm checkout and start rental? (y/n): ", 60)) {
                    Util::showMessage("Rental checkout cancelled.");
                    continue;
                }

                if (!runQuery(rentalID, "Failed to start rental session", createRental, bikeID)) continue;
                if (rentalID < 0) return;
                if (rentalID == 0) {
                    Util::showMessage("[ERROR] Bike #" + to_string(bikeID) + " is no longer available or you already have an active rental.");
                    bikesNeedRefresh = true;
                    continue;
                }
                Util::clearPageState(bikeListTitle);
                Util::showCard("Rental Session Started",
                    "Rental ID       : #" + to_string(rentalID) + "\nBike ID         : #" + to_string(bikeID) + " (" + modelName + ")\nPick-up Location: " + locationName
                    + "\nStatus          : In Use ('I')\n" + string(60, '-') + "\n"
                    + (isStudent ? ("[INFO] Student discount (" + Util::formatNumber(activeDiscount, -1) + "%) will automatically apply upon return.\n") : "")
                    + "[INFO] Enjoy your ride! When you are ready to return this bike,\n       select 'Active Rental (Bike #" + to_string(bikeID) + ")' from the Main Menu.\n");
                return;
            }
        }
    } else for (bool needsRefresh = false; ; needsRefresh = true) {
        if (needsRefresh && (!verifySession() || !fetchResult(activeResult, "[INFO] This rental session has already been closed.", Query::getRentalDetails, 0))) return;

        const mysqlpp::Row& rental = activeResult[0];
        int rentalID = static_cast<int>(rental["RentalID"]), bikeID = static_cast<int>(rental["RawBikeID"]);
        string modelName = string(rental["RawModelName"]), pickUpStationName = string(rental["CurrentLocation"]), startTime = string(rental["StartTime"]);
        long long seconds = static_cast<long long>(rental["ElapsedSeconds"]);
        double hourlyRate = static_cast<double>(rental["HourlyRate"]), discountPercent = rental["DiscountID"].is_null() ? -1.0 : static_cast<double>(rental["DiscountPercent"]);
        RentalCost cost = calculateCost(rental);

        if (Util::selectMenu("Ongoing Bike Rental", { "Return Bike & End Trip", "Return to Main Menu" }, 60,
                "Rental ID       : #" + to_string(rentalID) + "\nBike ID         : #" + to_string(bikeID) + " (" + modelName + ")\nPick-up Location: " + pickUpStationName
                + "\nStart Time      : " + startTime + "\nElapsed Time    : " + formatDuration(seconds) + " (" + to_string(cost.billableMinutes) + " minute(s) billable)\n"
                + "Hourly Rate     : RM " + Util::formatNumber(hourlyRate) + " / hour\n" + formatPricingTier(discountPercent, "Discount Applied")
                + "Estimated Cost  : RM " + Util::formatNumber(cost.totalPayable)
                + (discountPercent >= 0.0 ? (" (Standard: RM " + Util::formatNumber(cost.standardFee) + ", Discount: -RM " + Util::formatNumber(cost.discount) + ")\n") : "\n")) == 2 ||
            !verifySession()) return;

        string dropOffStationName;
        int dropOffStationID = BikeManagement::selectLocation(dropOffStationName, "Return Bike - Select Drop-off Location");
        if (dropOffStationID <= 0) continue;
        if (!verifySession() || !runQuery(activeResult, "Query failed", Query::getRentalDetails, 0)) return;
        if (activeResult.empty() || static_cast<int>(activeResult[0]["RentalID"]) != rentalID) {
            Util::showMessage("[INFO] This rental session has already been closed.");
            return;
        }
        cost = calculateCost(activeResult[0]);

        if (!Util::confirm("Confirm Trip Return",
                "Drop-off Location: " + dropOffStationName + "\nTotal Duration   : " + to_string(cost.billableMinutes) + " minute(s)\n"
                + formatCostBreakdown(hourlyRate, cost, discountPercent, "Total Payable    "),
                "Confirm return and complete payment? (y/n): ", 60)) {
            Util::showMessage("Bike return cancelled. Ride session remains active.");
            continue;
        }
        if (!verifySession()) return;
        if (!runQuery(seconds, "Failed to complete rental", returnBike, rentalID, dropOffStationID)) continue;
        if (seconds <= 0) {
            Util::showMessage(seconds < 0 ? BikeManagement::locationSlotError(static_cast<int>(seconds), "drop-off location") : "[INFO] This rental session has already been closed.");
            if (seconds < 0) continue;
            return;
        }
        cost = calculateCost(--seconds, hourlyRate, discountPercent);
        Util::showCard("Trip Completed - Rental Receipt",
            "Rental ID        : #" + to_string(rentalID) + "\nBike ID          : #" + to_string(bikeID) + " (" + modelName + ")\nPick-up Location : " + pickUpStationName
            + "\nDrop-off Location: " + dropOffStationName + "\nStart Time       : " + startTime + "\nTotal Duration   : " + formatDuration(seconds) + " (" + to_string(cost.billableMinutes) + " min billable)\n"
            + string(60, '-') + "\n" + formatCostBreakdown(hourlyRate, cost, discountPercent, "TOTAL AMOUNT PAID") + string(60, '-') + "\n"
            + "Bike #" + to_string(bikeID) + " docked at " + dropOffStationName + " and state set to Low Battery ('L').\n");
        return;
    }
}

void RentalManagement::viewRentals(bool manageAll) {
    char manageRole = manageAll ? Database::currentRole : '\0';
    mysqlpp::StoreQueryResult result;
    for (bool needsRefresh = true; verifySession(manageRole); ) {
        Util::PageChoice page = paginate(needsRefresh, result,
            manageAll ? Util::PageConfig{ "MANAGE RENTALS", "Select Rental", 7, "No rentals recorded in the system yet." }
                      : Util::PageConfig{ "MY RENTAL HISTORY", "View Receipt", 7, "You have no rental history yet." },
            string("SELECT t.RentalID AS 'Rental ID', ") + (manageAll ? "t.RiderUsername AS 'Rider', " : "")
            + "CONCAT('#', t.BikeID, ' ', t.ModelName) AS 'Bike', DATE_FORMAT(t.StartTime, '%%Y-%%m-%%d %%H:%%i') AS 'Start Time', "
            + (manageAll ? "" : "COALESCE(DATE_FORMAT(t.EndTime, '%%Y-%%m-%%d %%H:%%i'), '-') AS 'End Time', ")
            + "CONCAT(t.BillableMinutes, ' min') AS 'Duration', CASE WHEN t.IsStolen THEN 'RM 0.00' ELSE CONCAT('RM ', FORMAT("
            + Query::billedAmountSql + R"(, 2)) END AS 'Total',
            CASE WHEN t.EndTime IS NULL THEN 'Active' WHEN t.IsStolen THEN 'Stolen' ELSE 'Completed' END AS 'Status',
            t.RiderName, t.DiscountID, t.DiscountPercent, t.IsStolen, t.RiderRole, t.BikeID AS RawBikeID, t.ModelName AS RawModelName,
            t.StartTime, t.EndTime, t.ElapsedSeconds, t.HourlyRate FROM (SELECT r.RentalID, r.BikeID, r.DiscountID, r.StartTime, r.EndTime, r.IsStolen,
            u.Name AS RiderName, u.Username AS RiderUsername, u.Role AS RiderRole, m.ModelName,
            GREATEST(0, TIMESTAMPDIFF(SECOND, r.StartTime, COALESCE(r.EndTime, NOW()))) AS ElapsedSeconds,
            GREATEST(1, (TIMESTAMPDIFF(SECOND, r.StartTime, COALESCE(r.EndTime, NOW())) + 59) DIV 60) AS BillableMinutes, )"
            + Query::effectiveRateSql + " AS HourlyRate, " + Query::payBasisPointsSql + " AS PayBasisPoints, COALESCE(dh.DiscountPercent, 0.00) AS DiscountPercent "
            + Query::rentalPricingJoinSql + "WHERE (%0 <= 0 OR r.UserID = %0)) t ORDER BY (t.EndTime IS NULL) DESC, t.StartTime DESC, t.RentalID DESC;",
            manageAll ? 0 : Database::currentUserID);
        if (page.id <= 0 || page.rowIndex < 0 || !verifySession(manageRole)) return;

        string rentalIDText = to_string(page.id);
        mysqlpp::StoreQueryResult liveResult;
        if (result[page.rowIndex]["EndTime"].is_null()) {
            needsRefresh = true;
            if (!fetchResult(liveResult, "[INFO] Rental #" + rentalIDText + " no longer exists.", Query::getRentalDetails, page.id)) continue;
        }
        const mysqlpp::Row& row = liveResult.empty() ? result[page.rowIndex] : liveResult[0];
        bool isActive = row["EndTime"].is_null();

        if (!manageAll || !isActive) {
            RentalCost cost = calculateCost(row);
            bool isStolen = static_cast<int>(row["IsStolen"]) != 0;
            Util::showCard("Rental Details #" + rentalIDText,
                (manageAll ? ("Rider            : " + string(row["RiderName"]) + " (" + string(row["Rider"]) + " - " + UserManagement::getRoleDisplayName(row["RiderRole"].at(0)) + ")\n") : "")
                + "Bike             : #" + string(row["RawBikeID"]) + " (" + string(row["RawModelName"]) + ")\nStatus           : " + string(isActive ? "Active (Ongoing)" : (isStolen ? "Stolen" : "Completed"))
                + "\nStart Time       : " + string(row["StartTime"]) + "\nEnd Time         : " + (isActive ? "-" : string(row["EndTime"]))
                + "\nDuration         : " + formatDuration(static_cast<long long>(row["ElapsedSeconds"])) + (isStolen ? "\n" : (" (" + to_string(cost.billableMinutes) + " min billable)\n")) + string(60, '-') + "\n"
                + (isStolen ? "Billing          : Stolen - Not Billed (RM 0.00)\n"
                            : formatCostBreakdown(static_cast<double>(row["HourlyRate"]), cost, row["DiscountID"].is_null() ? -1.0 : static_cast<double>(row["DiscountPercent"]), isActive ? "CURRENT ESTIMATE " : "TOTAL PAID       ")));
        } else for (bool rentalNeedsRefresh = false; ; rentalNeedsRefresh = true) {
            if (rentalNeedsRefresh) {
                if (!verifySession(manageRole)) return;
                if (!fetchResult(liveResult, "[INFO] Rental #" + rentalIDText + " no longer exists.", Query::getRentalDetails, page.id)) break;
                if (!liveResult[0]["EndTime"].is_null()) {
                    Util::showMessage("[INFO] Rental #" + rentalIDText + " has already been closed.");
                    break;
                }
            }
            const mysqlpp::Row& activeRow = liveResult[0];
            char activeRiderRole = activeRow["RiderRole"].at(0);
            long long activeElapsedSeconds = static_cast<long long>(activeRow["ElapsedSeconds"]);
            RentalCost activeCost = calculateCost(activeRow);

            int riderUserID = static_cast<int>(activeRow["RawUserID"]), bikeID = static_cast<int>(activeRow["RawBikeID"]);
            string riderName = string(activeRow["RiderName"]), riderUsername = string(activeRow["Rider"]), modelName = string(activeRow["RawModelName"]), bikeIDText = to_string(bikeID);

            bool riderIsPrivileged = (activeRiderRole == 'A' || activeRiderRole == 'E'),
                 canBanRider = (riderUserID != Database::currentUserID) && (manageRole == 'A' || !riderIsPrivileged) && (static_cast<int>(activeRow["RiderOpenRepairs"]) == 0),
                 canMarkStolen = (activeElapsedSeconds >= static_cast<long long>(Settings::stolenHours) * 3600LL);
            int choice = Util::selectMenu("Manage Active Rental #" + rentalIDText, {
                { 1, "Force Return Bike" }, { 2, canMarkStolen ? (canBanRider ? "Mark Bike Stolen (& Ban User)" : "Mark Bike Stolen") : "" }, { 3, "Return to Rentals" }
            }, 66,
                "  Rider           : " + riderName + " (" + riderUsername + " - " + UserManagement::getRoleDisplayName(activeRiderRole) + ")\n"
                + "  Bike            : #" + bikeIDText + " (" + modelName + ")\n  Last Location   : " + string(activeRow["CurrentLocation"])
                + "\n  Start Time      : " + string(activeRow["StartTime"]) + "\n  Elapsed Time    : " + formatDuration(activeElapsedSeconds) + " (" + to_string(activeCost.billableMinutes) + " min billable)\n"
                + "  Estimated Fee   : RM " + Util::formatNumber(activeCost.totalPayable) + "\n"
                + (!canMarkStolen ? ("  Mark Stolen     : Available after " + to_string(Settings::stolenHours) + " hr(s) elapsed\n") : ""));
            if (choice == 3) break;
            if (!verifySession(manageRole)) return;

            if (choice == 1) {
                string dropOffName;
                if ((choice = BikeManagement::selectLocation(dropOffName, "Force Return Bike #" + bikeIDText + " - Select Location")) <= 0) continue;
                if (!verifySession(manageRole)) return;
                if (!Util::confirm("Confirm Force Return",
                        "Rental ID        : #" + rentalIDText + "\nRider            : " + riderName + " (" + riderUsername + ")\n"
                        + "Bike             : #" + bikeIDText + " (" + modelName + ")\nDrop-off Location: " + dropOffName + "\n",
                        "Force close this rental and dock Bike #" + bikeIDText + " here? (y/n): ", -60)) continue;
                if (!verifySession(manageRole)) return;
                if (long long returnStatus = 0; runQuery(returnStatus, "Force return failed", returnBike, page.id, choice)) {
                    Util::showMessage(returnStatus > 0 ? ("[SUCCESS] Rental #" + rentalIDText + " closed.\nBike #" + bikeIDText + " docked at " + dropOffName + " (State: Low Battery 'L').")
                        : (returnStatus < 0 ? BikeManagement::locationSlotError(static_cast<int>(returnStatus), "drop-off location") : ("[INFO] Rental #" + rentalIDText + " has already been closed.")));
                    if (returnStatus >= 0) break;
                }
            } else if (Util::confirm("Mark Bike Stolen - Rental #" + rentalIDText,
                    "WARNING: This action will:\n  1. Close Rental #" + rentalIDText + "\n  2. Mark Bike #" + bikeIDText + " (" + modelName + ") as Stolen (State: S)\n"
                    + (canBanRider ? ("  3. Ban & deactivate user '" + riderName + "' (" + riderUsername + ")\n\n")
                        : (riderUserID == Database::currentUserID ? "  3. [NOTE] Skipping auto-ban because this is your own account.\n\n"
                            : ((manageRole != 'A' && riderIsPrivileged) ? "  3. [NOTE] Skipping auto-ban (Staff cannot ban Staff or Admin accounts).\n\n"
                                                                        : "  3. [NOTE] Skipping auto-ban (user has open repair job(s)).\n\n"))),
                    "Confirm marking Bike #" + bikeIDText + " as STOLEN? (y/n): ", -64)) {
                if (!verifySession(manageRole)) return;
                if (runQuery(choice, "Failed to mark bike stolen", markBikeStolen, page.id, bikeID, canBanRider ? (manageRole == 'A' ? riderUserID : -riderUserID) : 0)) {
                    Util::showMessage(choice == 0
                        ? ("[ERROR] Rental #" + rentalIDText + " could not be marked stolen (it may have already been closed or has not reached the " + to_string(Settings::stolenHours) + "-hour threshold).")
                        : ("[SUCCESS] Rental #" + rentalIDText + " closed and Bike #" + bikeIDText + " marked as Stolen (S)."
                           + (choice == 2 ? ("\nUser '" + riderUsername + "' has been banned and deactivated.")
                                          : (canBanRider ? ("\n[NOTE] User '" + riderUsername + "' could not be banned (already deactivated, privileged role, or has open repair/rental).") : ""))));
                    if (choice > 0) break;
                }
            }
        }
    }
}
