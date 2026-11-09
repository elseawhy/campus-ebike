#ifndef CONFIG_H
#define CONFIG_H

#include <string>
#include <cstddef>

class Config {
public:
    // Database credentials
    static std::string dbHost;
    static unsigned int dbPort;
    static std::string dbName;
    static std::string dbUser;
    static std::string dbPass;

    // Application settings
    static size_t pageSize;
    static double studentDiscountPercent;

    // Load from INI (with seamless migration from legacy db.conf if needed)
    static bool load(const std::string& filename = "config.ini");

    // Save to INI
    static bool save(const std::string& filename = "config.ini");

private:
    Config() = delete;
    static std::string trim(const std::string& str);
    static std::string normalizeKey(const std::string& key);
};

#endif // CONFIG_H
