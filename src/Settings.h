#ifndef SETTINGS_H
#define SETTINGS_H

#include <string>

class Database;

namespace mysqlpp {
class StoreQueryResult;
}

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
    static void manageSettings(
        Database& db,
        int currentUserID,
        double (*fetchDiscount)(Database&),
        void (*saveDiscount)(Database&, double),
        mysqlpp::StoreQueryResult (*fetchDiscountHistory)(Database&),
        bool (*verifySession)(Database&, int, char));

private:
    Settings() = delete;
};

#endif // SETTINGS_H
