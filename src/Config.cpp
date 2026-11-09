#include "Config.h"
#include <fstream>
#include <iostream>

using namespace std;

// Default values
string Config::dbHost = "localhost";
unsigned int Config::dbPort = 3306;
string Config::dbName = "campus_ebike_db";
string Config::dbUser = "root";
string Config::dbPass = "";

size_t Config::pageSize = 10;
double Config::studentDiscountPercent = 40.0;

string Config::trim(const string& str) {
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

string Config::normalizeKey(const string& key) {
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

bool Config::load(const string& filename) {
    ifstream file(filename);

    // If config.ini is not found, check for legacy db.conf to migrate seamlessly
    if (!file.is_open()) {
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
            // Save newly created config.ini with migrated DB credentials and defaults
            save(filename);
            return true;
        }
        return false; // Neither config.ini nor db.conf exists (first boot needed)
    }

    string line;
    while (getline(file, line)) {
        string trimmed = trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' || trimmed[0] == '[') {
            continue; // Skip comments, empty lines, and section headers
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
                    pageSize = static_cast<size_t>(parsedPageSize);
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

bool Config::save(const string& filename) {
    ofstream outFile(filename);
    if (!outFile.is_open()) {
        cerr << "[WARNING] Could not save " << filename << " to disk.\n";
        return false;
    }

    outFile << "# Campus E-Bike Rental System Configuration\n\n"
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
