#include "Settings.h"
#include "Util.h"
#include <fstream>
#include <iostream>

using namespace std;

static constexpr const char* SETTINGS_FILE = "settings.ini";

bool Settings::load() {
    ifstream file(SETTINGS_FILE);
    if (!file.is_open()) return false;

    string line;
    while (getline(file, line)) {
        string trimmed = Util::trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' || trimmed[0] == '[') continue;

        size_t equalsIndex = trimmed.find('=');
        if (equalsIndex == string::npos) continue;

        string key = Util::trim(trimmed.substr(0, equalsIndex));
        string value = Util::trim(trimmed.substr(equalsIndex + 1));

        try {
            if (key == "host" && !value.empty()) dbHost = value;
            else if (key == "port") {
                int parsedPort = stoi(value);
                if (parsedPort > 0 && parsedPort <= 65535) dbPort = parsedPort;
            } else if (key == "database" && !value.empty()) dbName = value;
            else if (key == "username" && !value.empty()) dbUser = value;
            else if (key == "password") dbPass = value;
            else if (key == "page_size") {
                int parsedPageSize = stoi(value);
                if (parsedPageSize >= 1 && parsedPageSize <= 100) pageSize = parsedPageSize;
            } else if (key == "discount") {
                double parsedDiscount = stod(value);
                if (parsedDiscount >= 0.0 && parsedDiscount <= 100.0) discount = parsedDiscount;
            }
        } catch (...) {}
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
            << "# Student rental discount percentage (0.0 to 100.0)\n"
            << "discount = " << discount << "\n";
    return true;
}

static void saveAndNotify(const string& successMessage) {
    if (Settings::save()) Util::showMessage(successMessage);
    else Util::showMessage(string("[ERROR] Updated for this session, but failed to save ") + SETTINGS_FILE + " to disk.", true);
}

static void editDbText(const string& label, string& field) {
    Util::printHeader("Change " + label, 55, '-');
    cout << "Current " << label << ": " << field << "\n\n";
    string newValue = Util::readLine("Enter new " + label + " (or press Enter to cancel): ");
    if (newValue.empty() || newValue == field) return;
    field = newValue;
    saveAndNotify("[SUCCESS] " + label + " updated! (Restart required to apply)");
}

template <typename ValueType>
static void editNumericSetting(const string& label, ValueType& field, ValueType minValue,
                               ValueType maxValue, bool requiresRestart, const char* unit = "") {
    string minText = Util::formatNumber(static_cast<double>(minValue), -1);
    string maxText = Util::formatNumber(static_cast<double>(maxValue), -1);
    Util::printHeader("Change " + label, 55, '-');
    cout << "Current " << label << ": " << field << unit << "\n\n";
    ValueType newValue = Util::getInput<ValueType>(
        "Enter new " + label + " (" + minText + "-" + maxText + ", or " + (minValue == 0 ? "negative" : "0") + " to cancel): ");
    if (newValue < minValue || newValue == field) return;
    if (newValue > maxValue) {
        Util::showMessage("[ERROR] " + label + " must be between " + minText + unit + " and " + maxText + unit + ".");
    } else {
        field = newValue;
        saveAndNotify("[SUCCESS] " + label + " updated"
                      + (requiresRestart ? "! (Restart required to apply)" : " successfully!"));
    }
}

void Settings::manageSettings() {
    while (true) {
        string passwordDisplay = dbPass.empty() ? "(not set)" : "********";
        const string options[] = {
            "Database Host:        " + dbHost,
            "Database Port:        " + to_string(dbPort),
            "Database Name:        " + dbName,
            "Database Username:    " + dbUser,
            "Database Password:    " + passwordDisplay,
            "Page Size:            " + to_string(pageSize),
            "Student Discount (%): " + Util::formatNumber(discount, -1) + "%",
            "Return to Main Menu"
        };

        switch (Util::selectMenu("System Settings", options, 72)) {
            case 1: editDbText("Database Host", dbHost); break;
            case 2: editNumericSetting("Database Port", dbPort, 1, 65535, true); break;
            case 3: editDbText("Database Name", dbName); break;
            case 4: editDbText("Database Username", dbUser); break;
            case 5: {
                Util::printHeader("Change Database Password", 55, '-');
                cout << "Current Database Password: " << passwordDisplay << "\n\n"
                     << "(Enter new password, type 'CLEAR' to unset, or 0 to cancel)\n";
                string newPassword = Util::readPassword("Enter new password: ");
                if (newPassword == "0" || newPassword.empty()) break;
                dbPass = (newPassword == "CLEAR") ? "" : newPassword;
                saveAndNotify(string("[SUCCESS] Database Password ")
                              + (dbPass.empty() ? "cleared" : "updated") + "! (Restart required to apply)");
                break;
            }
            case 6: editNumericSetting("Page Size", pageSize, 1, 100, false); break;
            case 7: editNumericSetting("Student Discount", discount, 0.0, 100.0, false, "%"); break;
            case 8: return;
        }
    }
}
