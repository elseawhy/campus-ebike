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
    Util::showCard("Account Deactivated", "[ERROR] This account has been deactivated.\nReason : " + string(row["DeletionReason"]) + "\nDate   : " + string(row["DeletionDate"]) + "\n\n", 55);
}

template <typename ValueType>
static bool persistSetting(const char* label, ValueType& field, ValueType value) {
    if (!verifySession('A')) return false;
    swap(field, value);
    bool requiresRestart = (label[0] == 'D'), saved = Settings::save();
    if (!saved && requiresRestart) field = value;
    Util::showMessage(saved ? (string("[SUCCESS] ") + label + (field == ValueType{} ? " cleared" : " updated") + (requiresRestart ? "! (Restart required to apply)" : " successfully!"))
                            : (requiresRestart ? (string("[ERROR] Failed to save settings.ini to disk. ") + label + " was not changed.") : "[ERROR] Updated for this session, but failed to save settings.ini to disk."), !saved);
    return true;
}

void UI::run() {
    try {
    mysqlpp::StoreQueryResult queryResult;
    while (true) {
        if (Database::currentUserID <= 0) {
            if (int authChoice = Util::selectMenu("", { "Login", "Register" }, -68,
                R"(   ______                                ______   ____  _ __)" "\n"
                R"(  / ____/___ _____ ___  ____  __  ______/ ____/  / __ )(_) /_____)" "\n"
                R"( / /   / __ `/ __ `__ \/ __ \/ / / / ___/ __/___/ __  / / //_/ _ \)" "\n"
                R"(/ /___/ /_/ / / / / / / /_/ / /_/ (__  ) /__/___/ /_/ / / ,< /  __/)" "\n"
                R"(\____/\__,_/_/ /_/ /_/ .___/\__,_/____/_____/  /_____/_/_/|_|\___/)" "\n"
                R"(                    /_/            __o   Campus E-Bike Rental System)" "\n"
                R"(                                 _ \<,_)" "\n"
                R"(                                (_)/ (_))" "\n"
                "  Connected: " + Settings::dbName + " (" + Settings::dbHost + ":" + to_string(Settings::dbPort) + ")\n", "Exit"); authChoice == 2) UserManagement::addUser();
            else if (authChoice == 0) {
                cout << "Exiting the program. Goodbye!\n";
                return;
            } else for (int attempts = 0; attempts < 3; ++attempts) {
                Util::printHeader("User Login", -50,
                    attempts > 0 ? ("Notice: " + to_string(3 - attempts) + " login attempt(s) remaining.\n") : "");

                string username = Util::readLine("Enter Username (or 0 to cancel): "), password;
                if (username.empty() || username == "0" || (password = Util::readPassword("Enter Password (or 0 to cancel): ")).empty() || password == "0") break;
                cout << string(50, '-') << "\n";
                if (!runQuery(queryResult, "Database query error", Query::getUserAuth, username, password)) break;
                if (!queryResult.empty()) {
                    if (!queryResult[0]["DeletionDate"].is_null()) showDeactivatedCard(queryResult[0]);
                    else {
                        Database::currentUserID = queryResult[0]["UserID"];
                        Database::currentRole = queryResult[0]["Role"].at(0);
                    }
                    break;
                }
                Util::showMessage(attempts + 1 < 3 ? ("[ERROR] Invalid username or password. " + to_string(2 - attempts) + " attempt(s) remaining.")
                                                   : "[ERROR] Maximum login attempts reached. Returning to main menu.");
            }
            continue;
        }

        if (bool sessionLoaded = runQuery(queryResult, "Failed to verify session", Query::getUserAuth, Database::currentUserID, string()); !sessionLoaded || queryResult.empty() || !queryResult[0]["DeletionDate"].is_null()) {
            if (sessionLoaded && !queryResult.empty()) showDeactivatedCard(queryResult[0]);
            else if (sessionLoaded) Util::showMessage("[ERROR] Your account no longer exists. Logging out.");
            Util::clearPageState();
            Database::currentUserID = -1;
            continue;
        }
        if (char updatedRole = queryResult[0]["Role"].at(0); updatedRole != Database::currentRole)
            Util::showMessage("[NOTICE] Your account role was updated to " + UserManagement::getRoleDisplayName(Database::currentRole = updatedRole) + ".");

        bool isAdmin = (Database::currentRole == 'A'), isStaffOrAdmin = (Database::currentRole == 'E' || isAdmin);
        int activeBikeID = 0;

        string currentUserName = string(queryResult[0]["Name"]);
        string info = Util::pad("  Logged in as: " + Util::truncateUtf8(currentUserName, 35), 53) + "   __o\n"
                    + Util::pad("  Role:         " + UserManagement::getRoleDisplayName(Database::currentRole), 53) + " _ \\<,_\n"
                    + string(52, '-') + " (_)/ (_) --\n";
        if (isStaffOrAdmin) {
            if (!runQuery(queryResult, "Failed to load dashboard stats", Query::getBikeDashboardStats))
                info += " [DASHBOARD]    Unable to load fleet stats right now.\n";
            else {
                const mysqlpp::Row& stats = queryResult[0];
                int totalBikes = stats["TotalBikes"], availableCount = stats["AvailableCount"], inUseCount = stats["InUseCount"];
                activeBikeID = stats["ActiveRentalBikeID"];
                info += isAdmin
                    ? (" [ACTIVE RENTALS] " + to_string(inUseCount) + " active rental(s) on campus right now\n"
                       + " [FLEET HEALTH]   " + to_string(availableCount) + " Available | " + to_string(totalBikes - availableCount - inUseCount)
                       + " Need Attention | " + to_string(totalBikes) + " Total\n [USER BASE]      " + string(stats["ActiveUsers"]) + " registered account(s)\n")
                    : (" [WORK QUEUE]   " + string(stats["LowBatteryCount"]) + " bike(s) need charging | " + string(stats["DamagedCount"]) + " damaged bike(s)\n"
                       + (static_cast<int>(stats["ActiveRepairBikeID"]) > 0 ? (" [MY TICKET]    Ongoing Repair: Bike #" + string(stats["ActiveRepairBikeID"]) + " (" + string(stats["ActiveRepairModel"]) + ")\n")
                                                                            : " [MY TICKET]    No active repair ticket assigned\n")
                       + " [FLEET STATUS] " + to_string(availableCount) + " / " + to_string(totalBikes)
                       + " bikes available (" + to_string(Util::percentOf(availableCount + inUseCount, totalBikes)) + "% operational)\n");
            }
        } else if (!runQuery(queryResult, "Failed to load active rental", Query::getRentalDetails, 0))
            info += " [ACTIVE TRIP]  Unable to load rental details right now.\n";
        else if (!queryResult.empty()) {
            const mysqlpp::Row& rental = queryResult[0];
            activeBikeID = static_cast<int>(rental["RawBikeID"]);
            info += " [ACTIVE TRIP]  Bike #" + to_string(activeBikeID) + " (" + string(rental["RawModelName"]) + ")\n [PICK-UP]      " + string(rental["CurrentLocation"])
                  + "\n [ELAPSED]      " + to_string(static_cast<long long>(rental["ElapsedSeconds"]) / 60) + " min(s) elapsed | Current Est: RM "
                  + Util::formatNumber(RentalManagement::calculateCost(rental).totalPayable) + "\n";
        } else if (!runQuery(queryResult, "Failed to load rental summary",
                R"(SELECT (SELECT COUNT(*) FROM RENTAL WHERE UserID = %0 AND EndTime IS NOT NULL AND IsStolen = 0) AS TotalTrips,
                (SELECT COUNT(*) FROM BIKE WHERE State = 'A') AS AvailableBikes, (SELECT COUNT(*) FROM LOCATION) AS TotalLocations,
                lastRide.BikeID, lastRide.ModelName, lastRide.ElapsedSeconds, lastRide.HourlyRate, lastRide.DiscountPercent
                FROM (SELECT 1 AS id) anchor LEFT JOIN (SELECT r.BikeID, m.ModelName, TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime) AS ElapsedSeconds, )"
                + string(Query::effectiveRateSql) + " AS HourlyRate, COALESCE(dh.DiscountPercent, 0.00) AS DiscountPercent " + Query::rentalPricingJoinSql
                + "WHERE r.UserID = %0 AND r.EndTime IS NOT NULL AND r.IsStolen = 0 ORDER BY r.EndTime DESC, r.RentalID DESC LIMIT 1) lastRide ON 1 = 1;", Database::currentUserID) || queryResult.empty())
            info += " [MY STATS]   Unable to load rental summary right now.\n";
        else {
            const mysqlpp::Row& statsRow = queryResult[0];
            RentalManagement::RentalCost lastCost = statsRow["BikeID"].is_null() ? RentalManagement::RentalCost{} : RentalManagement::calculateCost(statsRow);
            info += " [MY STATS]   Total Rides : " + string(statsRow["TotalTrips"]) + " trip(s) completed\n [LAST RIDE]  "
                  + (statsRow["BikeID"].is_null() ? "No past trips yet. Ready for your first ride!\n"
                      : ("Bike #" + string(statsRow["BikeID"]) + " (" + string(statsRow["ModelName"]) + ") | " + to_string(lastCost.billableMinutes) + " mins | RM " + Util::formatNumber(lastCost.totalPayable) + "\n"))
                  + " [CAMPUS]     " + string(statsRow["AvailableBikes"]) + " bike(s) available across " + string(statsRow["TotalLocations"]) + " location(s)\n";
        }

        if (int menuChoice = Util::selectMenu("Campus E-Bike Rental System", {
            { 1, "Manage Profile" }, { 2, activeBikeID > 0 ? ("Active Rental (Bike #" + to_string(activeBikeID) + ")") : "Rent a Bike" },
            { 3, "Rental History" }, { 4, isStaffOrAdmin ? "Bike Management" : "" }, { 5, isAdmin ? "User Management" : "" },
            { 6, isStaffOrAdmin ? "Rental Management" : "" }, { 7, isAdmin ? "Analytics & Reports" : "" }, { 8, isAdmin ? "System Settings" : "" }
        }, 64, info, "Logout"); menuChoice == 1) UserManagement::editUser();
        else if (menuChoice == 2) RentalManagement::handleRental();
        else if (menuChoice == 3 || menuChoice == 6) RentalManagement::viewRentals(menuChoice == 6);
        else if (menuChoice == 4) BikeManagement::menu();
        else if (menuChoice == 5) UserManagement::menu();
        else if (menuChoice == 7) Report::viewDashboard();
        else if (menuChoice == 0 && Util::confirm("Confirm Logout",
                    "Logged in as: " + currentUserName + " (" + UserManagement::getRoleDisplayName(Database::currentRole) + ")\n",
                    "Are you sure you want to logout? (y/n): ")) {
            Util::clearPageState();
            Database::currentUserID = -1;
        } else if (menuChoice == 8) while (verifySession('A')) {
            runQuery(Settings::discount, "Failed to load student discount", Query::getActiveDiscount, 0.0);
            string passwordDisplay = Settings::dbPass.empty() ? "(not set)" : "********";
            int settingsChoice = Util::selectMenu("System Settings", {
                "Database Host:        " + Settings::dbHost, "Database Port:        " + to_string(Settings::dbPort),
                "Database Name:        " + Settings::dbName, "Database Username:    " + Settings::dbUser,
                "Database Password:    " + passwordDisplay,  "Page Size:            " + to_string(Settings::pageSize),
                "Student Discount (%): " + Util::formatNumber(Settings::discount, -1) + "%", "View Discount History",
                "Stolen Threshold (h): " + to_string(Settings::stolenHours) + " hr(s)"
            }, 72);
            if (settingsChoice == 0 || !verifySession('A')) break;

            if (settingsChoice == 1 || settingsChoice == 3 || settingsChoice == 4) {
                struct TextSetting {
                    const char* label;
                    string* field;
                    int maxLength;
                };
                static const TextSetting textSettings[] = {
                    { "Database Host", &Settings::dbHost, 255 },
                    { "Database Name", &Settings::dbName, 64 },
                    { "Database Username", &Settings::dbUser, 32 }
                };
                const TextSetting& setting = textSettings[(settingsChoice == 1) ? 0 : (settingsChoice - 2)];
                if (string newValue = Util::promptTextUpdate(string("Change ") + setting.label, setting.label, *setting.field,
                        string("Enter new ") + setting.label + " (or press Enter to cancel): ", setting.maxLength); newValue.empty()) continue;
                else if (!Settings::isValidDbText(newValue, static_cast<size_t>(setting.maxLength)))
                    Util::showMessage(string("[ERROR] ") + setting.label + " must use printable ASCII characters without spaces.");
                else if (!persistSetting(setting.label, *setting.field, newValue)) break;
            } else if (settingsChoice == 2 || settingsChoice == 6 || settingsChoice == 9) {
                struct IntSetting {
                    const char* label;
                    int* field;
                    int maxValue;
                    const char* unit;
                };
                static const IntSetting intSettings[] = {
                    { "Database Port", &Settings::dbPort, 65535, "" },
                    { "Page Size", &Settings::pageSize, 100, "" },
                    { "Stolen Threshold", &Settings::stolenHours, 168, " hr(s)" }
                };
                const IntSetting& setting = intSettings[(settingsChoice == 2) ? 0 : ((settingsChoice == 6) ? 1 : 2)];
                string maxText = to_string(setting.maxValue);
                Util::printHeader(string("Change ") + setting.label, -55, string("Current ") + setting.label + ": " + to_string(*setting.field) + setting.unit + "\n\n");
                if (int newValue = 0; Util::promptNumber(string("Enter new ") + setting.label + " (1-" + maxText + ", or 0 to cancel): ", newValue, 1, setting.maxValue,
                        string(setting.label) + " must be between 1" + setting.unit + " and " + maxText + setting.unit + ".") &&
                    newValue != *setting.field && !persistSetting(setting.label, *setting.field, newValue)) break;
            } else if (settingsChoice == 5) {
                Util::printHeader("Change Database Password", -55, "Current Database Password: " + passwordDisplay + "\n\n(Enter new password, type 'CLEAR' to unset, or 0 to cancel)\n");
                if (string newPassword = Util::readPassword("Enter new password: "); !newPassword.empty() && newPassword != "0" &&
                    !persistSetting("Database Password", Settings::dbPass, newPassword == "CLEAR" ? string() : newPassword)) break;
            } else if (settingsChoice == 7) {
                Util::printHeader("Change Student Discount", -55, "Current Student Discount: " + Util::formatNumber(Settings::discount, -1) + "%\n\n");
                if (double newDiscount = 0.0; !Util::promptNumber("Enter new Student Discount (0-100, or negative to cancel): ", newDiscount, 0.0, 100.0,
                        "Student Discount must be between 0% and 100%.") || newDiscount == Settings::discount) continue;
                else if (!verifySession('A')) break;
                else if (bool updated = false; runQuery<true>(updated, "Failed to update student discount", Query::updatePricingHistory, 0, newDiscount) && updated)
                    Util::showMessage("[SUCCESS] Student Discount updated successfully!");
            } else paginate(queryResult, { "Student Discount History", "", 0, "No discount history found." },
                R"(SELECT DiscountID AS 'Discount ID', CONCAT(FORMAT(DiscountPercent, 2), '%') AS 'Discount (%)',
                COALESCE(DATE_FORMAT(StartDate, '%Y-%m-%d %H:%i:%s'), 'N/A') AS 'Start Date',
                COALESCE(DATE_FORMAT(EndDate, '%Y-%m-%d %H:%i:%s'), 'Active Now') AS 'End Date'
                FROM DISCOUNT_HISTORY ORDER BY StartDate DESC, DiscountID DESC;)");
        }
    }
    } catch (const Util::ExitSignal&) {
        cout << "\n";
    }
}
