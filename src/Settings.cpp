#include "Settings.h"
#include "Util.h"
#include <fstream>

using namespace std;

template <typename ValueType>
static void parseBounded(const string& value, ValueType& target, ValueType minValue, ValueType maxValue) {
    if (ValueType parsed{}; Util::parseNumber(value, parsed) && parsed >= minValue && parsed <= maxValue) {
        if constexpr (ValueType{1} / ValueType{2} != ValueType{0}) parsed = Util::roundTwoDecimals(parsed);
        target = parsed;
    }
}

bool Settings::load() {
    ifstream file("settings.ini");
    if (!file.is_open()) return false;

    for (string line; getline(file, line); ) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t equalsIndex = line.find('=');
        string key = (equalsIndex == string::npos) ? "" : Util::trim(line.substr(0, equalsIndex));
        if (key.empty() || key[0] == '#' || key[0] == ';' || key[0] == '[') continue;
        line.erase(0, equalsIndex + 1);
        if (!line.empty() && line[0] == ' ') line.erase(0, 1);
        if (key == "password") dbPass = line;
        else if (line = Util::trim(line); key == "host" && isValidDbText(line, 255)) dbHost = line;
        else if (key == "port")         parseBounded(line, dbPort, 1, 65535);
        else if (key == "database" && isValidDbText(line, 64)) dbName = line;
        else if (key == "username" && isValidDbText(line, 32)) dbUser = line;
        else if (key == "page_size")    parseBounded(line, pageSize, 1, 100);
        else if (key == "discount")     parseBounded(line, discount, 0.0, 100.0);
        else if (key == "stolen_hours") parseBounded(line, stolenHours, 1, 168);
    }
    return true;
}

bool Settings::save() {
    ofstream outFile("settings.ini");
    return outFile.is_open() && static_cast<bool>((outFile
        << "# Campus E-Bike Rental System Settings\n\n[database]\n"
        << "host = " << dbHost << "\nport = " << dbPort << "\ndatabase = " << dbName
        << "\nusername = " << dbUser << "\npassword = " << dbPass << "\n\n[application]\n"
        << "# Number of items per page in tabular listings\npage_size = " << pageSize << "\n"
        << "# Minimum active rental hours before a bike can be marked stolen (1 to 168)\nstolen_hours = " << stolenHours << "\n").flush());
}
