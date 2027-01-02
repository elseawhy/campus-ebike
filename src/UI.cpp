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
    Util::showCard("Account Deactivated", Util::colorText(Util::COLOR_RED, "[ERROR] This account has been deactivated.") + "\nReason : " + string(row["DeletionReason"]) + "\nDate   : " + string(row["DeletionDate"]) + "\n\n", 55);
}

template <typename ValueType>
static bool persistSetting(const char* label, ValueType& field, ValueType value, bool adminOnly = true) {
    if (!verifySession(adminOnly ? 'A' : '\0')) return false;
    swap(field, value);
    bool requiresRestart = (label[0] == 'D'), saved = Settings::save();
    if (!saved && requiresRestart) field = value;
    Util::showMessage(saved ? (string("[SUCCESS] ") + label + (field == ValueType{} ? " cleared" : " updated") + (requiresRestart ? "! (Restart required to apply)" : " successfully!"))
                            : (requiresRestart ? (string("[ERROR] Failed to save settings.ini to disk. ") + label + " was not changed.") : "[ERROR] Updated for this session, but failed to save settings.ini to disk."), !saved);
    return true;
}

int UI::run() {
    try {
    if (!Database::init()) {
        cerr << "Failed to initialize database. Exiting.\n";
        return 1;
    }

    mysqlpp::StoreQueryResult queryResult;
    while (true) {
        const char* accent = Util::accentColor();
        if (Database::currentUserID <= 0) {
            int authChoice = Util::selectMenu("", { { 1, "Login" }, { 2, "Register" } }, -76,
                Util::colorText(Util::COLOR_BOLD, R"art(     ______                                )art") + Util::colorText(accent, R"art(    ______     ____  _ __)art") + "\n"
                + Util::colorText(Util::COLOR_BOLD, R"art(    / ____/___ _____ ___  ____  __  _______)art") + Util::colorText(accent, R"art(   / ____/    / __ )(_) /_____)art") + "\n"
                + Util::colorText(Util::COLOR_BOLD, R"art(   / /   / __ `/ __ `__ \/ __ \/ / / / ___/)art") + Util::colorText(accent, R"art(  / __/ ___  / __  / / //_/ _ \)art") + "\n"
                + Util::colorText(Util::COLOR_BOLD, R"art(  / /___/ /_/ / / / / / / /_/ / /_/ (__  ) )art") + Util::colorText(accent, R"art( / /___/__/ / /_/ / / ,< /  __/)art") + "\n"
                + Util::colorText(Util::COLOR_BOLD, R"art(  \____/\__,_/_/ /_/ /_/ .___/\__,_/____/  )art") + Util::colorText(accent, R"art(/_____/    /_____/_/_/|_|\___/)art") + "\n"
                + Util::colorText(Util::COLOR_BOLD, "                      /_/") + "          " + Util::colorText(accent, "__o") + "   " + Util::colorText(Util::COLOR_BOLD, "Campus E-Bike Rental System") + "\n"
                + "                                 " + Util::colorText(accent, R"art(_ \<,_)art") + "\n"
                + "                                " + Util::colorText(accent, R"art((_)/ (_))art") + "\n"
                + "  " + Util::colorText(Util::COLOR_GREEN, "●") + " Connected: " + Settings::dbName + " (" + Settings::dbHost + ":" + to_string(Settings::dbPort) + ")\n", "Exit");
            if (authChoice == 2) UserManagement::addUser();
            else if (authChoice == 0) {
                cout << "Exiting the program. Goodbye!\n";
                return 0;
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

        bool sessionLoaded = runQuery(queryResult, "Failed to verify session", Query::getUserAuth, Database::currentUserID, string());
        if (!sessionLoaded || queryResult.empty() || !queryResult[0]["DeletionDate"].is_null()) {
            if (sessionLoaded && !queryResult.empty()) showDeactivatedCard(queryResult[0]);
            else if (sessionLoaded) Util::showMessage("[ERROR] Your account no longer exists. Logging out.");
            Util::clearPageState();
            Database::currentUserID = -1;
            continue;
        }

        char updatedRole = queryResult[0]["Role"].at(0);
        if (updatedRole != Database::currentRole)
            Util::showMessage("[NOTICE] Your account role was updated to " + UserManagement::getRoleDisplayName(Database::currentRole = updatedRole) + ".");

        bool isAdmin = (Database::currentRole == 'A'), isStaffOrAdmin = (Database::currentRole == 'E' || isAdmin);
        int activeBikeID = 0;

        string currentUserName = string(queryResult[0]["Name"]);
        string info = Util::pad("  Logged in as: " + Util::truncateUtf8(currentUserName, 35), 53) + Util::colorText(accent, "   __o") + "\n"
                    + Util::pad("  Role:         " + UserManagement::getRoleDisplayName(Database::currentRole), 53) + Util::colorText(accent, " _ \\<,_") + "\n"
                    + string(52, '-') + " " + Util::colorText(accent, "(_)/ (_)") + " --\n";

        if (isStaffOrAdmin) {
            if (!runQuery(queryResult, "Failed to load dashboard stats", Query::getBikeDashboardStats))
                info += " " + Util::colorText(Util::COLOR_YELLOW, "[DASHBOARD]") + "    Unable to load fleet stats right now.\n";
            else {
                const mysqlpp::Row& stats = queryResult[0];
                int totalBikes = stats["TotalBikes"], availableCount = stats["AvailableCount"], inUseCount = stats["InUseCount"];
                activeBikeID = stats["ActiveRentalBikeID"];
                info += isAdmin
                    ? (" " + Util::colorText(Util::COLOR_BOLD, "[ACTIVE RENTALS]") + " " + to_string(inUseCount) + " active rental(s) on campus right now\n"
                       + " " + Util::colorText(Util::COLOR_BOLD, "[FLEET HEALTH]") + "   " + to_string(availableCount) + " Available | " + to_string(totalBikes - availableCount - inUseCount)
                       + " Need Attention | " + to_string(totalBikes) + " Total\n " + Util::colorText(Util::COLOR_BOLD, "[USER BASE]") + "      " + string(stats["ActiveUsers"]) + " registered account(s)\n")
                    : (" " + Util::colorText(Util::COLOR_BOLD, "[WORK QUEUE]") + "   " + string(stats["LowBatteryCount"]) + " bike(s) need charging | " + string(stats["DamagedCount"]) + " damaged bike(s)\n"
                       + (static_cast<int>(stats["ActiveRepairBikeID"]) > 0 ? (" " + Util::colorText(Util::COLOR_BOLD, "[MY TICKET]") + "    Ongoing Repair: Bike #" + string(stats["ActiveRepairBikeID"]) + " (" + string(stats["ActiveRepairModel"]) + ")\n")
                                                                            : (" " + Util::colorText(Util::COLOR_BOLD, "[MY TICKET]") + "    No active repair ticket assigned\n"))
                       + " " + Util::colorText(Util::COLOR_BOLD, "[FLEET STATUS]") + " " + to_string(availableCount) + " / " + to_string(totalBikes)
                       + " bikes available (" + to_string(Util::percentOf(availableCount + inUseCount, totalBikes)) + "% operational)\n");
            }
        } else if (!runQuery(queryResult, "Failed to load active rental", Query::getRentalDetails, 0))
            info += " " + Util::colorText(Util::COLOR_YELLOW, "[ACTIVE TRIP]") + "  Unable to load rental details right now.\n";
        else if (!queryResult.empty()) {
            const mysqlpp::Row& rental = queryResult[0];
            activeBikeID = static_cast<int>(rental["RawBikeID"]);
            info += " " + Util::colorText(Util::COLOR_BOLD, "[ACTIVE TRIP]") + "  Bike #" + to_string(activeBikeID) + " (" + string(rental["RawModelName"]) + ")\n " + Util::colorText(Util::COLOR_BOLD, "[PICK-UP]") + "      " + string(rental["CurrentLocation"])
                  + "\n " + Util::colorText(Util::COLOR_BOLD, "[ELAPSED]") + "      " + to_string(static_cast<long long>(rental["ElapsedSeconds"]) / 60) + " min(s) elapsed | Current Est: RM "
                  + Util::formatNumber(RentalManagement::calculateCost(rental).totalPayable) + "\n";
        } else if (!runQuery(queryResult, "Failed to load rental summary",
                R"(SELECT (SELECT COUNT(*) FROM RENTAL WHERE UserID = %0 AND EndTime IS NOT NULL AND IsStolen = 0) AS TotalTrips,
                (SELECT COUNT(*) FROM BIKE WHERE State = 'A') AS AvailableBikes, (SELECT COUNT(*) FROM LOCATION) AS TotalLocations,
                lastRide.BikeID, lastRide.ModelName, lastRide.ElapsedSeconds, lastRide.HourlyRate, lastRide.DiscountPercent
                FROM (SELECT 1 AS id) anchor LEFT JOIN (SELECT r.BikeID, m.ModelName, TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime) AS ElapsedSeconds, )"
                + string(Query::effectiveRateSql) + " AS HourlyRate, COALESCE(dh.DiscountPercent, 0.00) AS DiscountPercent " + Query::rentalPricingJoinSql
                + "WHERE r.UserID = %0 AND r.EndTime IS NOT NULL AND r.IsStolen = 0 ORDER BY r.EndTime DESC, r.RentalID DESC LIMIT 1) lastRide ON 1 = 1;", Database::currentUserID) || queryResult.empty())
            info += " " + Util::colorText(Util::COLOR_YELLOW, "[MY STATS]") + "   Unable to load rental summary right now.\n";
        else {
            const mysqlpp::Row& statsRow = queryResult[0];
            RentalManagement::RentalCost lastCost = statsRow["BikeID"].is_null() ? RentalManagement::RentalCost{} : RentalManagement::calculateCost(statsRow);
            info += " " + Util::colorText(Util::COLOR_BOLD, "[MY STATS]") + "   Total Rides : " + string(statsRow["TotalTrips"]) + " trip(s) completed\n " + Util::colorText(Util::COLOR_BOLD, "[LAST RIDE]") + "  "
                  + (statsRow["BikeID"].is_null() ? "No past trips yet. Ready for your first ride!\n"
                      : ("Bike #" + string(statsRow["BikeID"]) + " (" + string(statsRow["ModelName"]) + ") | " + to_string(lastCost.billableMinutes) + " mins | RM " + Util::formatNumber(lastCost.totalPayable) + "\n"))
                  + " " + Util::colorText(Util::COLOR_BOLD, "[CAMPUS]") + "     " + string(statsRow["AvailableBikes"]) + " bike(s) available across " + string(statsRow["TotalLocations"]) + " location(s)\n";
        }

        int menuChoice = Util::selectMenu("Campus E-Bike Rental System", {
            { 1, "Manage Profile" }, { 2, activeBikeID > 0 ? ("Active Rental (Bike #" + to_string(activeBikeID) + ")") : "Rent a Bike" },
            { 3, "Rental History" }, { 4, isStaffOrAdmin ? "Bike Management" : "" }, { 5, isAdmin ? "User Management" : "" },
            { 6, isStaffOrAdmin ? "Rental Management" : "" }, { 7, isAdmin ? "Analytics & Reports" : "" }, { 8, isAdmin ? "System Settings" : "Settings" }
        }, 64, info, "Logout");
        if (menuChoice == 1) UserManagement::editUser();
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
        } else if (menuChoice == 8) while (verifySession(isAdmin ? 'A' : '\0')) {
            double activeDiscount = 0.0;
            if (isAdmin) runQuery(activeDiscount, "Failed to load student discount", Query::getActiveDiscount, 0.0);
            string passwordDisplay = Settings::dbPass.empty() ? "(not set)" : "********";
            int settingsChoice = Util::selectMenu(isAdmin ? "System Settings" : "Settings", {
                { 1,  isAdmin ? ("Database Host:        " + Settings::dbHost) : "" },
                { 4,  isAdmin ? ("Database Port:        " + to_string(Settings::dbPort)) : "" },
                { 2,  isAdmin ? ("Database Name:        " + Settings::dbName) : "" },
                { 3,  isAdmin ? ("Database Username:    " + Settings::dbUser) : "" },
                { 7,  isAdmin ? ("Database Password:    " + passwordDisplay) : "" },
                { 5,  "Page Size:            " + to_string(Settings::pageSize) },
                { 8,  "Highlight Color:      " + string(Util::accentColor(true)) },
                { 9,  isAdmin ? ("Student Discount (%): " + Util::formatNumber(activeDiscount, -1) + "%") : "" },
                { 10, isAdmin ? "View Discount History" : "" },
                { 6,  isAdmin ? ("Stolen Threshold (h): " + to_string(Settings::stolenHours) + " hr(s)") : "" }
            }, 72);
            if (settingsChoice == 0 || !verifySession(isAdmin ? 'A' : '\0')) break;

            if (settingsChoice <= 3) {
                static const char *textLabels[] = { "Database Host", "Database Name", "Database Username" };
                static string* const textFields[] = { &Settings::dbHost, &Settings::dbName, &Settings::dbUser };
                static const int textMaxLengths[] = { 255, 64, 32 };
                int index = settingsChoice - 1;
                string newValue = Util::promptTextUpdate(string("Change ") + textLabels[index], textLabels[index], *textFields[index],
                    string("Enter new ") + textLabels[index] + " (or press Enter to cancel): ", textMaxLengths[index]);
                if (newValue.empty()) continue;
                else if (!Settings::isValidDbText(newValue, static_cast<size_t>(textMaxLengths[index])))
                    Util::showMessage(string("[ERROR] ") + textLabels[index] + " must use printable ASCII characters without spaces.");
                else if (!persistSetting(textLabels[index], *textFields[index], newValue)) break;
            } else if (settingsChoice <= 6) {
                static const char *intLabels[] = { "Database Port", "Page Size", "Stolen Threshold" }, *intUnits[] = { "", "", " hr(s)" };
                static int* const intFields[] = { &Settings::dbPort, &Settings::pageSize, &Settings::stolenHours };
                static const int intMaxValues[] = { 65535, 100, 168 };
                int index = settingsChoice - 4, newValue = 0;
                string maxText = to_string(intMaxValues[index]);
                Util::printHeader(string("Change ") + intLabels[index], -55, string("Current ") + intLabels[index] + ": " + to_string(*intFields[index]) + intUnits[index] + "\n\n");
                if (Util::promptNumber(string("Enter new ") + intLabels[index] + " (1-" + maxText + ", or 0 to cancel): ", newValue, 1, intMaxValues[index],
                        string(intLabels[index]) + " must be between 1" + intUnits[index] + " and " + maxText + intUnits[index] + ".") &&
                    newValue != *intFields[index] && !persistSetting(intLabels[index], *intFields[index], newValue, settingsChoice != 5)) break;
            } else if (settingsChoice == 7) {
                Util::printHeader("Change Database Password", -55, "Current Database Password: " + passwordDisplay + "\n\n(Enter new password, type 'CLEAR' to unset, or 0 to cancel)\n");
                string newPassword = Util::readPassword("Enter new password: ");
                if (!newPassword.empty() && newPassword != "0" &&
                    !persistSetting("Database Password", Settings::dbPass, newPassword == "CLEAR" ? string() : newPassword)) break;
            } else if (settingsChoice == 8) {
                string newColor = Util::selectHighlightColor();
                if (!newColor.empty() && !persistSetting("Highlight Color", Settings::highlightColor, newColor, false)) break;
            } else if (settingsChoice == 9) {
                Util::printHeader("Change Student Discount", -55, "Current Student Discount: " + Util::formatNumber(activeDiscount, -1) + "%\n\n");
                double newDiscount = 0.0;
                bool updated = false;
                if (!Util::promptNumber("Enter new Student Discount (0-100, or negative to cancel): ", newDiscount, 0.0, 100.0,
                        "Student Discount must be between 0% and 100%.") || newDiscount == activeDiscount) continue;
                else if (!verifySession('A')) break;
                else if (runQuery<true>(updated, "Failed to update student discount", Query::updatePricingHistory, 0, newDiscount) && updated)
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
        return 0;
    }
}
