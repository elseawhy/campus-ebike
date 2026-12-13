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

static void showDeactivatedCard(const string& reason, const string& date) {
    Util::showCard("Account Deactivated",
        "[ERROR] This account has been deactivated.\n"
        "Reason : " + (reason.empty() ? "No reason provided" : reason) + "\n"
        "Date   : " + date + "\n\n",
        55);
}

static void resetSession(int& currentUserID, char& currentRole, string& currentUserName) {
    Util::clearPageState();
    currentUserID = -1;
    currentRole = '\0';
    currentUserName.clear();
}

void UI::run(Database& db) {
    try {
    int currentUserID = -1;
    char currentRole = '\0'; // 'S', 'N', 'E', 'A'
    string currentUserName;
    const string authOptions[] = { "Login", "Register", "Exit" };
    const string welcomeBanner =
        R"(   ______                                ______   ____  _ __)" "\n"
        R"(  / ____/___ _____ ___  ____  __  ______/ ____/  / __ )(_) /_____)" "\n"
        R"( / /   / __ `/ __ `__ \/ __ \/ / / / ___/ __/___/ __  / / //_/ _ \)" "\n"
        R"(/ /___/ /_/ / / / / / / /_/ / /_/ (__  ) /__/___/ /_/ / / ,< /  __/)" "\n"
        R"(\____/\__,_/_/ /_/ /_/ .___/\__,_/____/_____/  /_____/_/_/|_|\___/)" "\n"
        R"(                    /_/            __o   Campus E-Bike Rental System)" "\n"
        R"(                                 _ \<,_)" "\n"
        R"(                                (_)/ (_))" "\n"
        "  Connected: " + Settings::dbName + " (" + Settings::dbHost + ":" + to_string(Settings::dbPort) + ")\n";

    while (true) {
        if (currentUserID <= 0) {
            switch (Util::selectMenu("", authOptions, 68, welcomeBanner, true)) {
                case 1:
                    for (int attempts = 0; attempts < 3; ++attempts) {
                        Util::printHeader("User Login", 50, '-');
                        cout << "Default Admin (Fresh DB): admin / admin123\n"
                             << "Demo Accounts (if seeded):\n"
                             << "  Staff       : staff   / staff123\n"
                             << "  Student     : nurul11 / student123\n"
                             << "  Non-Student : john    / user123\n";
                        Util::printDivider(50);
                        if (attempts > 0) {
                            cout << "Notice: " << (3 - attempts) << " login attempt(s) remaining.\n";
                            Util::printDivider(50);
                        }

                        string username = Util::readLine("Enter Username (or 0 to cancel): ");
                        if (username.empty() || username == "0") break;

                        string password = Util::readPassword("Enter Password (or 0 to cancel): ");
                        if (password.empty() || password == "0") break;
                        Util::printDivider(50);

                        mysqlpp::StoreQueryResult result;
                        if (!Util::runQuery(result, "Database query error", Query::authenticate, db, username, password)) break;

                        if (!result.empty()) {
                            const mysqlpp::Row& row = result[0];
                            if (!row["DeletionDate"].is_null()) {
                                showDeactivatedCard(
                                    row["DeletionReason"].is_null() ? "" : string(row["DeletionReason"]),
                                    string(row["DeletionDate"]));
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

        mysqlpp::StoreQueryResult sessionResult;
        if (!Util::runQuery(sessionResult, "Failed to verify session", Query::getSessionUser, db, currentUserID)) {
            resetSession(currentUserID, currentRole, currentUserName);
            continue;
        }
        if (sessionResult.empty() || !sessionResult[0]["DeletionDate"].is_null()) {
            if (!sessionResult.empty()) {
                showDeactivatedCard(string(sessionResult[0]["DeletionReason"]), string(sessionResult[0]["DeletionDate"]));
            } else {
                Util::showMessage("[ERROR] Your account no longer exists. Logging out.");
            }
            resetSession(currentUserID, currentRole, currentUserName);
            continue;
        }
        char updatedRole = sessionResult[0]["Role"].at(0);
        if (currentRole != '\0' && updatedRole != currentRole) {
            Util::showMessage("[NOTICE] Your account role was updated to "
                + UserManagement::getRoleDisplayName(updatedRole) + ".");
        }
        currentUserName = string(sessionResult[0]["Name"]);
        currentRole = updatedRole;

        bool isAdmin = (currentRole == 'A');
        bool isStaffOrAdmin = (currentRole == 'E' || isAdmin);
        int activeBikeID = 0;

        string info = Util::pad("  Logged in as: " + Util::truncateUtf8(currentUserName, 35), 53) + "   __o\n"
                    + Util::pad("  Role:         " + UserManagement::getRoleDisplayName(currentRole), 53) + " _ \\<,_\n"
                    + string(52, '-') + " (_)/ (_) --\n";
        if (isStaffOrAdmin) {
            BikeDashboardStats bikeStats;
            if (!Util::runQuery(bikeStats, "Failed to load dashboard stats", Query::getBikeDashboardStats, db, isAdmin, currentUserID, !isAdmin, false, true)) {
                info += " [DASHBOARD]    Unable to load fleet stats right now.\n";
            } else {
                activeBikeID = bikeStats.activeRentalBikeID;
                if (isAdmin) {
                    info += " [ACTIVE RENTALS] " + to_string(bikeStats.inUseCount) + " active rental(s) on campus right now\n"
                          + " [FLEET HEALTH]   " + to_string(bikeStats.availableCount) + " Available | "
                          + to_string(bikeStats.lowBatteryCount + bikeStats.chargingCount + bikeStats.damagedCount + bikeStats.repairCount)
                          + " Need Attention | " + to_string(bikeStats.totalBikes) + " Total\n"
                          + " [USER BASE]      " + to_string(bikeStats.activeUsers) + " registered account(s)\n";
                } else {
                    int operationalPercent = bikeStats.totalBikes > 0
                        ? static_cast<int>(((bikeStats.availableCount + bikeStats.inUseCount) * 100.0) / bikeStats.totalBikes + 0.5)
                        : 0;
                    info += " [WORK QUEUE]   " + to_string(bikeStats.lowBatteryCount) + " bike(s) need charging | "
                          + to_string(bikeStats.damagedCount) + " damaged bike(s)\n"
                          + (bikeStats.activeRepairBikeID > 0
                              ? (" [MY TICKET]    Ongoing Repair: Bike #" + to_string(bikeStats.activeRepairBikeID)
                                 + " (" + bikeStats.activeRepairModel + ")\n")
                              : " [MY TICKET]    No active repair ticket assigned\n")
                          + " [FLEET STATUS] " + to_string(bikeStats.availableCount) + " / " + to_string(bikeStats.totalBikes)
                          + " bikes available (" + to_string(operationalPercent) + "% operational)\n";
                }
            }
        } else {
            mysqlpp::StoreQueryResult activeRentalResult;
            if (!Util::runQuery(activeRentalResult, "Failed to load active rental", Query::getActiveRentalForUser, db, currentUserID)) {
                info += " [ACTIVE TRIP]  Unable to load rental details right now.\n";
            } else if (!activeRentalResult.empty()) {
                const mysqlpp::Row& rental = activeRentalResult[0];
                activeBikeID = static_cast<int>(rental["BikeID"]);
                long long elapsedSeconds = static_cast<long long>(rental["ElapsedSeconds"]);
                info += " [ACTIVE TRIP]  Bike #" + to_string(activeBikeID) + " (" + string(rental["ModelName"]) + ")\n"
                      + " [PICK-UP]      " + string(rental["LocationName"]) + "\n"
                      + " [ELAPSED]      " + to_string(elapsedSeconds > 0 ? elapsedSeconds / 60 : 0) + " min(s) elapsed | Current Est: RM "
                      + Util::formatNumber(RentalManagement::calculateCost(
                            elapsedSeconds, static_cast<double>(rental["HourlyRate"]),
                            static_cast<double>(rental["DiscountPercent"])).totalPayable) + "\n";
            } else {
                UserRentalSummary userStats;
                if (!Util::runQuery(userStats, "Failed to load rental summary", Query::getUserRentalSummary, db, currentUserID)) {
                    info += " [MY STATS]   Unable to load rental summary right now.\n";
                } else {
                    info += " [MY STATS]   Total Rides : " + to_string(userStats.totalCompletedRides) + " trip(s) completed\n";
                    if (userStats.hasLastRide) {
                        RentalManagement::RentalCost lastCost = RentalManagement::calculateCost(
                            userStats.lastElapsedSeconds, userStats.lastHourlyRate, userStats.lastDiscountPercent);
                        info += " [LAST RIDE]  Bike #" + to_string(userStats.lastBikeID) + " (" + userStats.lastModelName
                              + ") | " + to_string(lastCost.billableMinutes) + " mins | RM "
                              + Util::formatNumber(lastCost.totalPayable) + "\n";
                    } else {
                        info += " [LAST RIDE]  No past trips yet. Ready for your first ride!\n";
                    }
                    info += " [CAMPUS]     " + to_string(userStats.availableBikes) + " bike(s) available across "
                          + to_string(userStats.totalLocations) + " location(s)\n";
                }
            }
        }

        const Util::MenuItem items[] = {
            { "Manage Profile", 1 },
            { activeBikeID > 0 ? ("Active Rental (Bike #" + to_string(activeBikeID) + ")") : "Rent a Bike", 2 },
            { "Rental History", 3 },
            { isStaffOrAdmin ? "Bike Management" : "", 4 },
            { isAdmin ? "User Management" : "", 5 },
            { isStaffOrAdmin ? "Rental Management" : "", 6 },
            { isAdmin ? "Analytics & Reports" : "", 7 },
            { isAdmin ? "System Settings" : "", 8 },
            { "Logout", 9 }
        };

        switch (Util::selectMenu("Campus E-Bike Rental System", items, 64, info)) {
            case 1: UserManagement::editUser(db, currentUserID); break;
            case 2: RentalManagement(db, currentUserID, currentRole).handleRental(); break;
            case 3: RentalManagement(db, currentUserID, currentRole).viewRentals(); break;
            case 4: BikeManagement(db, currentUserID, currentRole).menu(); break;
            case 5: UserManagement::menu(db, currentUserID); break;
            case 6: RentalManagement(db, currentUserID, currentRole).viewRentals(true); break;
            case 7: Report::viewDashboard(db, currentUserID); break;
            case 8: Settings::manageSettings(db, currentUserID, Query::getActiveDiscount, Query::updateStudentDiscount, Query::getDiscountHistory, Query::isSessionValid); break;
            case 9:
                resetSession(currentUserID, currentRole, currentUserName);
                break;
        }
    }
    } catch (const Util::ExitSignal&) {
        cout << "\n";
        return;
    }
}
