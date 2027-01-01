#ifndef SETTINGS_H
#define SETTINGS_H

#include <string>

class Settings {
public:
    inline static std::string dbHost = "localhost", dbName = "campus_ebike_db", dbUser = "root", dbPass, highlightColor = "green";
    inline static int dbPort = 3306, pageSize = 10, stolenHours = 6;
    inline static double discount = 40.0;

    static bool load();
    static bool save();

    static bool isValidDbText(const std::string& text, size_t maxLength) {
        if (text.empty() || text.length() > maxLength) return false;
        for (unsigned char character : text) if (character <= 32 || character >= 127) return false;
        return true;
    }
};

#endif // SETTINGS_H
