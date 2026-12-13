#include "Settings.h"
#include "Util.h"
#include <fstream>
#include <iostream>

using namespace std;

static constexpr const char* SETTINGS_FILE = "settings.ini";

template <typename ValueType>
static void parseBounded(const string& value, ValueType& target, ValueType minValue, ValueType maxValue) {
    ValueType parsed{};
    if (Util::parseNumber(value, parsed) && parsed >= minValue && parsed <= maxValue) target = parsed;
}

static bool isValidDbText(const string& text, size_t maxLength) {
    if (text.empty() || text.length() > maxLength) return false;
    for (unsigned char character : text) {
        if (character <= 32 || character >= 127) return false;
    }
    return true;
}

bool Settings::load() {
    ifstream file(SETTINGS_FILE);
    if (!file.is_open()) return false;

    string line;
    while (getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        string trimmed = Util::trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' || trimmed[0] == '[') continue;

        size_t equalsIndex = line.find('=');
        if (equalsIndex == string::npos) continue;

        string key = Util::trim(line.substr(0, equalsIndex));
        string rawValue = line.substr(equalsIndex + 1);
        if (!rawValue.empty() && rawValue[0] == ' ') rawValue.erase(0, 1);
        string value = Util::trim(rawValue);

        if (key == "host" && isValidDbText(value, 255)) dbHost = value;
        else if (key == "port")         parseBounded(value, dbPort, 1, 65535);
        else if (key == "database" && isValidDbText(value, 64)) dbName = value;
        else if (key == "username" && isValidDbText(value, 32)) dbUser = value;
        else if (key == "password")     dbPass = rawValue;
        else if (key == "page_size")    parseBounded(value, pageSize, 1, 100);
        else if (key == "discount") {
            parseBounded(value, discount, 0.0, 100.0);
            discount = Util::roundTwoDecimals(discount);
        }
        else if (key == "stolen_hours") parseBounded(value, stolenHours, 1, 168);
    }
    return true;
}

bool Settings::save() {
    ofstream outFile(SETTINGS_FILE);
    if (!outFile.is_open()) return false;

    outFile << "# Campus E-Bike Rental System Settings\n\n"
            << "[database]\n"
            << "host = " << dbHost << "\n"
            << "port = " << dbPort << "\n"
            << "database = " << dbName << "\n"
            << "username = " << dbUser << "\n"
            << "password = " << dbPass << "\n\n"
            << "[application]\n"
            << "# Number of items per page in tabular listings\n"
            << "page_size = " << pageSize << "\n"
            << "# Minimum active rental hours before a bike can be marked stolen (1 to 168)\n"
            << "stolen_hours = " << stolenHours << "\n";
    return static_cast<bool>(outFile.flush());
}

template <typename ValueType>
static void persistSetting(const string& label, ValueType& field, const ValueType& newValue,
                           bool requiresRestart, const string& successMessage) {
    ValueType previousValue = field;
    field = newValue;
    if (Settings::save()) {
        Util::showMessage(successMessage);
        return;
    }
    if (requiresRestart) {
        field = previousValue;
        Util::showMessage(
            string("[ERROR] Failed to save ") + SETTINGS_FILE + " to disk. " + label + " was not changed.", true);
    } else {
        Util::showMessage(
            string("[ERROR] Updated for this session, but failed to save ") + SETTINGS_FILE + " to disk.", true);
    }
}

static bool hasAdminSession(Database& db, int currentUserID, bool (*verifySession)(Database&, int, char)) {
    return verifySession == nullptr || Util::verifySession(verifySession, db, currentUserID, 'A');
}

static bool editDbText(Database& db, int currentUserID, bool (*verifySession)(Database&, int, char),
                       const string& label, string& field, size_t maxLength) {
    string newValue = Util::promptTextUpdate(
        "Change " + label, label, field, "Enter new " + label + " (or press Enter to cancel): ",
        false, maxLength);
    if (newValue.empty()) return true;
    if (!isValidDbText(newValue, maxLength)) {
        Util::showMessage("[ERROR] " + label + " must use printable ASCII characters without spaces.");
        return true;
    }
    if (!hasAdminSession(db, currentUserID, verifySession)) return false;
    persistSetting(label, field, newValue, true,
                   "[SUCCESS] " + label + " updated! (Restart required to apply)");
    return true;
}

static bool editNumericSetting(Database& db, int currentUserID, bool (*verifySession)(Database&, int, char),
                               const string& label, int& field, int minValue,
                               int maxValue, bool requiresRestart, const char* unit = "") {
    string minText = to_string(minValue);
    string maxText = to_string(maxValue);
    Util::printHeader("Change " + label, 55, '-');
    cout << "Current " << label << ": " << field << unit << "\n\n";
    int newValue = field;
    if (!Util::promptNumber(
            "Enter new " + label + " (" + minText + "-" + maxText + ", or 0 to cancel): ",
            newValue, minValue, maxValue,
            label + " must be between " + minText + unit + " and " + maxText + unit + ".")) {
        return true;
    }
    if (newValue == field) return true;
    if (!hasAdminSession(db, currentUserID, verifySession)) return false;
    persistSetting(label, field, newValue, requiresRestart,
                   "[SUCCESS] " + label + " updated"
                   + (requiresRestart ? "! (Restart required to apply)" : " successfully!"));
    return true;
}

void Settings::manageSettings(Database& db,
                              int currentUserID,
                              double (*fetchDiscount)(Database&),
                              void (*saveDiscount)(Database&, double),
                              mysqlpp::StoreQueryResult (*fetchDiscountHistory)(Database&),
                              bool (*verifySession)(Database&, int, char)) {
    while (true) {
        if (!hasAdminSession(db, currentUserID, verifySession)) return;
        double liveDiscount = discount;
        if (Util::runQuery(liveDiscount, "Failed to load student discount", fetchDiscount, db)) {
            discount = liveDiscount;
        }
        string passwordDisplay = dbPass.empty() ? "(not set)" : "********";
        const string options[] = {
            "Database Host:        " + dbHost,
            "Database Port:        " + to_string(dbPort),
            "Database Name:        " + dbName,
            "Database Username:    " + dbUser,
            "Database Password:    " + passwordDisplay,
            "Page Size:            " + to_string(pageSize),
            "Student Discount (%): " + Util::formatNumber(discount, -1) + "%",
            "View Discount History",
            "Stolen Threshold (h): " + to_string(stolenHours) + " hr(s)",
            "Return to Main Menu"
        };

        int choice = Util::selectMenu("System Settings", options, 72);
        if (choice == 10) return;
        if (!hasAdminSession(db, currentUserID, verifySession)) return;

        switch (choice) {
            case 1:
                if (!editDbText(db, currentUserID, verifySession, "Database Host", dbHost, 255)) return;
                break;
            case 2:
                if (!editNumericSetting(db, currentUserID, verifySession, "Database Port", dbPort, 1, 65535, true)) return;
                break;
            case 3:
                if (!editDbText(db, currentUserID, verifySession, "Database Name", dbName, 64)) return;
                break;
            case 4:
                if (!editDbText(db, currentUserID, verifySession, "Database Username", dbUser, 32)) return;
                break;
            case 5: {
                Util::printHeader("Change Database Password", 55, '-');
                cout << "Current Database Password: " << passwordDisplay << "\n\n"
                     << "(Enter new password, type 'CLEAR' to unset, or 0 to cancel)\n";
                string newPassword = Util::readPassword("Enter new password: ");
                if (newPassword == "0" || newPassword.empty()) break;
                if (!hasAdminSession(db, currentUserID, verifySession)) return;
                string targetPass = (newPassword == "CLEAR") ? "" : newPassword;
                persistSetting("Database Password", dbPass, targetPass, true,
                               string("[SUCCESS] Database Password ")
                               + (targetPass.empty() ? "cleared" : "updated") + "! (Restart required to apply)");
                break;
            }
            case 6:
                if (!editNumericSetting(db, currentUserID, verifySession, "Page Size", pageSize, 1, 100, false)) return;
                break;
            case 7: {
                Util::printHeader("Change Student Discount", 55, '-');
                cout << "Current Student Discount: " << Util::formatNumber(discount, -1) << "%\n\n";
                double newDiscount = discount;
                if (!Util::promptNumber(
                        "Enter new Student Discount (0-100, or negative to cancel): ",
                        newDiscount, 0.0, 100.0,
                        "Student Discount must be between 0% and 100%.", true)) {
                    break;
                }
                newDiscount = Util::roundTwoDecimals(newDiscount);
                if (newDiscount == discount) break;
                if (!hasAdminSession(db, currentUserID, verifySession)) return;
                if (Util::runQuery("Failed to update student discount", saveDiscount, db, newDiscount)) {
                    discount = newDiscount;
                    Util::showMessage("[SUCCESS] Student Discount updated successfully!");
                }
                break;
            }
            case 8: {
                mysqlpp::StoreQueryResult history;
                Util::paginate(history, { "Student Discount History", "", 0, "No discount history found." },
                               fetchDiscountHistory, db);
                break;
            }
            case 9:
                if (!editNumericSetting(db, currentUserID, verifySession, "Stolen Threshold", stolenHours, 1, 168, false, " hr(s)")) return;
                break;
        }
    }
}
