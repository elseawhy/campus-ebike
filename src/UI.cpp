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

void UI::run() {
    int currentUserID = -1;
    char currentRole = '\0'; // 'S', 'N', 'E', 'A'
    string currentUserName;
    const string authOptions[] = { "Login", "Register", "Exit" };

    while (true) {
        if (currentUserID <= 0) {
            string welcomeBanner =
                R"(   ______                                ______   ____  _ __)" "\n"
                R"(  / ____/___ _____ ___  ____  __  ______/ ____/  / __ )(_) /_____)" "\n"
                R"( / /   / __ `/ __ `__ \/ __ \/ / / / ___/ __/___/ __  / / //_/ _ \)" "\n"
                R"(/ /___/ /_/ / / / / / / /_/ / /_/ (__  ) /__/___/ /_/ / / ,< /  __/)" "\n"
                R"(\____/\__,_/_/ /_/ /_/ .___/\__,_/____/_____/  /_____/_/_/|_|\___/)" "\n"
                R"(                    /_/            __o   Campus E-Bike Rental System)" "\n"
                R"(                                 _ \<,_)" "\n"
                R"(                                (_)/ (_))" "\n"
                "  Connected: " + Settings::dbName + " (" + Settings::dbHost + ":" + to_string(Settings::dbPort) + ")\n";
            switch (Util::selectMenu("", authOptions, 68, welcomeBanner, true)) {
                case 1:
                    for (int attempts = 0; attempts < 3; ++attempts) {
                        Util::printHeader("User Login", 50, '-');
                        cout << "Demo Accounts (Username / Password):\n"
                             << "  Admin       : admin   / admin123\n"
                             << "  Staff       : staff   / staff123\n"
                             << "  Student     : nurul11 / student123\n"
                             << "  Non-Student : john    / user123\n";
                        Util::printDivider(50, '-');
                        if (attempts > 0) {
                            cout << "Notice: " << (3 - attempts) << " login attempt(s) remaining.\n";
                            Util::printDivider(50, '-');
                        }

                        string username = Util::readLine("Enter Username (or 0 to cancel): ");
                        if (username.empty() || username == "0") break;

                        string password = Util::readPassword("Enter Password (or 0 to cancel): ");
                        if (password == "0") break;
                        Util::printDivider(50, '-');

                        mysqlpp::StoreQueryResult result;
                        if (!Util::runQuery(result, "Database query error", Query::authenticate, db, username, password)) break;

                        if (!result.empty()) {
                            const mysqlpp::Row& row = result[0];
                            if (!row["DeletionDate"].is_null()) {
                                Util::showCard("Account Deactivated",
                                    "[ERROR] This account has been deactivated.\n"
                                    "Reason : " + (row["DeletionReason"].is_null() ? "No reason provided" : string(row["DeletionReason"])) + "\n"
                                    "Date   : " + string(row["DeletionDate"]) + "\n\n",
                                    55);
                                break;
                            }

                            currentUserID   = row["UserID"];
                            currentUserName = string(row["Name"]);
                            currentRole     = row["Role"].at(0);
                            break;
                        }

                        Util::showMessage(attempts + 1 < 3
                            ? "[ERROR] Invalid username or password. " + to_string(2 - attempts) + " attempt(s) remaining."
                            : "[ERROR] Maximum login attempts reached. Returning to main menu.");
                    }
                    break;
                case 2: UserManagement::addUser(db); break;
                case 3:
                    cout << "Exiting the program. Goodbye!\n";
                    return;
            }
            continue;
        }

        mysqlpp::StoreQueryResult activeRentalResult;
        Util::runQuery(activeRentalResult, "", Query::getActiveRentalForUser, db, currentUserID);
        bool hasActiveRental = !activeRentalResult.empty();
        bool isAdmin = (currentRole == 'A');
        bool isStaffOrAdmin = (currentRole == 'E' || isAdmin);

        string roleDisplay = UserManagement::getRoleDisplayName(currentRole);
        string greetingLine = "  Logged in as: " + currentUserName;
        if (greetingLine.length() > 51) greetingLine = greetingLine.substr(0, 48) + "...";
        string info = Util::padRight(greetingLine, 53) + "   __o\n"
                    + Util::padRight("  Role:         " + roleDisplay, 53) + " _ \\<,_\n"
                    + string(52, '-') + " (_)/ (_) --\n";
        if (isAdmin) {
            BikeDashboardStats bikeStats = Query::getBikeDashboardStats(db, true);
            info += " [ACTIVE RENTALS] " + to_string(bikeStats.inUseCount) + " active rental(s) on campus right now\n"
                  + " [FLEET HEALTH]   " + to_string(bikeStats.availableCount) + " Available | "
                  + to_string(bikeStats.lowBatteryCount + bikeStats.chargingCount + bikeStats.damagedCount + bikeStats.repairCount)
                  + " Need Attention | " + to_string(bikeStats.totalBikes) + " Total\n"
                  + " [USER BASE]      " + to_string(bikeStats.activeUsers) + " registered account(s)\n";
        } else if (currentRole == 'E') {
            BikeDashboardStats bikeStats = Query::getBikeDashboardStats(db, false, currentUserID);
            int operationalPercent = (bikeStats.totalBikes > 0) ? ((bikeStats.availableCount + bikeStats.inUseCount) * 100 / bikeStats.totalBikes) : 0;
            info += " [WORK QUEUE]   " + to_string(bikeStats.lowBatteryCount) + " bike(s) need charging | "
                  + to_string(bikeStats.damagedCount) + " damaged bike(s)\n"
                  + (bikeStats.activeRepairBikeID > 0
                      ? (" [MY TICKET]    Ongoing Repair: Bike #" + to_string(bikeStats.activeRepairBikeID)
                         + " (" + bikeStats.activeRepairModel + ")\n")
                      : " [MY TICKET]    No active repair ticket assigned\n")
                  + " [FLEET STATUS] " + to_string(bikeStats.availableCount) + " / " + to_string(bikeStats.totalBikes)
                  + " bikes available (" + to_string(operationalPercent) + "% operational)\n";
        } else if (hasActiveRental) {
            const mysqlpp::Row& rental = activeRentalResult[0];
            long long elapsedSeconds = static_cast<long long>(rental["ElapsedSeconds"]);
            info += " [ACTIVE TRIP]  Bike #" + string(rental["BikeID"]) + " (" + string(rental["ModelName"]) + ")\n"
                  + " [PICK-UP]      " + string(rental["LocationName"]) + "\n"
                  + " [ELAPSED]      " + to_string(elapsedSeconds / 60) + " min(s) elapsed | Current Est: RM "
                  + Util::formatNumber(RentalManagement::calculateCost(
                        elapsedSeconds, static_cast<double>(rental["HourlyRate"]), currentRole).totalPayable) + "\n";
        } else {
            UserRentalSummary userStats = Query::getUserRentalSummary(db, currentUserID);
            string lastRideLine = " [LAST RIDE]  No past trips yet. Ready for your first ride!\n";
            if (userStats.hasLastRide) {
                RentalManagement::RentalCost lastCost = RentalManagement::calculateCost(
                    userStats.lastElapsedSeconds, userStats.lastHourlyRate, currentRole);
                lastRideLine = " [LAST RIDE]  Bike #" + to_string(userStats.lastBikeID) + " (" + userStats.lastModelName
                             + ") | " + to_string(lastCost.billableMinutes) + " mins | RM "
                             + Util::formatNumber(lastCost.totalPayable) + "\n";
            }
            info += " [MY STATS]   Total Rides : " + to_string(userStats.totalCompletedRides) + " trip(s) completed\n"
                  + lastRideLine
                  + " [CAMPUS]     " + to_string(userStats.availableBikes) + " bike(s) available across "
                  + to_string(userStats.totalLocations) + " location(s)\n";
        }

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

        switch (Util::selectMenu("Campus E-Bike Rental System", items, 64, info)) {
            case 1: UserManagement::manageProfile(db, currentUserID, currentUserName); break;
            case 2: RentalManagement(db, currentUserID, currentRole).handleRental(activeRentalResult); break;
            case 3: RentalManagement(db, currentUserID, currentRole).rentalHistory(); break;
            case 4: BikeManagement(db, currentUserID, currentRole).menu(); break;
            case 5: UserManagement::menu(db, currentUserID); break;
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
}
