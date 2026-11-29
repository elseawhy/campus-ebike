#include "Settings.h"
#include "util/Util.h"
#include <fstream>
#include <iostream>

using namespace std;

// Default values
string Settings::dbHost = "localhost";
unsigned int Settings::dbPort = 3306;
string Settings::dbName = "campus_ebike_db";
string Settings::dbUser = "root";
string Settings::dbPass = "";

int Settings::pageSize = 10;
double Settings::discount = 40.0;

double Settings::applyDiscount(double amount, char role) {
    return (role == 'S') ? (amount * (1.0 - (discount / 100.0))) : amount;
}

string Settings::normalizeKey(const string& key) {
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

    // If settings.ini is not found, check for config.ini or legacy db.conf to migrate seamlessly
    if (!file.is_open()) {
        if (filename == "settings.ini") {
            const char* legacyFiles[] = { "config.ini", "db.conf" };
            for (const char* legacyFile : legacyFiles) {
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
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' || trimmed[0] == '[') {
            continue;
        }

        size_t eqPos = trimmed.find('=');
        if (eqPos == string::npos) continue;

        string key = normalizeKey(trimmed.substr(0, eqPos));
        string value = Util::trim(trimmed.substr(eqPos + 1));

        try {
            if (key == "dbhost" || key == "host") {
                if (!value.empty()) dbHost = value;
            } else if (key == "dbport" || key == "port") {
                unsigned long parsedPort = stoul(value);
                if (parsedPort > 0 && parsedPort <= 65535) dbPort = static_cast<unsigned int>(parsedPort);
            } else if (key == "dbname" || key == "database") {
                if (!value.empty()) dbName = value;
            } else if (key == "dbuser" || key == "user" || key == "username") {
                if (!value.empty()) dbUser = value;
            } else if (key == "dbpass" || key == "pass" || key == "password") {
                dbPass = value;
            } else if (key == "pagesize") {
                unsigned long parsedPageSize = stoul(value);
                if (parsedPageSize >= 1 && parsedPageSize <= 100) pageSize = static_cast<int>(parsedPageSize);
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

static void editDbText(const string& label, string& field, const string& promptName, string& statusMessage) {
    Util::printHeader("Change " + label, 55, '-');
    cout << "Current " << label << ": " << field << "\n\n";
    string newValue = Util::readLine("Enter new " + promptName + " (or press Enter to cancel): ");
    if (newValue.empty() || newValue == field) {
        statusMessage = "No changes made.";
    } else {
        field = newValue;
        Settings::save();
        statusMessage = "[SUCCESS] " + label + " updated! (Restart required to apply)";
    }
}

template <typename T>
static void editNumericSetting(const string& label,
                               T& field,
                               T minValue,
                               T maxValue,
                               const string& prompt,
                               const string& errorMessage,
                               bool requiresRestart,
                               string& statusMessage) {
    Util::printHeader("Change " + label, 55, '-');
    cout << "Current " << label << ": " << field << (label == "Student Discount" ? "%" : "") << "\n\n";
    T newValue = Util::getInput<T>(prompt);
    if (newValue < minValue || newValue == field) {
        statusMessage = "No changes made.";
    } else if (newValue > maxValue) {
        Util::clearScreen();
        cout << "[ERROR] " << errorMessage << "\n\n";
        Util::pause();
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
        const string options[] = {
            "Database Host:        " + dbHost,
            "Database Port:        " + to_string(dbPort),
            "Database Name:        " + dbName,
            "Database Username:    " + dbUser,
            "Database Password:    " + string(dbPass.empty() ? "(not set)" : "********"),
            "Page Size:            " + to_string(pageSize),
            "Student Discount (%): " + Util::formatNumber(discount) + "%",
            "Return to Main Menu"
        };

        int choice = Util::selectMenu("System Settings", options, 72,
            statusMessage.empty() ? "" : ("  " + statusMessage + "\n"));
        statusMessage.clear();

        switch (choice) {
            case 1:
                editDbText("Database Host", dbHost, "database host", statusMessage);
                break;
            case 2: {
                int portValue = static_cast<int>(dbPort);
                editNumericSetting("Database Port", portValue, 1, 65535,
                    "Enter new database port (1-65535, or 0 to cancel): ",
                    "Invalid port number. Must be between 1 and 65535.", true, statusMessage);
                dbPort = static_cast<unsigned int>(portValue);
                break;
            }
            case 3:
                editDbText("Database Name", dbName, "database name", statusMessage);
                break;
            case 4:
                editDbText("Database Username", dbUser, "database username", statusMessage);
                break;
            case 5: {
                Util::printHeader("Change Database Password", 55, '-');
                cout << "Current Database Password: " << (dbPass.empty() ? "(not set)" : "********") << "\n\n"
                     << "(Enter new password, type 'CLEAR' to unset, or 0 to cancel)\n";
                string newPass = Util::readPassword("Enter new password: ");
                if (newPass == "0" || newPass.empty()) {
                    statusMessage = "No changes made.";
                } else {
                    dbPass = (newPass == "CLEAR") ? "" : newPass;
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
                    "Student discount percentage cannot exceed 100%.", false, statusMessage);
                break;
            case 8:
                return;
        }
    }
}
