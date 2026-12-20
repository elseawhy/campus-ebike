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

static void showDeactivatedCard(const mysqlpp::Row& row) {
    Util::showCard("Account Deactivated",
        "[ERROR] This account has been deactivated.\n"
        "Reason : " + string(row["DeletionReason"]) + "\n"
        "Date   : " + string(row["DeletionDate"]) + "\n\n",
        55);
}

static void resetSession(int& currentUserID, char& currentRole) { Util::clearPageState(); currentUserID = -1; currentRole = '\0'; }

template <typename ValueType>
static void persistSetting(const string& label, ValueType& field, const ValueType& newValue,
                           bool requiresRestart, const string& successMessage) {
    ValueType previousValue = field;
    field = newValue;
    if (Settings::save()) { Util::showMessage(successMessage); return; }
    if (requiresRestart) field = previousValue;
    Util::showMessage(requiresRestart
        ? ("[ERROR] Failed to save settings.ini to disk. " + label + " was not changed.")
        : "[ERROR] Updated for this session, but failed to save settings.ini to disk.", true);
}

void UI::run(Database& db) {
    try {
    int currentUserID = -1;
    char currentRole = '\0'; // 'S', 'N', 'E', 'A'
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

    mysqlpp::StoreQueryResult queryResult;
    while (true) {
        if (currentUserID <= 0) {
            switch (Util::selectMenu("", authOptions, 68, welcomeBanner, true)) {
                case 1:
                    for (int attempts = 0; attempts < 3; ++attempts) {
                        Util::printHeader("User Login", 50, '-',
                            "Default Admin (Fresh DB): admin / admin123\n"
                            "Demo Accounts (if seeded):\n"
                            "  Staff       : staff   / staff123\n"
                            "  Student     : nurul11 / student123\n"
                            "  Non-Student : john    / user123\n"
                            + (attempts > 0 ? (string(50, '-') + "\nNotice: " + to_string(3 - attempts) + " login attempt(s) remaining.\n") : ""),
                            true);

                        string username = Util::readLine("Enter Username (or 0 to cancel): ");
                        if (username.empty() || username == "0") break;

                        string password = Util::readPassword("Enter Password (or 0 to cancel): ");
                        if (password.empty() || password == "0") break;
                        cout << string(50, '-') << "\n";

                        if (!Util::runQuery(queryResult, "Database query error", Query::getUserAuth, db, 0, username, password)) break;

                        if (!queryResult.empty()) {
                            if (!queryResult[0]["DeletionDate"].is_null()) showDeactivatedCard(queryResult[0]);
                            else {
                                currentUserID = queryResult[0]["UserID"];
                                currentRole   = queryResult[0]["Role"].at(0);
                            }
                            break;
                        }

                        Util::showMessage(attempts + 1 < 3
                            ? "[ERROR] Invalid username or password. " + to_string(2 - attempts) + " attempt(s) remaining."
                            : "[ERROR] Maximum login attempts reached. Returning to main menu.");
                    }
                    break;
                case 2: UserManagement::addUser(db); break;
                case 3: cout << "Exiting the program. Goodbye!\n"; return;
            }
            continue;
        }

        if (!Util::runQuery(queryResult, "Failed to verify session", Query::getUserAuth, db, currentUserID, string(), string())) {
            resetSession(currentUserID, currentRole);
            continue;
        }
        if (queryResult.empty() || !queryResult[0]["DeletionDate"].is_null()) {
            if (!queryResult.empty()) showDeactivatedCard(queryResult[0]);
            else Util::showMessage("[ERROR] Your account no longer exists. Logging out.");
            resetSession(currentUserID, currentRole);
            continue;
        }
        char updatedRole = queryResult[0]["Role"].at(0);
        if (updatedRole != currentRole) {
            Util::showMessage("[NOTICE] Your account role was updated to "
                + UserManagement::getRoleDisplayName(updatedRole) + ".");
            currentRole = updatedRole;
        }

        bool isAdmin = (currentRole == 'A'), isStaffOrAdmin = (currentRole == 'E' || isAdmin);
        int activeBikeID = 0;

        string info = Util::pad("  Logged in as: " + Util::truncateUtf8(string(queryResult[0]["Name"]), 35), 53) + "   __o\n"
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
                          + to_string(bikeStats.totalBikes - bikeStats.availableCount - bikeStats.inUseCount)
                          + " Need Attention | " + to_string(bikeStats.totalBikes) + " Total\n"
                          + " [USER BASE]      " + to_string(bikeStats.activeUsers) + " registered account(s)\n";
                } else {
                    info += " [WORK QUEUE]   " + to_string(bikeStats.lowBatteryCount) + " bike(s) need charging | "
                          + to_string(bikeStats.damagedCount) + " damaged bike(s)\n"
                          + (bikeStats.activeRepairBikeID > 0
                              ? (" [MY TICKET]    Ongoing Repair: Bike #" + to_string(bikeStats.activeRepairBikeID)
                                 + " (" + bikeStats.activeRepairModel + ")\n")
                              : " [MY TICKET]    No active repair ticket assigned\n")
                          + " [FLEET STATUS] " + to_string(bikeStats.availableCount) + " / " + to_string(bikeStats.totalBikes)
                          + " bikes available (" + to_string(Util::percentOf(bikeStats.availableCount + bikeStats.inUseCount, bikeStats.totalBikes)) + "% operational)\n";
                }
            }
        } else if (!Util::runQuery(queryResult, "Failed to load active rental", Query::getRentalDetails, db, currentUserID, true)) {
            info += " [ACTIVE TRIP]  Unable to load rental details right now.\n";
        } else if (!queryResult.empty()) {
            const mysqlpp::Row& rental = queryResult[0];
            activeBikeID = static_cast<int>(rental["RawBikeID"]);
            long long elapsedSeconds = static_cast<long long>(rental["ElapsedSeconds"]);
            info += " [ACTIVE TRIP]  Bike #" + to_string(activeBikeID) + " (" + string(rental["RawModelName"]) + ")\n"
                  + " [PICK-UP]      " + string(rental["CurrentLocation"]) + "\n"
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

        switch (int menuChoice = Util::selectMenu("Campus E-Bike Rental System", items, 64, info)) {
            case 1: UserManagement::editUser(db, currentUserID); break;
            case 2: RentalManagement(db, currentUserID, currentRole).handleRental(); break;
            case 3: case 6: RentalManagement(db, currentUserID, currentRole).viewRentals(menuChoice == 6); break;
            case 4: BikeManagement(db, currentUserID, currentRole).menu(); break;
            case 5: UserManagement::menu(db, currentUserID); break;
            case 7: Report::viewDashboard(db, currentUserID); break;
            case 8:
                while (true) {
                    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) break;
                    Util::runQuery(Settings::discount, "Failed to load student discount", Query::getActiveDiscount, db);
                    string passwordDisplay = Settings::dbPass.empty() ? "(not set)" : "********";
                    const string options[] = {
                        "Database Host:        " + Settings::dbHost,
                        "Database Port:        " + to_string(Settings::dbPort),
                        "Database Name:        " + Settings::dbName,
                        "Database Username:    " + Settings::dbUser,
                        "Database Password:    " + passwordDisplay,
                        "Page Size:            " + to_string(Settings::pageSize),
                        "Student Discount (%): " + Util::formatNumber(Settings::discount, -1) + "%",
                        "View Discount History",
                        "Stolen Threshold (h): " + to_string(Settings::stolenHours) + " hr(s)",
                        "Return to Main Menu"
                    };

                    int choice = Util::selectMenu("System Settings", options, 72);
                    if (choice == 10 || !Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) break;

                    if (choice == 1 || choice == 3 || choice == 4) {
                        struct TextSetting { const char* label; string& field; int maxLength; };
                        TextSetting settings[] = { { "Database Host", Settings::dbHost, 255 }, { "Database Name", Settings::dbName, 64 }, { "Database Username", Settings::dbUser, 32 } };
                        const TextSetting& setting = settings[choice == 1 ? 0 : choice - 2];
                        string newValue = Util::promptTextUpdate(
                            string("Change ") + setting.label, setting.label, setting.field,
                            string("Enter new ") + setting.label + " (or press Enter to cancel): ",
                            false, setting.maxLength);
                        if (newValue.empty()) continue;
                        if (!Settings::isValidDbText(newValue, static_cast<size_t>(setting.maxLength))) {
                            Util::showMessage(string("[ERROR] ") + setting.label + " must use printable ASCII characters without spaces.");
                            continue;
                        }
                        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) break;
                        persistSetting(setting.label, setting.field, newValue, true,
                                       string("[SUCCESS] ") + setting.label + " updated! (Restart required to apply)");
                    } else if (choice == 2 || choice == 6 || choice == 9) {
                        struct IntSetting { const char* label; int& field; int minValue, maxValue; bool requiresRestart; const char* unit; };
                        IntSetting settings[] = { { "Database Port", Settings::dbPort, 1, 65535, true, "" }, { "Page Size", Settings::pageSize, 1, 100, false, "" }, { "Stolen Threshold", Settings::stolenHours, 1, 168, false, " hr(s)" } };
                        const IntSetting& setting = settings[choice == 2 ? 0 : (choice == 6 ? 1 : 2)];
                        string minText = to_string(setting.minValue), maxText = to_string(setting.maxValue);
                        Util::printHeader(string("Change ") + setting.label, 55, '-',
                            string("Current ") + setting.label + ": " + to_string(setting.field) + setting.unit + "\n\n");
                        int newValue = setting.field;
                        if (!Util::promptNumber(
                                string("Enter new ") + setting.label + " (" + minText + "-" + maxText + ", or 0 to cancel): ",
                                newValue, setting.minValue, setting.maxValue,
                                string(setting.label) + " must be between " + minText + setting.unit + " and " + maxText + setting.unit + ".") ||
                            newValue == setting.field) {
                            continue;
                        }
                        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) break;
                        persistSetting(setting.label, setting.field, newValue, setting.requiresRestart,
                                       string("[SUCCESS] ") + setting.label + " updated"
                                       + (setting.requiresRestart ? "! (Restart required to apply)" : " successfully!"));
                    } else if (choice == 5) {
                        Util::printHeader("Change Database Password", 55, '-',
                            "Current Database Password: " + passwordDisplay + "\n\n(Enter new password, type 'CLEAR' to unset, or 0 to cancel)\n");
                        string newPassword = Util::readPassword("Enter new password: ");
                        if (newPassword == "0" || newPassword.empty()) continue;
                        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) break;
                        if (newPassword == "CLEAR") newPassword.clear();
                        persistSetting("Database Password", Settings::dbPass, newPassword, true,
                                       string("[SUCCESS] Database Password ")
                                       + (newPassword.empty() ? "cleared" : "updated") + "! (Restart required to apply)");
                    } else if (choice == 7) {
                        Util::printHeader("Change Student Discount", 55, '-',
                            "Current Student Discount: " + Util::formatNumber(Settings::discount, -1) + "%\n\n");
                        double newDiscount = Settings::discount;
                        if (!Util::promptNumber("Enter new Student Discount (0-100, or negative to cancel): ",
                                                newDiscount, 0.0, 100.0,
                                                "Student Discount must be between 0% and 100%.", true) ||
                            newDiscount == Settings::discount) {
                            continue;
                        }
                        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) break;
                        bool updated = false;
                        if (Util::runQuery(updated, "Failed to update student discount", Query::updatePricingHistory, db, 0, newDiscount) && updated) {
                            Settings::discount = newDiscount;
                            Util::showMessage("[SUCCESS] Student Discount updated successfully!");
                        }
                    } else if (choice == 8) {
                        Util::paginate(queryResult, { "Student Discount History", "", 0, "No discount history found." },
                                       Query::getPricingHistory, db, 0);
                    }
                }
                break;
            case 9: resetSession(currentUserID, currentRole); break;
        }
    }
    } catch (const Util::ExitSignal&) { cout << "\n"; }
}
