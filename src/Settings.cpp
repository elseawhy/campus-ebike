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
        string key = (equalsIndex == string::npos) ? "" : Util::trim(line.substr(0, equalsIndex));
        if (key.empty() || key[0] == '#' || key[0] == ';' || key[0] == '[') continue;
        string value = line.substr(equalsIndex + 1);
        if (!value.empty() && value[0] == ' ') value.erase(0, 1);
        if (key != "password") value = Util::trim(value);

        if (key == "password") dbPass = value;
        else if (key == "host" && isValidDbText(value, 255)) dbHost = value;
        else if (key == "port")         Util::parseBounded(value, dbPort, 1, 65535);
        else if (key == "database" && isValidDbText(value, 64)) dbName = value;
        else if (key == "username" && isValidDbText(value, 32)) dbUser = value;
        else if (key == "page_size")    Util::parseBounded(value, pageSize, 1, 100);
        else if (key == "discount")     Util::parseBounded(value, discount, 0.0, 100.0);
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
