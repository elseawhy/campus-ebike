#ifndef SETTINGS_H
#define SETTINGS_H

#include <string>

class Settings {
public:
    inline static std::string dbHost = "localhost", dbName = "campus_ebike_db", dbUser = "root", dbPass = "";
    inline static int dbPort = 3306, pageSize = 10, stolenHours = 6;
    inline static double discount = 40.0;

    static bool load();
    static bool save();
    static bool isValidDbText(const std::string& text, size_t maxLength);
};

#endif // SETTINGS_H
