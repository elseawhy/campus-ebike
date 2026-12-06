#include "Settings.h"
#include "Util.h"
#include <fstream>
#include <iostream>

using namespace std;

static string normalizeKey(const string& key) {
    string normalized;
    for (char character : key) {
        if (character != ' ' && character != '\t' && character != '_' && character != '-') {
            normalized += Util::toLowerChar(character);
        }
    }
    return normalized;
}

bool Settings::load(const string& filename) {
    ifstream file(filename);
    if (!file.is_open()) {
        if (filename == "settings.ini") {
            for (const char* legacyFile : { "config.ini", "db.conf" }) {
                if (load(legacyFile)) {
                    save(filename);
                    return true;
                }
            }
        }
        return false;
    }

    string line;
    while (getline(file, line)) {
        string trimmed = Util::trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' || trimmed[0] == '[') continue;

        size_t equalsPos = trimmed.find('=');
        if (equalsPos == string::npos) continue;

        string key = normalizeKey(trimmed.substr(0, equalsPos));
        string value = Util::trim(trimmed.substr(equalsPos + 1));

        try {
            if ((key == "dbhost" || key == "host") && !value.empty()) {
                dbHost = value;
            } else if (key == "dbport" || key == "port") {
                int parsedPort = stoi(value);
                if (parsedPort > 0 && parsedPort <= 65535) dbPort = parsedPort;
            } else if ((key == "dbname" || key == "database") && !value.empty()) {
                dbName = value;
            } else if ((key == "dbuser" || key == "user" || key == "username") && !value.empty()) {
                dbUser = value;
            } else if (key == "dbpass" || key == "pass" || key == "password") {
                dbPass = value;
            } else if (key == "pagesize") {
                int parsedPageSize = stoi(value);
                if (parsedPageSize >= 1 && parsedPageSize <= 100) pageSize = parsedPageSize;
            } else if (key == "discount" || key == "discountpercent" || key == "studentdiscountpercent") {
                double parsedDiscount = stod(value);
                if (parsedDiscount >= 0.0 && parsedDiscount <= 100.0) discount = parsedDiscount;
            }
        } catch (...) {}
    }
    return true;
}

bool Settings::save(const string& filename) {
    ofstream outFile(filename);
    if (!outFile.is_open()) {
        cerr << "[WARNING] Could not save " << filename << " to disk.\n";
        return false;
    }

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

static void editDbText(const string& label, string& field, string& statusMessage) {
    Util::printHeader("Change " + label, 55, '-');
    cout << "Current " << label << ": " << field << "\n\n";
    string newValue = Util::readLine("Enter new " + label + " (or press Enter to cancel): ");
    if (newValue.empty() || newValue == field) {
        statusMessage = "No changes made.";
    } else {
        field = newValue;
        Settings::save();
        statusMessage = "[SUCCESS] " + label + " updated! (Restart required to apply)";
    }
}

template <typename ValueType>
static void editNumericSetting(const string& label,
                               ValueType& field,
                               ValueType minValue,
                               ValueType maxValue,
                               const string& prompt,
                               const string& errorMessage,
                               bool requiresRestart,
                               string& statusMessage,
                               const char* unit = "") {
    Util::printHeader("Change " + label, 55, '-');
    cout << "Current " << label << ": " << field << unit << "\n\n";
    ValueType newValue = Util::getInput<ValueType>(prompt);
    if (newValue < minValue || newValue == field) {
        statusMessage = "No changes made.";
    } else if (newValue > maxValue) {
        Util::showMessage("[ERROR] " + errorMessage);
    } else {
        field = newValue;
        Settings::save();
        statusMessage = "[SUCCESS] " + label + " updated"
                      + (requiresRestart ? "! (Restart required to apply)" : " successfully!");
    }
}

void Settings::manageSettings() {
    string statusMessage;
    while (true) {
        string passwordDisplay = dbPass.empty() ? "(not set)" : "********";
        const string options[] = {
            "Database Host:        " + dbHost,
            "Database Port:        " + to_string(dbPort),
            "Database Name:        " + dbName,
            "Database Username:    " + dbUser,
            "Database Password:    " + passwordDisplay,
            "Page Size:            " + to_string(pageSize),
            "Student Discount (%): " + Util::formatNumber(discount) + "%",
            "Return to Main Menu"
        };

        int choice = Util::selectMenu("System Settings", options, 72,
            statusMessage.empty() ? "" : ("  " + statusMessage + "\n"));
        statusMessage.clear();

        switch (choice) {
            case 1: editDbText("Database Host", dbHost, statusMessage); break;
            case 2:
                editNumericSetting("Database Port", dbPort, 1, 65535,
                    "Enter new database port (1-65535, or 0 to cancel): ",
                    "Invalid port number. Must be between 1 and 65535.", true, statusMessage);
                break;
            case 3: editDbText("Database Name", dbName, statusMessage); break;
            case 4: editDbText("Database Username", dbUser, statusMessage); break;
            case 5: {
                Util::printHeader("Change Database Password", 55, '-');
                cout << "Current Database Password: " << passwordDisplay << "\n\n"
                     << "(Enter new password, type 'CLEAR' to unset, or 0 to cancel)\n";
                string newPassword = Util::readPassword("Enter new password: ");
                if (newPassword == "0" || newPassword.empty()) {
                    statusMessage = "No changes made.";
                } else {
                    dbPass = (newPassword == "CLEAR") ? "" : newPassword;
                    save();
                    statusMessage = string("[SUCCESS] Database Password ")
                                  + (dbPass.empty() ? "cleared" : "updated") + "! (Restart required to apply)";
                }
                break;
            }
            case 6:
                editNumericSetting("Page Size", pageSize, 1, 100,
                    "Enter new page size (1-100, or 0 to cancel): ",
                    "Maximum allowed page size is 100.", false, statusMessage);
                break;
            case 7:
                editNumericSetting("Student Discount", discount, 0.0, 100.0,
                    "Enter new student discount percentage (0-100, or negative to cancel): ",
                    "Student discount percentage cannot exceed 100%.", false, statusMessage, "%");
                break;
            case 8:
                return;
        }
    }
}
