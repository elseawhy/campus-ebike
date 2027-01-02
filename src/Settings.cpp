#include "Settings.h"
#include "Util.h"
#include <fstream>

using namespace std;

bool Settings::load() {
    ifstream file("settings.ini");
    if (!file.is_open()) return false;

    for (string line; getline(file, line); ) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t equalsIndex = line.find('=');
        if (equalsIndex == string::npos) continue;
        string key = Util::trim(line.substr(0, equalsIndex));
        if (key.empty() || key[0] == '#' || key[0] == ';' || key[0] == '[') continue;
        size_t valueStart = equalsIndex + 1 + (equalsIndex + 1 < line.size() && line[equalsIndex + 1] == ' ');
        string value = (key == "password") ? line.substr(valueStart) : Util::trim(line.substr(valueStart));

        if (key == "password") dbPass = value;
        else if (key == "host" && isValidDbText(value, 255)) dbHost = value;
        else if (key == "port")         Util::parseBounded(value, dbPort, 1, 65535);
        else if (key == "database" && isValidDbText(value, 64)) dbName = value;
        else if (key == "username" && isValidDbText(value, 32)) dbUser = value;
        else if (key == "page_size")    Util::parseBounded(value, pageSize, 1, 100);
        else if (key == "stolen_hours") Util::parseBounded(value, stolenHours, 1, 168);
        else if (key == "highlight_color") Util::applyHighlightColor(value);
    }

    return true;
}

bool Settings::save() {
    return static_cast<bool>((ofstream("settings.ini")
        << "# Campus E-Bike Rental System Settings\n\n[database]\n"
        << "host = " << dbHost << "\nport = " << dbPort << "\ndatabase = " << dbName
        << "\nusername = " << dbUser << "\npassword = " << dbPass << "\n\n[application]\n"
        << "# Number of items per page in tabular listings\npage_size = " << pageSize << "\n"
        << "# Minimum active rental hours before a bike can be marked stolen (1 to 168)\nstolen_hours = " << stolenHours << "\n"
        << "# Accent color for titles and active selections (green, cyan, yellow, orange, red, white)\nhighlight_color = " << highlightColor << "\n").flush());
}
