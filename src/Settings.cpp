#include "Settings.h"
#include "Util.h"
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
double Settings::studentDiscountPercent = 40.0;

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
        } else if (key == "studentdiscountpercent" || key == "discountpercent" || key == "discount") {
            try {
                double parsedDiscount = stod(val);
                if (parsedDiscount >= 0.0 && parsedDiscount <= 100.0) {
                    studentDiscountPercent = parsedDiscount;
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
            << "student_discount_percent = " << studentDiscountPercent << "\n";

    return true;
}

void Settings::manageSettings() {
    Util::clearScreen();
    while (true) {
        Util::printHeader("System Settings", 55, '=');
        cout << "  [1] Database Host:             " << dbHost << "\n";
        cout << "  [2] Database Port:             " << dbPort << "\n";
        cout << "  [3] Database Name:             " << dbName << "\n";
        cout << "  [4] Database Username:         " << dbUser << "\n";
        cout << "  [5] Database Password:         " << (dbPass.empty() ? "(not set)" : "********") << "\n";
        cout << "  [6] Page Size:                 " << pageSize << "\n";
        cout << "  [7] Student Discount (%):      " << studentDiscountPercent << "%\n";
        Util::printDivider(55, '-');
        cout << "1. Update Settings\n";
        cout << "2. Return to Main Menu\n";
        Util::printDivider(55, '=');

        switch (Util::getInput()) {
            case 1: {
                int selectedRow = Util::getInput("Enter row number to edit (1-7, or 0 to cancel): ");
                if (selectedRow <= 0) {
                    Util::clearScreen();
                    cout << "No changes made.\n\n";
                    break;
                }
                switch (selectedRow) {
                    case 1: {
                        Util::clearScreen();
                        Util::printHeader("Change Database Host", 55, '-');
                        cout << "Current Database Host: " << dbHost << "\n\n";
                        string newHost = Util::readLine("Enter new database host (or press Enter to cancel): ");
                        if (newHost.empty() || newHost == dbHost) {
                            Util::clearScreen();
                            cout << "No changes made.\n\n";
                        } else {
                            dbHost = newHost;
                            save();
                            Util::clearScreen();
                            cout << "[SUCCESS] Database host updated!\n";
                            cout << "Notice: Database connection changes will take effect upon application restart.\n\n";
                        }
                        break;
                    }
                    case 2: {
                        Util::clearScreen();
                        Util::printHeader("Change Database Port", 55, '-');
                        cout << "Current Database Port: " << dbPort << "\n\n";
                        int newPort = Util::getInput("Enter new database port (1-65535, or 0 to cancel): ");
                        if (newPort <= 0 || newPort == static_cast<int>(dbPort)) {
                            Util::clearScreen();
                            cout << "No changes made.\n\n";
                        } else if (newPort > 65535) {
                            Util::clearScreen();
                            cout << "[ERROR] Invalid port number. Must be between 1 and 65535.\n\n";
                            Util::pause();
                        } else {
                            dbPort = static_cast<unsigned int>(newPort);
                            save();
                            Util::clearScreen();
                            cout << "[SUCCESS] Database port updated!\n";
                            cout << "Notice: Database connection changes will take effect upon application restart.\n\n";
                        }
                        break;
                    }
                    case 3: {
                        Util::clearScreen();
                        Util::printHeader("Change Database Name", 55, '-');
                        cout << "Current Database Name: " << dbName << "\n\n";
                        string newDbName = Util::readLine("Enter new database name (or press Enter to cancel): ");
                        if (newDbName.empty() || newDbName == dbName) {
                            Util::clearScreen();
                            cout << "No changes made.\n\n";
                        } else {
                            dbName = newDbName;
                            save();
                            Util::clearScreen();
                            cout << "[SUCCESS] Database name updated!\n";
                            cout << "Notice: Database connection changes will take effect upon application restart.\n\n";
                        }
                        break;
                    }
                    case 4: {
                        Util::clearScreen();
                        Util::printHeader("Change Database Username", 55, '-');
                        cout << "Current Database Username: " << dbUser << "\n\n";
                        string newUser = Util::readLine("Enter new database username (or press Enter to cancel): ");
                        if (newUser.empty() || newUser == dbUser) {
                            Util::clearScreen();
                            cout << "No changes made.\n\n";
                        } else {
                            dbUser = newUser;
                            save();
                            Util::clearScreen();
                            cout << "[SUCCESS] Database username updated!\n";
                            cout << "Notice: Database connection changes will take effect upon application restart.\n\n";
                        }
                        break;
                    }
                    case 5: {
                        Util::clearScreen();
                        Util::printHeader("Change Database Password", 55, '-');
                        cout << "Current Database Password: " << (dbPass.empty() ? "(not set)" : "********") << "\n\n";
                        cout << "(Enter new password, type 'CLEAR' to unset, or 0 to cancel)\n";
                        string newPass = Util::readLine("Enter new password: ");
                        if (newPass == "0" || newPass.empty()) {
                            Util::clearScreen();
                            cout << "No changes made.\n\n";
                        } else if (newPass == "CLEAR") {
                            dbPass = "";
                            save();
                            Util::clearScreen();
                            cout << "[SUCCESS] Database password cleared!\n";
                            cout << "Notice: Database connection changes will take effect upon application restart.\n\n";
                        } else {
                            dbPass = newPass;
                            save();
                            Util::clearScreen();
                            cout << "[SUCCESS] Database password updated!\n";
                            cout << "Notice: Database connection changes will take effect upon application restart.\n\n";
                        }
                        break;
                    }
                    case 6: {
                        Util::clearScreen();
                        Util::printHeader("Change Page Size", 55, '-');
                        cout << "Current Page Size: " << pageSize << "\n\n";
                        int newPageSize = Util::getInput("Enter new page size (1-100, or 0 to cancel): ");
                        if (newPageSize <= 0 || newPageSize == pageSize) {
                            Util::clearScreen();
                            cout << "No changes made.\n\n";
                        } else if (newPageSize > 100) {
                            Util::clearScreen();
                            cout << "[ERROR] Maximum allowed page size is 100.\n\n";
                            Util::pause();
                        } else {
                            pageSize = newPageSize;
                            save();
                            Util::clearScreen();
                            cout << "[SUCCESS] Page size updated successfully!\n\n";
                        }
                        break;
                    }
                    case 7: {
                        Util::clearScreen();
                        Util::printHeader("Change Student Discount", 55, '-');
                        cout << "Current Student Discount: " << studentDiscountPercent << "%\n\n";
                        double newDiscount = Util::getInput<double>("Enter new student discount percentage (0-100, or negative to cancel): ");
                        if (newDiscount < 0.0 || newDiscount == studentDiscountPercent) {
                            Util::clearScreen();
                            cout << "No changes made.\n\n";
                        } else if (newDiscount > 100.0) {
                            Util::clearScreen();
                            cout << "[ERROR] Student discount percentage cannot exceed 100%.\n\n";
                            Util::pause();
                        } else {
                            studentDiscountPercent = newDiscount;
                            save();
                            Util::clearScreen();
                            cout << "[SUCCESS] Student discount updated successfully!\n\n";
                        }
                        break;
                    }
                    default:
                        Util::clearScreen();
                        cout << "[ERROR] Invalid row number. Please choose between 1 and 7.\n\n";
                        Util::pause();
                        break;
                }
                break;
            }
            case 2:
                Util::clearScreen();
                return;
            default:
                Util::invalidChoice();
                break;
        }
    }
}
