#include "RentalManagement.h"
#include "Query.h"
#include "Settings.h"
#include "UserManagement.h"
#include "Util.h"
#include "bike/BikeManagement.h"
#include <iostream>

using namespace std;

RentalManagement::RentalCost RentalManagement::calculateCost(long long elapsedSeconds, double hourlyRate, double discountPercent) {
    long long billableMinutes = (elapsedSeconds > 0) ? ((elapsedSeconds + 59) / 60) : 1;
    long long rateCents = static_cast<long long>(hourlyRate * 100.0 + 0.5);
    long long standardCents = (billableMinutes * rateCents + 30) / 60;
    double clampedDiscount = (discountPercent < 0.0) ? 0.0 : ((discountPercent > 100.0) ? 100.0 : discountPercent);
    long long payBasisPoints = 10000 - static_cast<long long>(clampedDiscount * 100.0 + 0.5);
    long long totalCents = (billableMinutes * rateCents * payBasisPoints + 300000) / 600000;
    return { static_cast<int>(billableMinutes), standardCents / 100.0,
             (standardCents - totalCents) / 100.0, totalCents / 100.0 };
}

static string formatDuration(long long seconds) {
    if (seconds < 0) seconds = 0;
    return to_string(seconds / 3600) + "h "
         + to_string((seconds % 3600) / 60) + "m "
         + to_string(seconds % 60) + "s";
}

static string formatPricingTier(bool hasDiscount, double discountPercent, const string& suffix) {
    return hasDiscount
        ? ("Pricing Tier    : Student (" + Util::formatNumber(discountPercent, -1) + "% " + suffix + ")\n")
        : "Pricing Tier    : Standard (Non-Student)\n";
}

static string formatCostBreakdown(double hourlyRate,
                                  const RentalManagement::RentalCost& cost,
                                  bool hasDiscount,
                                  double discountPercent,
                                  const string& totalLabel) {
    string text = "Standard Rate    : RM " + Util::formatNumber(hourlyRate) + " / hour\n"
                + "Standard Charge  : RM " + Util::formatNumber(cost.standardFee) + "\n";
    if (hasDiscount) {
        text += "Student Discount : -RM " + Util::formatNumber(cost.discount)
              + " (" + Util::formatNumber(discountPercent, -1) + "% off)\n";
    }
    return text + string(60, '-') + "\n" + totalLabel + ": RM " + Util::formatNumber(cost.totalPayable) + "\n";
}

void RentalManagement::handleRental() {
    if (!Util::verifySession(Query::isSessionValid, db, currentUserID)) return;
    mysqlpp::StoreQueryResult activeResult;
    if (!Util::runQuery(activeResult, "Failed to verify rental state", Query::getActiveRentalForUser, db, currentUserID)) return;
    if (activeResult.empty()) {
        while (true) {
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID)) return;
            string locationName;
            int locationID = BikeManagement::selectLocation(db, locationName, "Rent a Bike - Select Pick-up Location");
            if (locationID <= 0) return;

            mysqlpp::StoreQueryResult bikeResult;
            bool bikesNeedRefresh = true;
            string bikeListTitle = "Available Bikes at " + locationName;
            while (true) {
                if (!Util::verifySession(Query::isSessionValid, db, currentUserID)) return;
                Util::PageChoice bikePage = Util::paginate(
                    bikesNeedRefresh, bikeResult,
                    { bikeListTitle, "Select Bike", 3,
                      "No available bikes currently at this location." },
                    Query::getStationBikes, db, locationID, true);
                if (bikePage.id <= 0 || bikePage.rowIndex < 0) break;
                if (!Util::verifySession(Query::isSessionValid, db, currentUserID)) return;

                int bikeID = bikePage.id;
                string modelName = string(bikeResult[bikePage.rowIndex]["Model Name"]);
                double hourlyRate = static_cast<double>(bikeResult[bikePage.rowIndex]["RawHourlyRate"]);
                bool isStudent = (currentRole == 'S');
                double activeDiscount = 0.0;
                if (isStudent && !Util::runQuery(activeDiscount, "Failed to load student discount", Query::getActiveDiscount, db)) {
                    continue;
                }

                Util::printHeader("Rental Checkout Confirmation", 60, '=');
                cout << "Pick-up Location: " << locationName << "\n"
                     << "Selected Bike   : #" << bikeID << " (" << modelName << ")\n"
                     << "Standard Rate   : RM " << Util::formatNumber(hourlyRate) << " / hour\n"
                     << formatPricingTier(isStudent, activeDiscount, "Discount Eligible!");
                if (isStudent) {
                    cout << "Discounted Rate : RM " << Util::formatNumber(calculateCost(3600, hourlyRate, activeDiscount).totalPayable) << " / hour\n";
                }
                Util::printDivider();

                if (!Util::confirm("Confirm checkout and start rental? (y/n): ")) {
                    Util::showMessage("Rental checkout cancelled.");
                    continue;
                }

                int rentalID = 0;
                if (!Util::runQuery(rentalID, "Failed to start rental session", Query::createRental, db, currentUserID, bikeID)) continue;
                if (rentalID < 0) return;
                if (rentalID == 0) {
                    Util::showMessage("[ERROR] Bike #" + to_string(bikeID) + " is no longer available or you already have an active rental.");
                    bikesNeedRefresh = true;
                    continue;
                }
                Util::clearPageState(bikeListTitle);
                Util::showCard("Rental Session Started",
                    "Rental ID       : #" + to_string(rentalID) + "\n"
                    "Bike ID         : #" + to_string(bikeID) + " (" + modelName + ")\n"
                    "Pick-up Location: " + locationName + "\n"
                    "Status          : In Use ('I')\n"
                    + string(60, '-') + "\n"
                    + (isStudent ? ("[INFO] Student discount (" + Util::formatNumber(activeDiscount, -1) + "%) will automatically apply upon return.\n") : "")
                    + "[INFO] Enjoy your ride! When you are ready to return this bike,\n"
                    "       select 'Active Rental (Bike #" + to_string(bikeID) + ")' from the Main Menu.\n");
                return;
            }
        }
    }

    bool needsRefresh = false;
    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID)) return;
        if (needsRefresh && !Util::fetchResult(activeResult, "[INFO] This rental session has already been closed.",
                                              Query::getActiveRentalForUser, db, currentUserID)) return;
        needsRefresh = true;

        const mysqlpp::Row& rental = activeResult[0];
        int rentalID = static_cast<int>(rental["RentalID"]);
        int bikeID = static_cast<int>(rental["BikeID"]);
        string modelName = string(rental["ModelName"]);
        string pickUpStationName = string(rental["LocationName"]);
        string startTime = string(rental["StartTime"]);
        long long seconds = static_cast<long long>(rental["ElapsedSeconds"]);
        double hourlyRate = static_cast<double>(rental["HourlyRate"]);
        bool hasDiscount = !rental["DiscountID"].is_null();
        double discountPercent = static_cast<double>(rental["DiscountPercent"]);

        RentalCost cost = calculateCost(seconds, hourlyRate, discountPercent);

        const string options[] = { "Return Bike & End Trip", "Return to Main Menu" };
        if (Util::selectMenu("Ongoing Bike Rental", options, 60,
                "Rental ID       : #" + to_string(rentalID) + "\n"
                "Bike ID         : #" + to_string(bikeID) + " (" + modelName + ")\n"
                "Pick-up Location: " + pickUpStationName + "\n"
                "Start Time      : " + startTime + "\n"
                "Elapsed Time    : " + formatDuration(seconds) + " (" + to_string(cost.billableMinutes) + " minute(s) billable)\n"
                "Hourly Rate     : RM " + Util::formatNumber(hourlyRate) + " / hour\n"
                + formatPricingTier(hasDiscount, discountPercent, "Discount Applied")
                + "Estimated Cost  : RM " + Util::formatNumber(cost.totalPayable)
                + (hasDiscount
                    ? (" (Standard: RM " + Util::formatNumber(cost.standardFee)
                       + ", Discount: -RM " + Util::formatNumber(cost.discount) + ")\n")
                    : "\n")) == 2) return;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID)) return;

        string dropOffStationName;
        int dropOffStationID = BikeManagement::selectLocation(
            db, dropOffStationName, "Return Bike - Select Drop-off Location", true);
        if (dropOffStationID <= 0) continue;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID)) return;

        if (!Util::fetchResult(activeResult, "[INFO] This rental session has already been closed.",
                               Query::getActiveRentalForUser, db, currentUserID)) {
            return;
        }
        if (static_cast<int>(activeResult[0]["RentalID"]) != rentalID) {
            Util::showMessage("[INFO] This rental session has already been closed.");
            return;
        }
        RentalCost estimatedFinalCost = calculateCost(
            static_cast<long long>(activeResult[0]["ElapsedSeconds"]), hourlyRate, discountPercent);

        Util::printHeader("Confirm Trip Return", 60, '=');
        cout << "Drop-off Location: " << dropOffStationName << "\n"
             << "Total Duration   : " << estimatedFinalCost.billableMinutes << " minute(s)\n"
             << formatCostBreakdown(hourlyRate, estimatedFinalCost, hasDiscount, discountPercent, "Total Payable    ");
        Util::printDivider();

        if (!Util::confirm("Confirm return and complete payment? (y/n): ")) {
            Util::showMessage("Bike return cancelled. Ride session remains active.");
            continue;
        }
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID)) return;

        long long finalElapsedSeconds = 0;
        int returnStatus = 0;
        if (!Util::runQuery(returnStatus, "Failed to complete rental",
                            Query::returnBike, db, rentalID, bikeID, dropOffStationID, &finalElapsedSeconds)) continue;
        if (returnStatus == -2) {
            Util::showMessage("[ERROR] Selected drop-off location no longer exists. Please choose another location.");
            continue;
        }
        if (returnStatus < 0) {
            Util::showMessage("[ERROR] Selected drop-off location is now full. Please choose another location.");
            continue;
        }
        if (returnStatus == 0) {
            Util::showMessage("[INFO] This rental session has already been closed.");
            return;
        }
        RentalCost receiptCost = calculateCost(finalElapsedSeconds, hourlyRate, discountPercent);
        Util::showCard("Trip Completed - Rental Receipt",
            "Rental ID        : #" + to_string(rentalID) + "\n"
            "Bike ID          : #" + to_string(bikeID) + " (" + modelName + ")\n"
            "Pick-up Location : " + pickUpStationName + "\n"
            "Drop-off Location: " + dropOffStationName + "\n"
            "Start Time       : " + startTime + "\n"
            "Total Duration   : " + formatDuration(finalElapsedSeconds) + " (" + to_string(receiptCost.billableMinutes) + " min billable)\n"
            + string(60, '-') + "\n"
            + formatCostBreakdown(hourlyRate, receiptCost, hasDiscount, discountPercent, "TOTAL AMOUNT PAID")
            + string(60, '-') + "\n"
            + "Bike #" + to_string(bikeID) + " docked at " + dropOffStationName
            + " and state set to Low Battery ('L').\n");
        return;
    }
}

void RentalManagement::viewRentals(bool manageAll) {
    char requiredRole = manageAll ? currentRole : '\0';
    mysqlpp::StoreQueryResult result;
    bool needsRefresh = true;
    Util::PageConfig pageConfig = manageAll
        ? Util::PageConfig{ "MANAGE RENTALS", "Select Rental", 7, "No rentals recorded in the system yet." }
        : Util::PageConfig{ "MY RENTAL HISTORY", "View Receipt", 7, "You have no rental history yet." };

    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return;
        Util::PageChoice page = Util::paginate(
            needsRefresh, result, pageConfig, Query::getRentalHistory, db, manageAll ? 0 : currentUserID);
        if (page.id <= 0 || page.rowIndex < 0) return;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return;

        mysqlpp::StoreQueryResult liveResult;
        const mysqlpp::Row* rowPtr = &result[page.rowIndex];
        if ((*rowPtr)["FullEndTime"].is_null()) {
            if (!Util::fetchResult(liveResult, "[INFO] Rental #" + to_string(page.id) + " no longer exists.",
                                   Query::getRentalDetails, db, page.id)) {
                needsRefresh = true;
                continue;
            }
            rowPtr = &liveResult[0];
            if (!(*rowPtr)["FullEndTime"].is_null()) needsRefresh = true;
        }
        const mysqlpp::Row& row = *rowPtr;
        bool isActive = row["FullEndTime"].is_null();

        if (!manageAll || !isActive) {
            char riderRole = row["RiderRole"].at(0);
            long long elapsedSeconds = static_cast<long long>(row["ElapsedSeconds"]);
            double hourlyRate = static_cast<double>(row["HourlyRate"]);
            bool hasDiscount = !row["DiscountID"].is_null();
            double discountPercent = static_cast<double>(row["DiscountPercent"]);
            RentalCost cost = calculateCost(elapsedSeconds, hourlyRate, discountPercent);
            bool isStolen = static_cast<int>(row["IsStolen"]) != 0;
            Util::showCard("Rental Details #" + to_string(page.id),
                (manageAll
                    ? ("Rider            : " + string(row["RiderName"]) + " (" + string(row["Rider"])
                       + " - " + UserManagement::getRoleDisplayName(riderRole) + ")\n")
                    : "")
                + "Bike             : #" + string(row["RawBikeID"]) + " (" + string(row["RawModelName"]) + ")\n"
                + "Status           : " + string(isActive ? "Active (Ongoing)" : (isStolen ? "Stolen" : "Completed")) + "\n"
                + "Start Time       : " + string(row["FullStartTime"]) + "\n"
                + "End Time         : " + (isActive ? "-" : string(row["FullEndTime"])) + "\n"
                + "Duration         : " + formatDuration(elapsedSeconds) + (isStolen ? "\n" : (" (" + to_string(cost.billableMinutes) + " min billable)\n"))
                + string(60, '-') + "\n"
                + (isStolen ? "Billing          : Stolen - Not Billed (RM 0.00)\n"
                            : formatCostBreakdown(hourlyRate, cost, hasDiscount, discountPercent, isActive ? "CURRENT ESTIMATE " : "TOTAL PAID       ")));
            if (isActive) needsRefresh = true;
            continue;
        }

        bool rentalNeedsRefresh = false;
        while (true) {
            if (rentalNeedsRefresh) {
                if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return;
                if (!Util::fetchResult(liveResult, "[INFO] Rental #" + to_string(page.id) + " no longer exists.",
                                       Query::getRentalDetails, db, page.id)) {
                    needsRefresh = true;
                    break;
                }
                if (!liveResult[0]["FullEndTime"].is_null()) {
                    Util::showMessage("[INFO] Rental #" + to_string(page.id) + " has already been closed.");
                    needsRefresh = true;
                    break;
                }
                rentalNeedsRefresh = false;
            }
            const mysqlpp::Row& activeRow = liveResult[0];
            char activeRiderRole = activeRow["RiderRole"].at(0);
            long long activeElapsedSeconds = static_cast<long long>(activeRow["ElapsedSeconds"]);
            RentalCost activeCost = calculateCost(
                activeElapsedSeconds, static_cast<double>(activeRow["HourlyRate"]),
                static_cast<double>(activeRow["DiscountPercent"]));

            int riderUserID = static_cast<int>(activeRow["RawUserID"]);
            string riderName = string(activeRow["RiderName"]);
            string riderUsername = string(activeRow["Rider"]);
            int bikeID = static_cast<int>(activeRow["RawBikeID"]);
            string modelName = string(activeRow["RawModelName"]);

            bool riderIsPrivileged = (activeRiderRole == 'A' || activeRiderRole == 'E');
            bool hasOpenRepairs = static_cast<int>(activeRow["RiderOpenRepairs"]) > 0;
            bool canBanRider = (riderUserID != currentUserID) && (currentRole == 'A' || !riderIsPrivileged) && !hasOpenRepairs;
            long long stolenThresholdSeconds = static_cast<long long>(Settings::stolenHours) * 3600LL;
            bool canMarkStolen = (activeElapsedSeconds >= stolenThresholdSeconds);
            const Util::MenuItem items[] = {
                { "Force Return Bike", 1 },
                { canMarkStolen ? (canBanRider ? "Mark Bike Stolen (& Ban User)" : "Mark Bike Stolen") : "", 2 },
                { "Return to Rentals", 3 }
            };

            int choice = Util::selectMenu("Manage Active Rental #" + to_string(page.id), items, 66,
                "  Rider           : " + riderName + " (" + riderUsername
                + " - " + UserManagement::getRoleDisplayName(activeRiderRole) + ")\n"
                + "  Bike            : #" + to_string(bikeID) + " (" + modelName + ")\n"
                + "  Last Location   : " + string(activeRow["CurrentLocation"]) + "\n"
                + "  Start Time      : " + string(activeRow["FullStartTime"]) + "\n"
                + "  Elapsed Time    : " + formatDuration(activeElapsedSeconds)
                + " (" + to_string(activeCost.billableMinutes) + " min billable)\n"
                + "  Estimated Fee   : RM " + Util::formatNumber(activeCost.totalPayable) + "\n"
                + (!canMarkStolen
                    ? ("  Mark Stolen     : Available after " + to_string(Settings::stolenHours) + " hr(s) elapsed\n")
                    : ""));
            needsRefresh = true;
            if (choice == 3) break;
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return;
            rentalNeedsRefresh = true;

            if (choice == 1) {
                string dropOffName;
                int dropOffLocationID = BikeManagement::selectLocation(
                    db, dropOffName, "Force Return Bike #" + to_string(bikeID) + " - Select Location", true);
                if (dropOffLocationID <= 0) continue;
                if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return;

                Util::printHeader("Confirm Force Return", 60, '-');
                cout << "Rental ID        : #" << page.id << "\n"
                     << "Rider            : " << riderName << " (" << riderUsername << ")\n"
                     << "Bike             : #" << bikeID << " (" << modelName << ")\n"
                     << "Drop-off Location: " << dropOffName << "\n";
                Util::printDivider();

                if (Util::confirm("Force close this rental and dock Bike #" + to_string(bikeID) + " here? (y/n): ")) {
                    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return;
                    int returnStatus = 0;
                    if (Util::runQuery(returnStatus, "Force return failed",
                                       Query::returnBike, db, page.id, bikeID, dropOffLocationID, nullptr)) {
                        Util::showMessage(returnStatus > 0
                            ? ("[SUCCESS] Rental #" + to_string(page.id) + " closed.\n"
                               "Bike #" + to_string(bikeID) + " docked at " + dropOffName + " (State: Low Battery 'L').")
                            : (returnStatus == -2
                                ? "[ERROR] Selected drop-off location no longer exists. Please choose another location."
                                : (returnStatus < 0
                                    ? "[ERROR] Selected drop-off location is now full. Please choose another location."
                                    : ("[INFO] Rental #" + to_string(page.id) + " has already been closed."))));
                        if (returnStatus >= 0) break;
                    }
                }
            } else if (choice == 2 && canMarkStolen) {
                Util::printHeader("Mark Bike Stolen - Rental #" + to_string(page.id), 64, '-');
                cout << "WARNING: This action will:\n"
                     << "  1. Close Rental #" << page.id << "\n"
                     << "  2. Mark Bike #" << bikeID << " (" << modelName << ") as Stolen (State: S)\n"
                     << (canBanRider
                         ? ("  3. Ban & deactivate user '" + riderName + "' (" + riderUsername + ")\n\n")
                         : (riderUserID == currentUserID
                             ? "  3. [NOTE] Skipping auto-ban because this is your own account.\n\n"
                             : ((currentRole != 'A' && riderIsPrivileged)
                                 ? "  3. [NOTE] Skipping auto-ban (Staff cannot ban Staff or Admin accounts).\n\n"
                                 : "  3. [NOTE] Skipping auto-ban (user has open repair job(s)).\n\n")));

                if (Util::confirm("Confirm marking Bike #" + to_string(bikeID) + " as STOLEN? (y/n): ")) {
                    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return;
                    int stolenResult = 0;
                    if (Util::runQuery(stolenResult, "Failed to mark bike stolen",
                                       Query::markBikeStolen, db, page.id, bikeID, riderUserID,
                                       canBanRider, currentRole == 'A', stolenThresholdSeconds)) {
                        if (stolenResult == 0) {
                            Util::showMessage("[ERROR] Rental #" + to_string(page.id)
                                + " could not be marked stolen (it may have already been closed or has not reached the "
                                + to_string(Settings::stolenHours) + "-hour threshold).");
                        } else {
                            string banNotice = (stolenResult == 2)
                                ? ("\nUser '" + riderUsername + "' has been banned and deactivated.")
                                : (canBanRider
                                    ? ("\n[NOTE] User '" + riderUsername + "' could not be banned (already deactivated, privileged role, or has open repair/rental).")
                                    : "");
                            Util::showMessage("[SUCCESS] Rental #" + to_string(page.id) + " closed and Bike #"
                                + to_string(bikeID) + " marked as Stolen (S)." + banNotice);
                            break;
                        }
                    }
                }
            }
        }
    }
}
