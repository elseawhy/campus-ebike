#include "RentalManagement.h"
#include "Query.h"
#include "Settings.h"
#include "UserManagement.h"
#include "Util.h"
#include "bike/BikeManagement.h"
#include <iostream>

using namespace std;

RentalManagement::RentalCost RentalManagement::calculateCost(long long elapsedSeconds, double hourlyRate, char role) {
    int billableMinutes = (elapsedSeconds > 0) ? static_cast<int>((elapsedSeconds + 59) / 60) : 1;
    double standardFee = (billableMinutes / 60.0) * hourlyRate;
    double totalPayable = Settings::applyDiscount(standardFee, role);
    return { billableMinutes, standardFee, standardFee - totalPayable, totalPayable };
}

static string formatDuration(long long seconds) {
    return to_string(seconds / 3600) + "h "
         + to_string((seconds % 3600) / 60) + "m "
         + to_string(seconds % 60) + "s";
}

static string formatCostBreakdown(double hourlyRate,
                                  const RentalManagement::RentalCost& cost,
                                  char role,
                                  const string& totalLabel) {
    string text = "Standard Rate    : RM " + Util::formatNumber(hourlyRate) + " / hour\n"
                + "Standard Charge  : RM " + Util::formatNumber(cost.standardFee) + "\n";
    if (role == 'S') {
        text += "Student Discount : -RM " + Util::formatNumber(cost.discount)
              + " (" + Util::formatNumber(Settings::discount, -1) + "% off)\n";
    }
    return text + string(60, '-') + "\n" + totalLabel + ": RM " + Util::formatNumber(cost.totalPayable) + "\n";
}

void RentalManagement::handleRental(bool hasActiveRental, mysqlpp::StoreQueryResult& activeResult) {
    if (!hasActiveRental) {
        while (true) {
            string locationName;
            int locationID = BikeManagement::selectLocation(db, locationName, "Rent a Bike - Select Pick-up Location");
            if (locationID <= 0) return;

            mysqlpp::StoreQueryResult bikeResult;
            bool bikesNeedRefresh = true;
            while (true) {
                Util::PageChoice bikePage = Util::paginate(
                    bikesNeedRefresh, bikeResult,
                    { "Available Bikes at " + locationName, "Select Bike", 3,
                      "No available bikes currently at this location." },
                    Query::getStationBikes, db, locationID, true);
                if (bikePage.id <= 0 || bikePage.rowIndex < 0) break;

                int bikeID = bikePage.id;
                string modelName = string(bikeResult[bikePage.rowIndex]["Model Name"]);
                double hourlyRate = static_cast<double>(bikeResult[bikePage.rowIndex]["RawHourlyRate"]);
                bool isStudent = (currentRole == 'S');

                Util::printHeader("Rental Checkout Confirmation", 60, '=');
                cout << "Pick-up Location: " << locationName << "\n"
                     << "Selected Bike   : #" << bikeID << " (" << modelName << ")\n"
                     << "Standard Rate   : RM " << Util::formatNumber(hourlyRate) << " / hour\n"
                     << (isStudent
                         ? ("Pricing Tier    : Student (" + Util::formatNumber(Settings::discount, -1) + "% Discount Eligible!)\n"
                            "Discounted Rate : RM " + Util::formatNumber(Settings::applyDiscount(hourlyRate, currentRole)) + " / hour\n")
                         : "Pricing Tier    : Standard (Non-Student)\n");
                Util::printDivider();

                if (!Util::confirm("Confirm checkout and start rental? (y/n): ")) {
                    Util::showMessage("Rental checkout cancelled.");
                    continue;
                }

                int rentalID = 0;
                if (Util::runQuery(rentalID, "Failed to start rental session", Query::createRental, db, currentUserID, bikeID)) {
                    Util::showCard("Rental Session Started",
                        "Rental ID       : #" + to_string(rentalID) + "\n"
                        "Bike ID         : #" + to_string(bikeID) + " (" + modelName + ")\n"
                        "Pick-up Location: " + locationName + "\n"
                        "Status          : In Use ('I')\n"
                        + string(60, '-') + "\n"
                        + (isStudent ? ("[INFO] Student discount (" + Util::formatNumber(Settings::discount, -1) + "%) will automatically apply upon return.\n") : "")
                        + "[INFO] Enjoy your ride! When you are ready to return this bike,\n"
                        "       select 'Active Rental (Bike #" + to_string(bikeID) + ")' from the Main Menu.\n");
                }
                return;
            }
        }
    }

    for (bool refresh = activeResult.empty(); ; refresh = true) {
        if (!Util::fetchResult(refresh, activeResult, "", Query::getActiveRentalForUser, db, currentUserID)) return;

        const mysqlpp::Row& rental = activeResult[0];
        int rentalID = static_cast<int>(rental["RentalID"]);
        int bikeID = static_cast<int>(rental["BikeID"]);
        string modelName = string(rental["ModelName"]);
        string pickUpStationName = string(rental["LocationName"]);
        string startTime = string(rental["StartTime"]);
        long long seconds = static_cast<long long>(rental["ElapsedSeconds"]);
        double hourlyRate = static_cast<double>(rental["HourlyRate"]);

        RentalCost cost = calculateCost(seconds, hourlyRate, currentRole);

        string info = "Rental ID       : #" + to_string(rentalID) + "\n"
                    + "Bike ID         : #" + to_string(bikeID) + " (" + modelName + ")\n"
                    + "Pick-up Location: " + pickUpStationName + "\n"
                    + "Start Time      : " + startTime + "\n"
                    + "Elapsed Time    : " + formatDuration(seconds) + " ("
                    + to_string(cost.billableMinutes) + " minute(s) billable)\n"
                    + "Hourly Rate     : RM " + Util::formatNumber(hourlyRate) + " / hour\n"
                    + (currentRole == 'S'
                        ? ("Pricing Tier    : Student (" + Util::formatNumber(Settings::discount, -1) + "% Discount Applied)\n"
                           "Estimated Cost  : RM " + Util::formatNumber(cost.totalPayable)
                           + " (Standard: RM " + Util::formatNumber(cost.standardFee)
                           + ", Discount: -RM " + Util::formatNumber(cost.discount) + ")\n")
                        : ("Pricing Tier    : Standard (Non-Student)\n"
                           "Estimated Cost  : RM " + Util::formatNumber(cost.totalPayable) + "\n"));

        const string options[] = { "Return Bike & End Trip", "Return to Main Menu" };
        if (Util::selectMenu("Ongoing Bike Rental", options, 60, info) == 2) return;

        string dropOffStationName;
        int dropOffStationID = BikeManagement::selectLocation(
            db, dropOffStationName, "Return Bike - Select Drop-off Location", true);
        if (dropOffStationID <= 0) continue;

        if (!Util::fetchResult(activeResult, "[INFO] This rental session has already been closed.",
                               Query::getActiveRentalForUser, db, currentUserID)) {
            return;
        }
        RentalCost finalCost = calculateCost(
            static_cast<long long>(activeResult[0]["ElapsedSeconds"]), hourlyRate, currentRole);

        Util::printHeader("Confirm Trip Return", 60, '=');
        cout << "Drop-off Location: " << dropOffStationName << "\n"
             << "Total Duration   : " << finalCost.billableMinutes << " minute(s)\n"
             << formatCostBreakdown(hourlyRate, finalCost, currentRole, "Total Payable    ");
        Util::printDivider();

        if (!Util::confirm("Confirm return and complete payment? (y/n): ")) {
            Util::showMessage("Bike return cancelled. Ride session remains active.");
            continue;
        }

        if (Util::runQuery("Failed to complete rental", Query::returnBike, db, rentalID, bikeID, dropOffStationID)) {
            Util::showCard("Trip Completed - Rental Receipt",
                "Rental ID        : #" + to_string(rentalID) + "\n"
                "Bike ID          : #" + to_string(bikeID) + " (" + modelName + ")\n"
                "Pick-up Location : " + pickUpStationName + "\n"
                "Drop-off Location: " + dropOffStationName + "\n"
                "Start Time       : " + startTime + "\n"
                "Total Duration   : " + to_string(finalCost.billableMinutes) + " minute(s)\n"
                + string(60, '-') + "\n"
                + formatCostBreakdown(hourlyRate, finalCost, currentRole, "TOTAL AMOUNT PAID")
                + string(60, '-') + "\n"
                + "Bike #" + to_string(bikeID) + " docked at " + dropOffStationName
                + " and state set to Low Battery ('L').\n");
            return;
        }
    }
}

void RentalManagement::viewRentals(bool manageAll) {
    mysqlpp::StoreQueryResult result;
    bool needsRefresh = true;
    Util::PageConfig pageConfig = manageAll
        ? Util::PageConfig{ "MANAGE RENTALS", "Select Rental", 7, "No rentals recorded in the system yet." }
        : Util::PageConfig{ "MY RENTAL HISTORY", "View Receipt", 6, "You have no rental history yet." };

    while (true) {
        Util::PageChoice page = Util::paginate(
            needsRefresh, result, pageConfig, Query::getRentalHistory, db, manageAll ? 0 : currentUserID);
        if (page.id <= 0 || page.rowIndex < 0) return;

        const mysqlpp::Row& row = result[page.rowIndex];
        char riderRole = row["RiderRole"].at(0);
        long long elapsedSeconds = static_cast<long long>(row["ElapsedSeconds"]);
        double hourlyRate = static_cast<double>(row["HourlyRate"]);
        RentalCost cost = calculateCost(elapsedSeconds, hourlyRate, riderRole);
        bool isActive = row["FullEndTime"].is_null();

        if (!manageAll || !isActive) {
            Util::showCard("Rental Details #" + string(row["Rental ID"]),
                (manageAll
                    ? ("Rider            : " + string(row["RiderName"]) + " (" + string(row["RiderUsername"])
                       + " - " + UserManagement::getRoleDisplayName(riderRole) + ")\n")
                    : "")
                + "Bike             : #" + string(row["RawBikeID"]) + " (" + string(row["RawModelName"]) + ")\n"
                + "Status           : " + string(isActive ? "Active (Ongoing)" : "Completed") + "\n"
                + "Start Time       : " + string(row["FullStartTime"]) + "\n"
                + "End Time         : " + (isActive ? "-" : string(row["FullEndTime"])) + "\n"
                + "Duration         : " + formatDuration(elapsedSeconds) + " (" + to_string(cost.billableMinutes) + " min billable)\n"
                + string(60, '-') + "\n"
                + formatCostBreakdown(hourlyRate, cost, riderRole, isActive ? "CURRENT ESTIMATE " : "TOTAL PAID       "));
            continue;
        }

        int selectedRentalID = static_cast<int>(row["Rental ID"]);
        int riderUserID = static_cast<int>(row["RawUserID"]);
        string riderName = string(row["RiderName"]);
        string riderUsername = string(row["RiderUsername"]);
        int bikeID = static_cast<int>(row["RawBikeID"]);
        string modelName = string(row["RawModelName"]);

        string info = "  Rider           : " + riderName + " (" + riderUsername
                    + " - " + UserManagement::getRoleDisplayName(riderRole) + ")\n"
                    + "  Bike            : #" + to_string(bikeID) + " (" + modelName + ")\n"
                    + "  Last Location   : " + string(row["CurrentLocation"]) + "\n"
                    + "  Start Time      : " + string(row["FullStartTime"]) + "\n"
                    + "  Elapsed Time    : " + formatDuration(elapsedSeconds)
                    + " (" + to_string(cost.billableMinutes) + " min billable)\n"
                    + "  Estimated Fee   : RM " + Util::formatNumber(cost.totalPayable) + "\n";

        bool canBanRider = (riderUserID != currentUserID) && (currentRole == 'A' || (riderRole != 'A' && riderRole != 'E'));
        const string options[] = {
            "Force Return Bike",
            canBanRider ? "Mark Bike Stolen (& Ban User)" : "Mark Bike Stolen",
            "Return to Rentals"
        };

        int choice = Util::selectMenu("Manage Active Rental #" + to_string(selectedRentalID), options, 66, info);
        if (choice == 1) {
            string dropOffName;
            int dropOffLocationID = BikeManagement::selectLocation(
                db, dropOffName, "Force Return Bike #" + to_string(bikeID) + " - Select Location", true);
            if (dropOffLocationID <= 0) continue;

            Util::printHeader("Confirm Force Return", 60, '-');
            cout << "Rental ID        : #" << selectedRentalID << "\n"
                 << "Rider            : " << riderName << " (" << riderUsername << ")\n"
                 << "Bike             : #" << bikeID << " (" << modelName << ")\n"
                 << "Drop-off Location: " << dropOffName << "\n";
            Util::printDivider();

            if (Util::confirm("Force close this rental and dock Bike #" + to_string(bikeID) + " here? (y/n): ") &&
                Util::runQuery("Force return failed", Query::returnBike, db, selectedRentalID, bikeID, dropOffLocationID)) {
                Util::showMessage("[SUCCESS] Rental #" + to_string(selectedRentalID) + " closed.\n"
                                  "Bike #" + to_string(bikeID) + " docked at " + dropOffName + " (State: Low Battery 'L').");
                needsRefresh = true;
            }
        } else if (choice == 2) {
            Util::printHeader("Mark Bike Stolen - Rental #" + to_string(selectedRentalID), 64, '-');
            cout << "WARNING: This action will:\n"
                 << "  1. Close Rental #" << selectedRentalID << "\n"
                 << "  2. Mark Bike #" << bikeID << " (" << modelName << ") as Stolen (State: S)\n"
                 << (canBanRider
                     ? ("  3. Ban & deactivate user '" + riderName + "' (" + riderUsername + ")\n\n")
                     : (riderUserID == currentUserID
                         ? "  3. [NOTE] Skipping auto-ban because this is your own account.\n\n"
                         : "  3. [NOTE] Skipping auto-ban (Staff cannot ban Staff or Admin accounts).\n\n"));

            if (Util::confirm("Confirm marking Bike #" + to_string(bikeID) + " as STOLEN? (y/n): ") &&
                Util::runQuery("Failed to mark bike stolen", Query::markBikeStolen, db, selectedRentalID, bikeID, riderUserID, canBanRider)) {
                Util::showMessage("[SUCCESS] Rental #" + to_string(selectedRentalID) + " closed and Bike #"
                                  + to_string(bikeID) + " marked as Stolen (S)."
                                  + (canBanRider ? ("\nUser '" + riderUsername + "' has been banned and deactivated.") : ""));
                needsRefresh = true;
            }
        }
    }
}
