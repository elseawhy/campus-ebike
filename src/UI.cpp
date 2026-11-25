#include "UI.h"
#include "Settings.h"
#include "bike/BikeManagement.h"
#include "user/UserManagement.h"
#include "rental/RentalManagement.h"
#include "Report.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

UI::UI(Database& db) 
    : db(db), loggedIn(false), currentUserID(-1), currentRole('\0'), currentUserName("") {}

string UI::getRoleDisplayName() const {
    return UserManagement::getRoleDisplayName(currentRole);
}

bool UI::isLoggedIn() const {
    return loggedIn;
}

void UI::logout() {
    loggedIn = false;
    currentUserID = -1;
    currentRole = '\0';
    currentUserName = "";
    Util::clearScreen();
    cout << "You have been logged out.\n\n";
}

void UI::authMenu() {
    const string options[] = {
        "Login",
        "Register",
        "Exit"
    };

    switch (Util::selectMenu("Campus E-Bike Rental System", options, 50)) {
        case 1:
            login();
            break;
        case 2:
            UserManagement::registerAccount(db);
            break;
        case 3:
            cout << "Exiting the program. Goodbye!\n";
            exit(0);
        default:
            break;
    }
}

void UI::login() {
    const int maxAttempts = 3;
    int attempts = 0;

    while (attempts < maxAttempts) {
        Util::clearScreen();
        Util::printHeader("User Login", 50, '-');

        if (attempts > 0) {
            int remaining = maxAttempts - attempts;
            cout << "Notice: " << remaining << " login attempt(s) remaining.\n";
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

            if (result && !result.empty()) {
                currentUserID   = result[0]["UserID"];
                currentUserName = result[0]["Name"].c_str();
                currentRole     = result[0]["Role"].c_str()[0]; // 'S', 'N', 'E', or 'A'
                loggedIn        = true;

                Util::clearScreen();
                return;
            } else {
                attempts++;
                int remaining = maxAttempts - attempts;
                Util::clearScreen();
                if (remaining > 0) {
                    cout << "[ERROR] Invalid username or password. " << remaining << " attempt(s) remaining.\n\n";
                    Util::pause();
                } else {
                    cout << "[ERROR] Maximum login attempts reached. Returning to main menu.\n\n";
                    Util::pause();
                    return;
                }
            }
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Database query error: " << exception.what() << "\n\n";
            Util::pause();
            return;
        }
    }
}

string UI::getDashboardHeader(bool hasActiveRental, const mysqlpp::StoreQueryResult& activeRentalResult) {
    string header = string(60, '-') + "\n";

    if (currentRole == 'S' || currentRole == 'N') {
        if (hasActiveRental && !activeRentalResult.empty()) {
            int bikeID = static_cast<int>(activeRentalResult[0]["BikeID"]);
            string model = activeRentalResult[0]["ModelName"].c_str();
            long long elapsedSec = static_cast<long long>(activeRentalResult[0]["ElapsedSeconds"]);
            double rate = static_cast<double>(activeRentalResult[0]["HourlyRate"]);
            int elapsedMins = static_cast<int>((elapsedSec + 59) / 60);
            if (elapsedMins < 1) elapsedMins = 1;
            double fee = (elapsedMins / 60.0) * rate;
            if (currentRole == 'S') fee *= (1.0 - (Settings::discount / 100.0));

            header += " [ACTIVE TRIP]  Bike #" + to_string(bikeID) + " (" + model + ")\n";
            header += " [PICK-UP]      " + string(activeRentalResult[0]["LocationName"].c_str()) + "\n";
            header += " [ELAPSED]      " + to_string(elapsedSec / 60) + " min(s) elapsed | Current Est: RM "
                    + Util::formatMoney(fee) + "\n";
        } else {
            UserRentalSummary userStats = Query::getUserRentalSummary(db, currentUserID, currentRole);
            BikeDashboardStats bikeStats = Query::getBikeDashboardStats(db);

            header += " [MY STATS]   Total Rides : " + to_string(userStats.totalCompletedRides) + " trip(s) completed\n";
            if (userStats.hasLastRide) {
                header += " [LAST RIDE]  Bike #" + to_string(userStats.lastBikeID) + " (" + userStats.lastModelName
                        + ") | " + to_string(userStats.lastMinutes) + " mins | RM "
                        + Util::formatMoney(userStats.lastFee) + "\n";
            } else {
                header += " [LAST RIDE]  No past trips yet. Ready for your first ride!\n";
            }
            header += " [CAMPUS]     " + to_string(bikeStats.availableCount) + " bike(s) available across "
                    + to_string(bikeStats.totalLocations) + " station(s)\n";
        }
    } else if (currentRole == 'E') {
        BikeDashboardStats bikeStats = Query::getBikeDashboardStats(db);
        mysqlpp::StoreQueryResult activeRepair;
        try {
            activeRepair = Query::getActiveRepairForStaff(db, currentUserID);
        } catch (...) {}

        header += " [WORK QUEUE]   " + to_string(bikeStats.lowBatteryCount) + " bike(s) need charging | "
                + to_string(bikeStats.damagedCount) + " damaged bike(s)\n";
        if (activeRepair && !activeRepair.empty()) {
            header += " [MY TICKET]    Ongoing Repair: Bike #" + string(activeRepair[0]["BikeID"].c_str())
                    + " (" + string(activeRepair[0]["ModelName"].c_str()) + ")\n";
        } else {
            header += " [MY TICKET]    No active repair ticket assigned\n";
        }
        int operational = bikeStats.availableCount + bikeStats.inUseCount;
        int readyPct = (bikeStats.totalBikes > 0) ? (operational * 100 / bikeStats.totalBikes) : 0;
        header += " [FLEET STATUS] " + to_string(bikeStats.availableCount) + " / " + to_string(bikeStats.totalBikes)
                + " bikes available (" + to_string(readyPct) + "% operational)\n";
    } else if (currentRole == 'A') {
        BikeDashboardStats bikeStats = Query::getBikeDashboardStats(db);
        int totalUsers = Query::countTotalUsers(db);
        int attentionNeeded = bikeStats.lowBatteryCount + bikeStats.chargingCount +
                              bikeStats.damagedCount + bikeStats.repairCount;

        header += " [ACTIVE RENTALS] " + to_string(bikeStats.inUseCount) + " active rental(s) on campus right now\n";
        header += " [FLEET HEALTH]   " + to_string(bikeStats.availableCount) + " Available | "
                + to_string(attentionNeeded) + " Need Attention | " + to_string(bikeStats.totalBikes) + " Total\n";
        header += " [USER BASE]      " + to_string(totalUsers) + " registered account(s)\n";
    }

    return header;
}

void UI::mainMenu() {
    bool hasActiveRental = false;
    int activeBikeID = 0;
    mysqlpp::StoreQueryResult activeRentalResult;
    try {
        activeRentalResult = Query::getActiveRentalForUser(db, currentUserID);
        if (activeRentalResult && !activeRentalResult.empty()) {
            hasActiveRental = true;
            activeBikeID = static_cast<int>(activeRentalResult[0]["BikeID"]);
        }
    } catch (const mysqlpp::Exception&) {
        // Fallback silently if query fails
    }

    string info = "Logged in as: " + currentUserName + " (" + getRoleDisplayName();
    if (currentRole == 'S') {
        info += " - " + to_string(static_cast<int>(Settings::discount)) + "% Discount";
    }
    info += ")\n";

    info += getDashboardHeader(hasActiveRental, activeRentalResult);

    int action = 0;
    if (currentRole != 'A' && currentRole != 'E') {
        const string options[] = {
            "Manage Profile",
            hasActiveRental ? ("Active Rental (Bike #" + to_string(activeBikeID) + ")") : "Rent a Bike",
            "Rental History",
            "Logout"
        };
        action = Util::selectMenu("Campus E-Bike Rental System", options, 60, info);
        if (action == 4) action = 8;
    } else if (currentRole == 'E') {
        const string options[] = {
            "Manage Profile",
            hasActiveRental ? ("Active Rental (Bike #" + to_string(activeBikeID) + ")") : "Rent a Bike",
            "Rental History",
            "Bike Management",
            "Logout"
        };
        action = Util::selectMenu("Campus E-Bike Rental System", options, 60, info);
        if (action == 5) action = 8;
    } else if (currentRole == 'A') {
        const string options[] = {
            "Manage Profile",
            hasActiveRental ? ("Active Rental (Bike #" + to_string(activeBikeID) + ")") : "Rent a Bike",
            "Rental History",
            "Bike Management",
            "User Management",
            "Analytics & Reports",
            "System Settings",
            "Logout"
        };
        action = Util::selectMenu("Campus E-Bike Rental System", options, 60, info);
    }

    switch (action) {
        case 1:
            UserManagement::manageProfile(db, currentUserID, currentUserName);
            break;
        case 2: {
            RentalManagement rentalManagement(db, currentUserID, currentRole);
            if (hasActiveRental) {
                rentalManagement.activeRental();
            } else {
                rentalManagement.rentBike();
            }
            break;
        }
        case 3:
            Util::printHeader("Rental History", 55, '=');
            cout << "\n[INFO] Rental History feature is under development.\n\n";
            Util::pause();
            break;
        case 4: {
            BikeManagement bikeManagement(db, currentUserID, currentRole);
            bikeManagement.menu();
            break;
        }
        case 5: {
            UserManagement userManagement(db, currentUserID);
            userManagement.menu();
            break;
        }
        case 6:
            Report::viewDashboard(db);
            break;
        case 7:
            Settings::manageSettings();
            break;
        case 8:
            logout();
            return;
    }
}
