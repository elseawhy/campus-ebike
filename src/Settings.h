#ifndef SETTINGS_H
#define SETTINGS_H

#include <string>

class Settings {
public:
    // Database credentials
    static std::string dbHost;
    static unsigned int dbPort;
    static std::string dbName;
    static std::string dbUser;
    static std::string dbPass;

    // Application settings
    static int pageSize;
    static double discount;

    // Return amount after applying the student discount for role 'S'
    static double applyDiscount(double amount, char role);

    // Load from INI (with seamless migration from config.ini or legacy db.conf)
    static bool load(const std::string& filename = "settings.ini");

    // Save to INI
    static bool save(const std::string& filename = "settings.ini");

    // Interactive system settings management UI (Admin only)
    static void manageSettings();

private:
    Settings() = delete;
    static std::string trim(const std::string& str);
    static std::string normalizeKey(const std::string& key);
};

#endif // SETTINGS_H
