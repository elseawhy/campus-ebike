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

string Settings::trim(const string& str) {
    size_t first = 0;
    while (first < str.size() && (str[first] == ' ' || str[first] == '\t' || str[first] == '\r' || str[first] == '\n')) {
        first++;
    }
    if (first == str.size()) {
        return "";
    }
    size_t last = str.size() - 1;
    while (last > first && (str[last] == ' ' || str[last] == '\t' || str[last] == '\r' || str[last] == '\n')) {
        last--;
    }
    return str.substr(first, last - first + 1);
}

string Settings::normalizeKey(const string& key) {
    string normalized;
    for (char ch : key) {
        if (ch >= 'A' && ch <= 'Z') {
            normalized += static_cast<char>(ch + 32);
        } else if (ch != ' ' && ch != '\t' && ch != '_' && ch != '-') {
            normalized += ch;
        }
    }
    return normalized;
}

bool Settings::load(const string& filename) {
    ifstream file(filename);

    // If settings.ini is not found, check for config.ini or legacy db.conf to migrate seamlessly
    if (!file.is_open()) {
        if (filename != "config.ini") {
            ifstream configIni("config.ini");
            if (configIni.is_open()) {
                configIni.close();
                if (load("config.ini")) {
                    save(filename);
                    return true;
                }
            }
        }

        ifstream legacyFile("db.conf");
        if (legacyFile.is_open()) {
            string line;
            while (getline(legacyFile, line)) {
                size_t eqPos = line.find('=');
                if (eqPos == string::npos) continue;
                string key = normalizeKey(trim(line.substr(0, eqPos)));
                string val = trim(line.substr(eqPos + 1));
                if (key == "dbhost" || key == "host") dbHost = val;
                else if (key == "dbport" || key == "port") {
                    try { dbPort = static_cast<unsigned int>(stoul(val)); } catch (...) {}
                }
                else if (key == "dbname" || key == "database") dbName = val;
                else if (key == "dbuser" || key == "user" || key == "username") dbUser = val;
                else if (key == "dbpass" || key == "pass" || key == "password") dbPass = val;
            }
            legacyFile.close();
            save(filename);
            return true;
        }
        return false;
    }

    string line;
    while (getline(file, line)) {
        string trimmed = trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' || trimmed[0] == '[') {
            continue;
        }

        size_t eqPos = trimmed.find('=');
        if (eqPos == string::npos) continue;

        string key = normalizeKey(trim(trimmed.substr(0, eqPos)));
        string val = trim(trimmed.substr(eqPos + 1));

        if (key == "dbhost" || key == "host") {
            if (!val.empty()) dbHost = val;
        } else if (key == "dbport" || key == "port") {
            try {
                unsigned long parsedPort = stoul(val);
                if (parsedPort > 0 && parsedPort <= 65535) {
                    dbPort = static_cast<unsigned int>(parsedPort);
                }
            } catch (...) {}
        } else if (key == "dbname" || key == "database") {
            if (!val.empty()) dbName = val;
        } else if (key == "dbuser" || key == "user" || key == "username") {
            if (!val.empty()) dbUser = val;
        } else if (key == "dbpass" || key == "pass" || key == "password") {
            dbPass = val;
        } else if (key == "pagesize") {
            try {
                unsigned long parsedPageSize = stoul(val);
                if (parsedPageSize >= 1 && parsedPageSize <= 100) {
                    pageSize = static_cast<int>(parsedPageSize);
                }
            } catch (...) {}
        } else if (key == "discount" || key == "discountpercent" || key == "studentdiscountpercent") {
            try {
                double parsedDiscount = stod(val);
                if (parsedDiscount >= 0.0 && parsedDiscount <= 100.0) {
                    discount = parsedDiscount;
                }
            } catch (...) {}
        }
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

static void editDbText(const string& title, const string& label, string& field, const string& promptName, string& statusMessage) {
    Util::printHeader(title, 55, '-');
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

void Settings::manageSettings() {
    string statusMessage = "";

    while (true) {
        const string options[] = {
            "Database Host:        " + dbHost,
            "Database Port:        " + to_string(dbPort),
            "Database Name:        " + dbName,
            "Database Username:    " + dbUser,
            "Database Password:    " + string(dbPass.empty() ? "(not set)" : "********"),
            "Page Size:            " + to_string(pageSize),
            "Student Discount (%): " + to_string(static_cast<int>(discount)) + "%",
            "Return to Main Menu"
        };

        int choice = Util::selectMenu("System Settings", options, 72, statusMessage.empty() ? "" : ("  " + statusMessage + "\n"));
        statusMessage = "";

        switch (choice) {
            case 1:
                editDbText("Change Database Host", "Database Host", dbHost, "database host", statusMessage);
                break;
            case 2: {
                Util::printHeader("Change Database Port", 55, '-');
                cout << "Current Database Port: " << dbPort << "\n\n";
                int newPort = Util::getInput("Enter new database port (1-65535, or 0 to cancel): ");
                if (newPort <= 0 || newPort == static_cast<int>(dbPort)) {
                    statusMessage = "No changes made.";
                } else if (newPort > 65535) {
                    Util::clearScreen();
                    cout << "[ERROR] Invalid port number. Must be between 1 and 65535.\n\n";
                    Util::pause();
                } else {
                    dbPort = static_cast<unsigned int>(newPort);
                    save();
                    statusMessage = "[SUCCESS] Database Port updated! (Restart required to apply)";
                }
                break;
            }
            case 3:
                editDbText("Change Database Name", "Database Name", dbName, "database name", statusMessage);
                break;
            case 4:
                editDbText("Change Database Username", "Database Username", dbUser, "database username", statusMessage);
                break;
            case 5: {
                Util::printHeader("Change Database Password", 55, '-');
                cout << "Current Database Password: " << (dbPass.empty() ? "(not set)" : "********") << "\n\n";
                cout << "(Enter new password, type 'CLEAR' to unset, or 0 to cancel)\n";
                string newPass = Util::readLine("Enter new password: ");
                if (newPass == "0" || newPass.empty()) {
                    statusMessage = "No changes made.";
                } else if (newPass == "CLEAR") {
                    dbPass = "";
                    save();
                    statusMessage = "[SUCCESS] Database Password cleared! (Restart required to apply)";
                } else {
                    dbPass = newPass;
                    save();
                    statusMessage = "[SUCCESS] Database Password updated! (Restart required to apply)";
                }
                break;
            }
            case 6: {
                Util::printHeader("Change Page Size", 55, '-');
                cout << "Current Page Size: " << pageSize << "\n\n";
                int newPageSize = Util::getInput("Enter new page size (1-100, or 0 to cancel): ");
                if (newPageSize <= 0 || newPageSize == pageSize) {
                    statusMessage = "No changes made.";
                } else if (newPageSize > 100) {
                    Util::clearScreen();
                    cout << "[ERROR] Maximum allowed page size is 100.\n\n";
                    Util::pause();
                } else {
                    pageSize = newPageSize;
                    save();
                    statusMessage = "[SUCCESS] Page size updated successfully!";
                }
                break;
            }
            case 7: {
                Util::printHeader("Change Student Discount", 55, '-');
                cout << "Current Student Discount: " << discount << "%\n\n";
                double newDiscount = Util::getInput<double>("Enter new student discount percentage (0-100, or negative to cancel): ");
                if (newDiscount < 0.0 || newDiscount == discount) {
                    statusMessage = "No changes made.";
                } else if (newDiscount > 100.0) {
                    Util::clearScreen();
                    cout << "[ERROR] Student discount percentage cannot exceed 100%.\n\n";
                    Util::pause();
                } else {
                    discount = newDiscount;
                    save();
                    statusMessage = "[SUCCESS] Student discount updated successfully!";
                }
                break;
            }
            case 8:
                return;
        }
    }
}
