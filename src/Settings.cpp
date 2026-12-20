#include "Settings.h"
#include "Util.h"
#include <fstream>

using namespace std;

static constexpr const char* SETTINGS_FILE = "settings.ini";

template <typename ValueType>
static void parseBounded(const string& value, ValueType& target, ValueType minValue, ValueType maxValue) {
    ValueType parsed{};
    if (Util::parseNumber(value, parsed) && parsed >= minValue && parsed <= maxValue) target = parsed;
}

bool Settings::isValidDbText(const string& text, size_t maxLength) {
    if (text.empty() || text.length() > maxLength) return false;
    for (unsigned char character : text) if (character <= 32 || character >= 127) return false;
    return true;
}

bool Settings::load() {
    ifstream file(SETTINGS_FILE);
    if (!file.is_open()) return false;

    string line;
    while (getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        string key = Util::trim(line);
        if (key.empty() || key[0] == '#' || key[0] == ';' || key[0] == '[') continue;

        size_t equalsIndex = line.find('=');
        if (equalsIndex == string::npos) continue;

        key = Util::trim(line.substr(0, equalsIndex));
        line.erase(0, equalsIndex + 1);
        if (!line.empty() && line[0] == ' ') line.erase(0, 1);
        string value = Util::trim(line);

        if (key == "host" && isValidDbText(value, 255)) dbHost = value;
        else if (key == "port")         parseBounded(value, dbPort, 1, 65535);
        else if (key == "database" && isValidDbText(value, 64)) dbName = value;
        else if (key == "username" && isValidDbText(value, 32)) dbUser = value;
        else if (key == "password")     dbPass = line;
        else if (key == "page_size")    parseBounded(value, pageSize, 1, 100);
        else if (key == "discount")     { parseBounded(value, discount, 0.0, 100.0); discount = Util::roundTwoDecimals(discount); }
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
