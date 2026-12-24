#include "RentalManagement.h"
#include "Query.h"
#include "Settings.h"
#include "UserManagement.h"
#include "Util.h"
#include "bike/BikeManagement.h"

using namespace std;

static string formatDuration(long long seconds) {
    if (seconds < 0) seconds = 0;
    return to_string(seconds / 3600) + "h " + to_string((seconds % 3600) / 60) + "m " + to_string(seconds % 60) + "s";
}

static string formatPricingTier(bool hasDiscount, double discountPercent, const string& suffix) {
    return hasDiscount ? ("Pricing Tier    : Student (" + Util::formatNumber(discountPercent, -1) + "% " + suffix + ")\n") : "Pricing Tier    : Standard (Non-Student)\n";
}

static string formatCostBreakdown(double hourlyRate, const RentalManagement::RentalCost& cost, bool hasDiscount, double discountPercent, const string& totalLabel) {
    return "Standard Rate    : RM " + Util::formatNumber(hourlyRate) + " / hour\nStandard Charge  : RM " + Util::formatNumber(cost.standardFee) + "\n"
           + (hasDiscount ? ("Student Discount : -RM " + Util::formatNumber(cost.discount) + " (" + Util::formatNumber(discountPercent, -1) + "% off)\n") : "")
           + string(60, '-') + "\n" + totalLabel + ": RM " + Util::formatNumber(cost.totalPayable) + "\n";
}

static int createRental(Database& db, int userID, int bikeID) {
    mysqlpp::Transaction transaction(db.conn);
    mysqlpp::StoreQueryResult userResult = db("SELECT Role FROM USER WHERE UserID = %0 AND DeletionDate IS NULL FOR UPDATE;", userID);
    if (userResult.empty()) return -1;
    if (db.execute("UPDATE BIKE SET State = 'I' WHERE BikeID = %0 AND State = 'A' AND NOT EXISTS (SELECT 1 FROM RENTAL WHERE UserID = %1 AND EndTime IS NULL);", bikeID, userID).rows() == 0) return 0;
    int newRentalID = static_cast<int>(db.execute(
        "INSERT INTO RENTAL (UserID, BikeID, DiscountID, RateID, StartTime) VALUES (%0, %1, "
        + string(userResult[0]["Role"].at(0) == 'S' ? "(SELECT DiscountID FROM DISCOUNT_HISTORY WHERE EndDate IS NULL ORDER BY StartDate DESC, DiscountID DESC LIMIT 1)" : "NULL")
        + ", (SELECT rh.RateID FROM BIKE b JOIN RATE_HISTORY rh ON b.ModelID = rh.ModelID WHERE b.BikeID = %1 AND rh.EndDate IS NULL ORDER BY rh.StartDate DESC, rh.RateID DESC LIMIT 1), NOW());",
        userID, bikeID).insert_id());
    transaction.commit();
    return newRentalID;
}

void RentalManagement::handleRental(Database& db, int currentUserID, char currentRole) {
    if (!Util::verifySession(db, currentUserID)) return;
    mysqlpp::StoreQueryResult activeResult;
    if (!Util::runQuery(activeResult, "Failed to verify rental state", Query::getRentalDetails, db, currentUserID, true)) return;
    if (activeResult.empty()) {
        while (true) {
            if (!Util::verifySession(db, currentUserID)) return;
            string locationName;
            int locationID = BikeManagement::selectLocation(db, locationName, "Rent a Bike - Select Pick-up Location");
            if (locationID <= 0) return;

            bool bikesNeedRefresh = true;
            string bikeListTitle = "Available Bikes at " + locationName;
            while (true) {
                if (!Util::verifySession(db, currentUserID)) return;
                Util::PageChoice bikePage = Util::paginate(bikesNeedRefresh, activeResult,
                    { bikeListTitle, "Select Bike", 3, "No available bikes currently at this location." }, Query::getBikes, db, locationID, true);
                if (bikePage.id <= 0 || bikePage.rowIndex < 0) break;
                if (!Util::verifySession(db, currentUserID)) return;

                int bikeID = bikePage.id, rentalID = 0;
                string modelName = string(activeResult[bikePage.rowIndex]["Model Name"]);
                double hourlyRate = static_cast<double>(activeResult[bikePage.rowIndex]["RawHourlyRate"]), activeDiscount = 0.0;
                bool isStudent = (currentRole == 'S');
                if (isStudent && !Util::runQuery(activeDiscount, "Failed to load student discount", Query::getActiveDiscount, db, 0.0)) continue;

                if (!Util::confirm("Rental Checkout Confirmation",
                        "Pick-up Location: " + locationName + "\nSelected Bike   : #" + to_string(bikeID) + " (" + modelName + ")\nStandard Rate   : RM " + Util::formatNumber(hourlyRate) + " / hour\n"
                        + formatPricingTier(isStudent, activeDiscount, "Discount Eligible!")
                        + (isStudent ? ("Discounted Rate : RM " + Util::formatNumber(calculateCost(3600, hourlyRate, activeDiscount).totalPayable) + " / hour\n") : ""),
                        "Confirm checkout and start rental? (y/n): ", 60, '=')) {
                    Util::showMessage("Rental checkout cancelled.");
                    continue;
                }

                if (!Util::runQuery(rentalID, "Failed to start rental session", createRental, db, currentUserID, bikeID)) continue;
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
    }

    bool needsRefresh = false;
    while (true) {
        if (needsRefresh && (!Util::verifySession(db, currentUserID) || !Util::fetchResult(activeResult, "[INFO] This rental session has already been closed.", Query::getRentalDetails, db, currentUserID, true))) return;
        needsRefresh = true;

        const mysqlpp::Row& rental = activeResult[0];
        int rentalID = static_cast<int>(rental["RentalID"]), bikeID = static_cast<int>(rental["RawBikeID"]);
        string modelName = string(rental["RawModelName"]), pickUpStationName = string(rental["CurrentLocation"]), startTime = string(rental["StartTime"]);
        long long seconds = static_cast<long long>(rental["ElapsedSeconds"]);
        double hourlyRate = static_cast<double>(rental["HourlyRate"]), discountPercent = static_cast<double>(rental["DiscountPercent"]);
        bool hasDiscount = !rental["DiscountID"].is_null();
        RentalCost cost = calculateCost(rental);

        const string options[] = { "Return Bike & End Trip", "Return to Main Menu" };
        if (Util::selectMenu("Ongoing Bike Rental", options, 60,
                "Rental ID       : #" + to_string(rentalID) + "\nBike ID         : #" + to_string(bikeID) + " (" + modelName + ")\nPick-up Location: " + pickUpStationName
                + "\nStart Time      : " + startTime + "\nElapsed Time    : " + formatDuration(seconds) + " (" + to_string(cost.billableMinutes) + " minute(s) billable)\n"
                + "Hourly Rate     : RM " + Util::formatNumber(hourlyRate) + " / hour\n" + formatPricingTier(hasDiscount, discountPercent, "Discount Applied")
                + "Estimated Cost  : RM " + Util::formatNumber(cost.totalPayable)
                + (hasDiscount ? (" (Standard: RM " + Util::formatNumber(cost.standardFee) + ", Discount: -RM " + Util::formatNumber(cost.discount) + ")\n") : "\n")) == 2 ||
            !Util::verifySession(db, currentUserID)) return;

        string dropOffStationName;
        int dropOffStationID = BikeManagement::selectLocation(db, dropOffStationName, "Return Bike - Select Drop-off Location", true), returnStatus = 0;
        if (dropOffStationID <= 0) continue;
        if (!Util::verifySession(db, currentUserID) || !Util::runQuery(activeResult, "Query failed", Query::getRentalDetails, db, currentUserID, true)) return;
        if (activeResult.empty() || static_cast<int>(activeResult[0]["RentalID"]) != rentalID) {
            Util::showMessage("[INFO] This rental session has already been closed.");
            return;
        }
        cost = calculateCost(activeResult[0]);

        if (!Util::confirm("Confirm Trip Return",
                "Drop-off Location: " + dropOffStationName + "\nTotal Duration   : " + to_string(cost.billableMinutes) + " minute(s)\n"
                + formatCostBreakdown(hourlyRate, cost, hasDiscount, discountPercent, "Total Payable    "),
                "Confirm return and complete payment? (y/n): ", 60, '=')) {
            Util::showMessage("Bike return cancelled. Ride session remains active.");
            continue;
        }
        if (!Util::verifySession(db, currentUserID)) return;
        if (!Util::runQuery(returnStatus, "Failed to complete rental", Query::returnBike, db, rentalID, bikeID, dropOffStationID, &seconds)) continue;
        if (returnStatus <= 0) {
            Util::showMessage(returnStatus < 0 ? BikeManagement::locationSlotError(returnStatus, "drop-off location") : "[INFO] This rental session has already been closed.");
            if (returnStatus < 0) continue;
            return;
        }
        cost = calculateCost(seconds, hourlyRate, discountPercent);
        Util::showCard("Trip Completed - Rental Receipt",
            "Rental ID        : #" + to_string(rentalID) + "\nBike ID          : #" + to_string(bikeID) + " (" + modelName + ")\nPick-up Location : " + pickUpStationName
            + "\nDrop-off Location: " + dropOffStationName + "\nStart Time       : " + startTime + "\nTotal Duration   : " + formatDuration(seconds) + " (" + to_string(cost.billableMinutes) + " min billable)\n"
            + string(60, '-') + "\n" + formatCostBreakdown(hourlyRate, cost, hasDiscount, discountPercent, "TOTAL AMOUNT PAID") + string(60, '-') + "\n"
            + "Bike #" + to_string(bikeID) + " docked at " + dropOffStationName + " and state set to Low Battery ('L').\n");
        return;
    }
}

void RentalManagement::viewRentals(Database& db, int currentUserID, char currentRole, bool manageAll) {
    char requiredRole = manageAll ? currentRole : '\0';
    mysqlpp::StoreQueryResult result;
    bool needsRefresh = true;

    while (true) {
        if (!Util::verifySession(db, currentUserID, requiredRole)) return;
        Util::PageChoice page = Util::paginate(needsRefresh, result,
            manageAll ? Util::PageConfig{ "MANAGE RENTALS", "Select Rental", 7, "No rentals recorded in the system yet." }
                      : Util::PageConfig{ "MY RENTAL HISTORY", "View Receipt", 7, "You have no rental history yet." },
            Query::getRentalHistory, db, manageAll ? 0 : currentUserID);
        if (page.id <= 0 || page.rowIndex < 0 || !Util::verifySession(db, currentUserID, requiredRole)) return;

        string rentalIDText = to_string(page.id);
        mysqlpp::StoreQueryResult liveResult;
        if (result[page.rowIndex]["FullEndTime"].is_null()) {
            if (!Util::fetchResult(liveResult, "[INFO] Rental #" + rentalIDText + " no longer exists.", Query::getRentalDetails, db, page.id, false)) {
                needsRefresh = true;
                continue;
            }
            if (!liveResult[0]["FullEndTime"].is_null()) needsRefresh = true;
        }
        const mysqlpp::Row& row = liveResult.empty() ? result[page.rowIndex] : liveResult[0];
        bool isActive = row["FullEndTime"].is_null();

        if (!manageAll || !isActive) {
            RentalCost cost = calculateCost(row);
            bool isStolen = static_cast<int>(row["IsStolen"]) != 0;
            Util::showCard("Rental Details #" + rentalIDText,
                (manageAll ? ("Rider            : " + string(row["RiderName"]) + " (" + string(row["Rider"]) + " - " + UserManagement::getRoleDisplayName(row["RiderRole"].at(0)) + ")\n") : "")
                + "Bike             : #" + string(row["RawBikeID"]) + " (" + string(row["RawModelName"]) + ")\nStatus           : " + string(isActive ? "Active (Ongoing)" : (isStolen ? "Stolen" : "Completed"))
                + "\nStart Time       : " + string(row["FullStartTime"]) + "\nEnd Time         : " + (isActive ? "-" : string(row["FullEndTime"]))
                + "\nDuration         : " + formatDuration(static_cast<long long>(row["ElapsedSeconds"])) + (isStolen ? "\n" : (" (" + to_string(cost.billableMinutes) + " min billable)\n")) + string(60, '-') + "\n"
                + (isStolen ? "Billing          : Stolen - Not Billed (RM 0.00)\n"
                            : formatCostBreakdown(static_cast<double>(row["HourlyRate"]), cost, !row["DiscountID"].is_null(), static_cast<double>(row["DiscountPercent"]), isActive ? "CURRENT ESTIMATE " : "TOTAL PAID       ")));
            if (isActive) needsRefresh = true;
            continue;
        }

        bool rentalNeedsRefresh = false;
        while (true) {
            if (rentalNeedsRefresh) {
                if (!Util::verifySession(db, currentUserID, requiredRole)) return;
                if (!Util::fetchResult(liveResult, "[INFO] Rental #" + rentalIDText + " no longer exists.", Query::getRentalDetails, db, page.id, false)) break;
                if (!liveResult[0]["FullEndTime"].is_null()) {
                    Util::showMessage("[INFO] Rental #" + rentalIDText + " has already been closed.");
                    break;
                }
            }
            rentalNeedsRefresh = true;
            const mysqlpp::Row& activeRow = liveResult[0];
            char activeRiderRole = activeRow["RiderRole"].at(0);
            long long activeElapsedSeconds = static_cast<long long>(activeRow["ElapsedSeconds"]), stolenThresholdSeconds = static_cast<long long>(Settings::stolenHours) * 3600LL;
            RentalCost activeCost = calculateCost(activeRow);

            int riderUserID = static_cast<int>(activeRow["RawUserID"]), bikeID = static_cast<int>(activeRow["RawBikeID"]);
            string riderName = string(activeRow["RiderName"]), riderUsername = string(activeRow["Rider"]), modelName = string(activeRow["RawModelName"]), bikeIDText = to_string(bikeID);

            bool riderIsPrivileged = (activeRiderRole == 'A' || activeRiderRole == 'E'),
                 canBanRider = (riderUserID != currentUserID) && (currentRole == 'A' || !riderIsPrivileged) && (static_cast<int>(activeRow["RiderOpenRepairs"]) == 0),
                 canMarkStolen = (activeElapsedSeconds >= stolenThresholdSeconds);
            const Util::MenuItem items[] = { { "Force Return Bike", 1 }, { canMarkStolen ? (canBanRider ? "Mark Bike Stolen (& Ban User)" : "Mark Bike Stolen") : "", 2 }, { "Return to Rentals", 3 } };

            int choice = Util::selectMenu("Manage Active Rental #" + rentalIDText, items, 66,
                "  Rider           : " + riderName + " (" + riderUsername + " - " + UserManagement::getRoleDisplayName(activeRiderRole) + ")\n"
                + "  Bike            : #" + bikeIDText + " (" + modelName + ")\n  Last Location   : " + string(activeRow["CurrentLocation"])
                + "\n  Start Time      : " + string(activeRow["FullStartTime"]) + "\n  Elapsed Time    : " + formatDuration(activeElapsedSeconds) + " (" + to_string(activeCost.billableMinutes) + " min billable)\n"
                + "  Estimated Fee   : RM " + Util::formatNumber(activeCost.totalPayable) + "\n"
                + (!canMarkStolen ? ("  Mark Stolen     : Available after " + to_string(Settings::stolenHours) + " hr(s) elapsed\n") : ""));
            needsRefresh = true; if (choice == 3) break;
            if (!Util::verifySession(db, currentUserID, requiredRole)) return;

            if (choice == 1) {
                string dropOffName;
                int dropOffLocationID = BikeManagement::selectLocation(db, dropOffName, "Force Return Bike #" + bikeIDText + " - Select Location", true);
                if (dropOffLocationID <= 0) continue;
                if (!Util::verifySession(db, currentUserID, requiredRole)) return;
                if (!Util::confirm("Confirm Force Return",
                        "Rental ID        : #" + rentalIDText + "\nRider            : " + riderName + " (" + riderUsername + ")\n"
                        + "Bike             : #" + bikeIDText + " (" + modelName + ")\nDrop-off Location: " + dropOffName + "\n",
                        "Force close this rental and dock Bike #" + bikeIDText + " here? (y/n): ", 60)) continue;
                if (!Util::verifySession(db, currentUserID, requiredRole)) return;
                if (Util::runQuery(choice, "Force return failed", Query::returnBike, db, page.id, bikeID, dropOffLocationID, nullptr)) {
                    Util::showMessage(choice > 0 ? ("[SUCCESS] Rental #" + rentalIDText + " closed.\nBike #" + bikeIDText + " docked at " + dropOffName + " (State: Low Battery 'L').")
                        : (choice < 0 ? BikeManagement::locationSlotError(choice, "drop-off location") : ("[INFO] Rental #" + rentalIDText + " has already been closed.")));
                    if (choice >= 0) break;
                }
            } else if (Util::confirm("Mark Bike Stolen - Rental #" + rentalIDText,
                    "WARNING: This action will:\n  1. Close Rental #" + rentalIDText + "\n  2. Mark Bike #" + bikeIDText + " (" + modelName + ") as Stolen (State: S)\n"
                    + (canBanRider ? ("  3. Ban & deactivate user '" + riderName + "' (" + riderUsername + ")\n\n")
                        : (riderUserID == currentUserID ? "  3. [NOTE] Skipping auto-ban because this is your own account.\n\n"
                            : ((currentRole != 'A' && riderIsPrivileged) ? "  3. [NOTE] Skipping auto-ban (Staff cannot ban Staff or Admin accounts).\n\n"
                                                                         : "  3. [NOTE] Skipping auto-ban (user has open repair job(s)).\n\n"))),
                    "Confirm marking Bike #" + bikeIDText + " as STOLEN? (y/n): ", 64, '-', false)) {
                if (!Util::verifySession(db, currentUserID, requiredRole)) return;
                if (Util::runQuery(choice, "Failed to mark bike stolen", Query::markBikeStolen, db, page.id, bikeID, riderUserID, canBanRider, currentRole == 'A', stolenThresholdSeconds)) {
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
