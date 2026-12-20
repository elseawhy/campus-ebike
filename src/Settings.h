#ifndef SETTINGS_H
#define SETTINGS_H

#include <string>

class Settings {
public:
    // Database credentials
    inline static std::string dbHost = "localhost";
    inline static int dbPort = 3306;
    inline static std::string dbName = "campus_ebike_db";
    inline static std::string dbUser = "root";
    inline static std::string dbPass = "";

    // Application settings
    inline static int pageSize = 10;
    inline static double discount = 40.0;
    inline static int stolenHours = 6;

    static bool load();
    static bool save();
    static bool isValidDbText(const std::string& text, size_t maxLength);
};

#endif // SETTINGS_H
