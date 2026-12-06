#include "UI.h"
#include "Query.h"
#include "RentalManagement.h"
#include "Report.h"
#include "Settings.h"
#include "UserManagement.h"
#include "Util.h"
#include "bike/BikeManagement.h"
#include <iostream>

using namespace std;

void UI::authMenu() {
    const string options[] = { "Login", "Register", "Exit" };
    switch (Util::selectMenu("Campus E-Bike Rental System", options, 50)) {
        case 1: login(); break;
        case 2: UserManagement::registerAccount(db); break;
        case 3:
            cout << "Exiting the program. Goodbye!\n";
            exit(0);
    }
}

void UI::login() {
    for (int attempts = 0; attempts < 3; ++attempts) {
        Util::printHeader("User Login", 50, '-');
        if (attempts > 0) {
            cout << "Notice: " << (3 - attempts) << " login attempt(s) remaining.\n";
            Util::printDivider(50, '-');
        }

        string username = Util::readLine("Enter Username (or 0 to cancel): ");
        if (username.empty() || username == "0") return;

        string password = Util::readPassword("Enter Password (or 0 to cancel): ");
        if (password == "0") return;
        Util::printDivider(50, '-');

        mysqlpp::StoreQueryResult result;
        if (!Util::runQueryResult(result, "Database query error", Query::authenticate, db, username, password)) {
            return;
        }

        if (!result.empty()) {
            const mysqlpp::Row& row = result[0];
            if (!row["DeletionDate"].is_null()) {
                Util::showCard("Account Deactivated",
                    "[ERROR] This account has been deactivated.\n"
                    "Reason : " + (row["DeletionReason"].is_null() ? "No reason provided" : string(row["DeletionReason"])) + "\n"
                    "Date   : " + string(row["DeletionDate"]) + "\n\n",
                    55);
                return;
            }

            currentUserID   = row["UserID"];
            currentUserName = string(row["Name"]);
            currentRole     = row["Role"].at(0);
            return;
        }

        Util::showMessage(attempts + 1 < 3
            ? "[ERROR] Invalid username or password. " + to_string(2 - attempts) + " attempt(s) remaining."
            : "[ERROR] Maximum login attempts reached. Returning to main menu.");
    }
}

string UI::riderHeader(const mysqlpp::StoreQueryResult& activeRentalResult) {
    if (!activeRentalResult.empty()) {
        const mysqlpp::Row& rental = activeRentalResult[0];
        long long elapsedSeconds = static_cast<long long>(rental["ElapsedSeconds"]);
        double totalPayable = RentalManagement::calculateCost(
            elapsedSeconds, static_cast<double>(rental["HourlyRate"]), currentRole).totalPayable;

        return " [ACTIVE TRIP]  Bike #" + string(rental["BikeID"]) + " (" + string(rental["ModelName"]) + ")\n"
             + " [PICK-UP]      " + string(rental["LocationName"]) + "\n"
             + " [ELAPSED]      " + to_string(elapsedSeconds / 60) + " min(s) elapsed | Current Est: RM "
             + Util::formatMoney(totalPayable) + "\n";
    }

    UserRentalSummary userStats = Query::getUserRentalSummary(db, currentUserID);
    string lastRideLine = " [LAST RIDE]  No past trips yet. Ready for your first ride!\n";
    if (userStats.hasLastRide) {
        RentalManagement::RentalCost lastCost = RentalManagement::calculateCost(
            userStats.lastElapsedSeconds, userStats.lastHourlyRate, currentRole);
        lastRideLine = " [LAST RIDE]  Bike #" + to_string(userStats.lastBikeID) + " (" + userStats.lastModelName
                     + ") | " + to_string(lastCost.billableMinutes) + " mins | RM "
                     + Util::formatMoney(lastCost.totalPayable) + "\n";
    }

    return " [MY STATS]   Total Rides : " + to_string(userStats.totalCompletedRides) + " trip(s) completed\n"
         + lastRideLine
         + " [CAMPUS]     " + to_string(userStats.availableBikes) + " bike(s) available across "
         + to_string(userStats.totalLocations) + " location(s)\n";
}

string UI::staffHeader() {
    BikeDashboardStats bikeStats = Query::getBikeDashboardStats(db, false, currentUserID);
    int operationalPercent = (bikeStats.totalBikes > 0)
        ? ((bikeStats.availableCount + bikeStats.inUseCount) * 100 / bikeStats.totalBikes)
        : 0;

    return " [WORK QUEUE]   " + to_string(bikeStats.lowBatteryCount) + " bike(s) need charging | "
         + to_string(bikeStats.damagedCount) + " damaged bike(s)\n"
         + (bikeStats.activeRepairBikeID > 0
             ? (" [MY TICKET]    Ongoing Repair: Bike #" + to_string(bikeStats.activeRepairBikeID)
                + " (" + bikeStats.activeRepairModel + ")\n")
             : " [MY TICKET]    No active repair ticket assigned\n")
         + " [FLEET STATUS] " + to_string(bikeStats.availableCount) + " / " + to_string(bikeStats.totalBikes)
         + " bikes available (" + to_string(operationalPercent) + "% operational)\n";
}

string UI::adminHeader() {
    BikeDashboardStats bikeStats = Query::getBikeDashboardStats(db, true);
    return " [ACTIVE RENTALS] " + to_string(bikeStats.inUseCount) + " active rental(s) on campus right now\n"
         + " [FLEET HEALTH]   " + to_string(bikeStats.availableCount) + " Available | "
         + to_string(bikeStats.lowBatteryCount + bikeStats.chargingCount + bikeStats.damagedCount + bikeStats.repairCount)
         + " Need Attention | " + to_string(bikeStats.totalBikes) + " Total\n"
         + " [USER BASE]      " + to_string(bikeStats.activeUsers) + " registered account(s)\n";
}

void UI::mainMenu() {
    mysqlpp::StoreQueryResult activeRentalResult;
    Util::runQueryResult(activeRentalResult, "", Query::getActiveRentalForUser, db, currentUserID);
    bool hasActiveRental = !activeRentalResult.empty();
    bool isAdmin = (currentRole == 'A');
    bool isStaffOrAdmin = (currentRole == 'E' || isAdmin);

    string info = "Logged in as: " + currentUserName + " (" + UserManagement::getRoleDisplayName(currentRole) + ")\n"
                + string(60, '-') + "\n"
                + (isAdmin ? adminHeader() : (currentRole == 'E' ? staffHeader() : riderHeader(activeRentalResult)));

    const Util::MenuItem items[] = {
        { "Manage Profile", 1 },
        { hasActiveRental ? ("Active Rental (Bike #" + string(activeRentalResult[0]["BikeID"]) + ")") : "Rent a Bike", 2 },
        { "Rental History", 3 },
        { isStaffOrAdmin ? "Bike Management" : "", 4 },
        { isAdmin ? "User Management" : "", 5 },
        { isStaffOrAdmin ? "Rental Management" : "", 6 },
        { isAdmin ? "Analytics & Reports" : "", 7 },
        { isAdmin ? "System Settings" : "", 8 },
        { "Logout", 9 }
    };

    switch (Util::selectMenu("Campus E-Bike Rental System", items, 60, info)) {
        case 1: UserManagement::manageProfile(db, currentUserID, currentUserName); break;
        case 2:
            hasActiveRental
                ? RentalManagement(db, currentUserID, currentRole).activeRental(activeRentalResult)
                : RentalManagement(db, currentUserID, currentRole).rentBike();
            break;
        case 3: RentalManagement(db, currentUserID, currentRole).rentalHistory(); break;
        case 4: BikeManagement(db, currentUserID, currentRole).menu(); break;
        case 5: UserManagement(db, currentUserID).menu(); break;
        case 6: RentalManagement(db, currentUserID, currentRole).menu(); break;
        case 7: Report::viewDashboard(db); break;
        case 8: Settings::manageSettings(); break;
        case 9:
            currentUserID = -1;
            currentRole = '\0';
            currentUserName.clear();
            break;
    }
}
