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

    static double applyDiscount(double amount, char role) {
        return (role == 'S') ? (amount * (1.0 - (discount / 100.0))) : amount;
    }

    static bool load(const std::string& filename = "settings.ini");
    static bool save(const std::string& filename = "settings.ini");
    static void manageSettings();

private:
    Settings() = delete;
};

#endif // SETTINGS_H
