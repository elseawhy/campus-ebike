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
    int attempts = 0;

    while (attempts < 3) {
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

            if (result && !result.empty()) {
                if (!result[0]["DeletionDate"].is_null()) {
                    string reason = result[0]["DeletionReason"].is_null()
                        ? "No reason provided"
                        : string(result[0]["DeletionReason"]);
                    Util::clearScreen();
                    Util::printHeader("Account Deactivated", 55, '=');
                    cout << "[ERROR] This account has been deactivated.\n";
                    cout << "Reason : " << reason << "\n";
                    cout << "Date   : " << result[0]["DeletionDate"] << "\n\n";
                    Util::printDivider(55, '=');
                    Util::pause();
                    return;
                }

                currentUserID   = result[0]["UserID"];
                currentUserName = string(result[0]["Name"]);
                currentRole     = result[0]["Role"].at(0); // 'S', 'N', 'E', or 'A'
                loggedIn        = true;

                Util::clearScreen();
                return;
            } else {
                attempts++;
                Util::clearScreen();
                if (attempts < 3) {
                    cout << "[ERROR] Invalid username or password. " << (3 - attempts) << " attempt(s) remaining.\n\n";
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
    if (activeRepair && !activeRepair.empty()) {
        header += " [MY TICKET]    Ongoing Repair: Bike #" + string(activeRepair[0]["BikeID"])
                + " (" + string(activeRepair[0]["ModelName"]) + ")\n";
    } else {
        header += " [MY TICKET]    No active repair ticket assigned\n";
    }
    int operational = bikeStats.availableCount + bikeStats.inUseCount;
    header += " [FLEET STATUS] " + to_string(bikeStats.availableCount) + " / " + to_string(bikeStats.totalBikes)
            + " bikes available (" + to_string((bikeStats.totalBikes > 0) ? (operational * 100 / bikeStats.totalBikes) : 0) + "% operational)\n";
    return header;
}

string UI::adminHeader() {
    BikeDashboardStats bikeStats = Query::getBikeDashboardStats(db);
    int attentionNeeded = bikeStats.lowBatteryCount + bikeStats.chargingCount +
                          bikeStats.damagedCount + bikeStats.repairCount;

    return " [ACTIVE RENTALS] " + to_string(bikeStats.inUseCount) + " active rental(s) on campus right now\n"
         + " [FLEET HEALTH]   " + to_string(bikeStats.availableCount) + " Available | "
         + to_string(attentionNeeded) + " Need Attention | " + to_string(bikeStats.totalBikes) + " Total\n"
         + " [USER BASE]      " + to_string(Query::getUserRoleCounts(db).totalUsers) + " registered account(s)\n";
}

void UI::mainMenu() {
    mysqlpp::StoreQueryResult activeRentalResult;
    try {
        activeRentalResult = Query::getActiveRentalForUser(db, currentUserID);
    } catch (const mysqlpp::Exception&) {
        // Fallback silently if query fails
    }
    bool hasActiveRental = !activeRentalResult.empty();

    string info = "Logged in as: " + currentUserName + " (" + getRoleDisplayName() + ")\n"
                + string(60, '-') + "\n";

    string bikeOption = hasActiveRental ? ("Active Rental (Bike #" + string(activeRentalResult[0]["BikeID"]) + ")") : "Rent a Bike";
    int action = 0;
    switch (currentRole) {
        case 'E': {
            info += staffHeader();
            const string options[] = {
                "Manage Profile", bikeOption, "Rental History", "Bike Management", "Logout"
            };
            action = Util::selectMenu("Campus E-Bike Rental System", options, 60, info);
            if (action == 5) action = 9;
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
            action = Util::selectMenu("Campus E-Bike Rental System", options, 60, info);
            if (action == 4) action = 9;
            break;
        }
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
        case 3: {
            RentalManagement rentalManagement(db, currentUserID, currentRole);
            rentalManagement.rentalHistory();
            break;
        }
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
        case 6: {
            RentalManagement rentalManagement(db, currentUserID, currentRole);
            rentalManagement.menu();
            break;
        }
        case 7:
            Report::viewDashboard(db);
            break;
        case 8:
            Settings::manageSettings();
            break;
        case 9:
            logout();
            return;
    }
}
