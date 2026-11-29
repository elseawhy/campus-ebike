#include "UI.h"
#include "Settings.h"
#include "bike/BikeManagement.h"
#include "user/UserManagement.h"
#include "rental/RentalManagement.h"
#include "Report.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

UI::UI(Database& db)
    : db(db), loggedIn(false), currentUserID(-1), currentRole('\0') {}

bool UI::isLoggedIn() const {
    return loggedIn;
}

void UI::logout() {
    loggedIn = false;
    currentUserID = -1;
    currentRole = '\0';
    currentUserName.clear();
    Util::clearScreen();
    cout << "You have been logged out.\n\n";
}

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
        Util::clearScreen();
        Util::printHeader("User Login", 50, '-');

        if (attempts > 0) {
            cout << "Notice: " << (3 - attempts) << " login attempt(s) remaining.\n";
            Util::printDivider(50, '-');
        }

        string username = Util::readLine("Enter Username (or 0 to cancel): ");
        if (username.empty() || username == "0") {
            Util::clearScreen();
            return;
        }

        string password = Util::readPassword("Enter Password (or 0 to cancel): ");
        if (password == "0") {
            Util::clearScreen();
            return;
        }
        Util::printDivider(50, '-');

        try {
            mysqlpp::StoreQueryResult result = Query::authenticate(db, username, password);

            if (!result.empty()) {
                if (!result[0]["DeletionDate"].is_null()) {
                    Util::clearScreen();
                    Util::printHeader("Account Deactivated", 55, '=');
                    cout << "[ERROR] This account has been deactivated.\n"
                         << "Reason : "
                         << (result[0]["DeletionReason"].is_null() ? "No reason provided" : string(result[0]["DeletionReason"]))
                         << "\nDate   : " << result[0]["DeletionDate"] << "\n\n";
                    Util::printDivider(55, '=');
                    Util::pause();
                    return;
                }

                currentUserID   = result[0]["UserID"];
                currentUserName = string(result[0]["Name"]);
                currentRole     = result[0]["Role"].at(0);
                loggedIn        = true;

                Util::clearScreen();
                return;
            }

            Util::clearScreen();
            cout << (attempts + 1 < 3
                ? "[ERROR] Invalid username or password. " + to_string(2 - attempts) + " attempt(s) remaining.\n\n"
                : "[ERROR] Maximum login attempts reached. Returning to main menu.\n\n");
            Util::pause();
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Database query error: " << exception.what() << "\n\n";
            Util::pause();
            return;
        }
    }
}

string UI::riderHeader(const mysqlpp::StoreQueryResult& activeRentalResult) {
    if (!activeRentalResult.empty()) {
        long long elapsedSec = static_cast<long long>(activeRentalResult[0]["ElapsedSeconds"]);
        RentalManagement::RentalCost est = RentalManagement::calculateCost(
            elapsedSec, static_cast<double>(activeRentalResult[0]["HourlyRate"]), currentRole);

        return " [ACTIVE TRIP]  Bike #" + string(activeRentalResult[0]["BikeID"]) + " (" + string(activeRentalResult[0]["ModelName"]) + ")\n"
             + " [PICK-UP]      " + string(activeRentalResult[0]["LocationName"]) + "\n"
             + " [ELAPSED]      " + to_string(elapsedSec / 60) + " min(s) elapsed | Current Est: RM "
             + Util::formatMoney(est.totalPayable) + "\n";
    }

    UserRentalSummary userStats = Query::getUserRentalSummary(db, currentUserID, currentRole);
    BikeDashboardStats bikeStats = Query::getBikeDashboardStats(db);

    string header = " [MY STATS]   Total Rides : " + to_string(userStats.totalCompletedRides) + " trip(s) completed\n";
    if (userStats.hasLastRide) {
        header += " [LAST RIDE]  Bike #" + to_string(userStats.lastBikeID) + " (" + userStats.lastModelName
                + ") | " + to_string(userStats.lastMinutes) + " mins | RM "
                + Util::formatMoney(userStats.lastFee) + "\n";
    } else {
        header += " [LAST RIDE]  No past trips yet. Ready for your first ride!\n";
    }
    header += " [CAMPUS]     " + to_string(bikeStats.availableCount) + " bike(s) available across "
            + to_string(bikeStats.totalLocations) + " location(s)\n";
    return header;
}

string UI::staffHeader() {
    BikeDashboardStats bikeStats = Query::getBikeDashboardStats(db);
    mysqlpp::StoreQueryResult activeRepair;
    try {
        activeRepair = Query::getActiveRepairForStaff(db, currentUserID);
    } catch (const mysqlpp::Exception&) {
        // Fallback silently if query fails
    }

    string header = " [WORK QUEUE]   " + to_string(bikeStats.lowBatteryCount) + " bike(s) need charging | "
                  + to_string(bikeStats.damagedCount) + " damaged bike(s)\n";
    if (!activeRepair.empty()) {
        header += " [MY TICKET]    Ongoing Repair: Bike #" + string(activeRepair[0]["BikeID"])
                + " (" + string(activeRepair[0]["ModelName"]) + ")\n";
    } else {
        header += " [MY TICKET]    No active repair ticket assigned\n";
    }
    header += " [FLEET STATUS] " + to_string(bikeStats.availableCount) + " / " + to_string(bikeStats.totalBikes)
            + " bikes available ("
            + to_string((bikeStats.totalBikes > 0) ? ((bikeStats.availableCount + bikeStats.inUseCount) * 100 / bikeStats.totalBikes) : 0)
            + "% operational)\n";
    return header;
}

string UI::adminHeader() {
    BikeDashboardStats bikeStats = Query::getBikeDashboardStats(db, true);
    int attentionNeeded = bikeStats.lowBatteryCount + bikeStats.chargingCount +
                          bikeStats.damagedCount + bikeStats.repairCount;

    return " [ACTIVE RENTALS] " + to_string(bikeStats.inUseCount) + " active rental(s) on campus right now\n"
         + " [FLEET HEALTH]   " + to_string(bikeStats.availableCount) + " Available | "
         + to_string(attentionNeeded) + " Need Attention | " + to_string(bikeStats.totalBikes) + " Total\n"
         + " [USER BASE]      " + to_string(bikeStats.activeUsers) + " registered account(s)\n";
}

void UI::mainMenu() {
    mysqlpp::StoreQueryResult activeRentalResult;
    try {
        activeRentalResult = Query::getActiveRentalForUser(db, currentUserID);
    } catch (const mysqlpp::Exception&) {}
    bool hasActiveRental = !activeRentalResult.empty();

    string info = "Logged in as: " + currentUserName + " (" + UserManagement::getRoleDisplayName(currentRole) + ")\n"
                + string(60, '-') + "\n";

    string bikeOption = hasActiveRental ? ("Active Rental (Bike #" + string(activeRentalResult[0]["BikeID"]) + ")") : "Rent a Bike";
    int action = 0;
    switch (currentRole) {
        case 'E': {
            info += staffHeader();
            const string options[] = {
                "Manage Profile", bikeOption, "Rental History", "Bike Management", "Logout"
            };
            const int staffActions[] = {0, 1, 2, 3, 4, 9};
            action = staffActions[Util::selectMenu("Campus E-Bike Rental System", options, 60, info)];
            break;
        }
        case 'A': {
            info += adminHeader();
            const string options[] = {
                "Manage Profile", bikeOption, "Rental History", "Bike Management",
                "User Management", "Rental Management", "Analytics & Reports", "System Settings", "Logout"
            };
            action = Util::selectMenu("Campus E-Bike Rental System", options, 60, info);
            break;
        }
        default: {
            info += riderHeader(activeRentalResult);
            const string options[] = {
                "Manage Profile", bikeOption, "Rental History", "Logout"
            };
            const int riderActions[] = {0, 1, 2, 3, 9};
            action = riderActions[Util::selectMenu("Campus E-Bike Rental System", options, 60, info)];
            break;
        }
    }

    switch (action) {
        case 1: UserManagement::manageProfile(db, currentUserID, currentUserName); break;
        case 2: {
            RentalManagement rentalManagement(db, currentUserID, currentRole);
            if (hasActiveRental) rentalManagement.activeRental(activeRentalResult);
            else rentalManagement.rentBike();
            break;
        }
        case 3: RentalManagement(db, currentUserID, currentRole).rentalHistory(); break;
        case 4: BikeManagement(db, currentUserID, currentRole).menu(); break;
        case 5: UserManagement(db, currentUserID).menu(); break;
        case 6: RentalManagement(db, currentUserID, currentRole).menu(); break;
        case 7: Report::viewDashboard(db); break;
        case 8: Settings::manageSettings(); break;
        case 9: logout(); break;
    }
}
