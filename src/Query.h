#ifndef QUERY_H
#define QUERY_H

#include "Database.h"

enum class ReportPeriod { ALL_TIME = 1, TODAY, PAST_7_DAYS, PAST_30_DAYS };

struct BikeDashboardStats {
    int totalBikes = 0, availableCount = 0, inUseCount = 0, lowBatteryCount = 0;
    int chargingCount = 0, damagedCount = 0, repairCount = 0, stolenCount = 0, disposedCount = 0;
    int totalLocations = 0, totalCapacity = 0;
    int activeUsers = 0, studentCount = 0, nonStudentCount = 0, staffCount = 0, adminCount = 0;
    int activeRentalBikeID = 0, activeRepairBikeID = 0;
    std::string activeRepairModel;
};

struct ReportData {
    struct ModelTripStat { std::string modelName; int trips = 0; double revenue = 0.0; };
    struct TrendBucket { std::string label; double revenue = 0.0, repairCost = 0.0; };

    std::string periodLabel, trendSubtitle, generatedAt = "N/A";
    double grossRevenue = 0.0, repairCosts = 0.0, netProfit = 0.0;
    int completedTrips = 0, completedRepairs = 0, ongoingRepairs = 0;
    long long totalTripMinutes = 0;
    ModelTripStat popularModels[5];
    TrendBucket trend[7];
    int popularModelCount = 0, trendCount = 0;
};

class Query {
public:
    // Generic single-table helpers
    static bool recordExists(Database& db, const char* table, const char* column,
                             const std::string& value, int excludeID = 0) {
        return !db(
            std::string("SELECT 1 FROM ") + table + " WHERE " + column + " = %0q"
            + (excludeID > 0 ? (std::string(" AND ") + table + "ID != " + std::to_string(excludeID)) : "")
            + " LIMIT 1;", value).empty();
    }

    static bool updateField(Database& db, const char* table, int id,
                            const char* column, const mysqlpp::SQLTypeAdapter& value, const char* extraWhere = "") {
        return db.execute(
            std::string("UPDATE ") + table + " SET " + column + " = %0q WHERE " + table + "ID = %1" + extraWhere + ";",
            value, id).rows() > 0;
    }

    // User queries
    static mysqlpp::StoreQueryResult getUserAuth(Database& db, int userID, const std::string& username = "", const std::string& password = "");
    static mysqlpp::StoreQueryResult getUserDetails(Database& db, int userID) {
        return db(
            "SELECT u.UserID, u.Name, u.Email, u.Username, u.PhoneNumber, u.Role, "
            "(u.DeletionDate IS NOT NULL) AS IsDeleted, "
            "COALESCE(DATE_FORMAT(u.DeletionDate, '%%Y-%%m-%%d %%H:%%i'), 'N/A') AS DeletionDate, "
            "COALESCE(u.DeletionReason, 'N/A') AS DeletionReason, "
            "(SELECT COUNT(*) FROM RENTAL WHERE UserID = u.UserID AND EndTime IS NULL) AS ActiveRentals, "
            "(SELECT COUNT(*) FROM REPAIR WHERE UserID = u.UserID AND DateFixed IS NULL) AS ActiveRepairs "
            "FROM USER u WHERE u.UserID = %0;",
            userID);
    }
    static bool createUser(Database& db, const std::string& name, const std::string& email,
                           const std::string& username, const std::string& phone,
                           const std::string& password, char role);
    static bool updateUserPassword(Database& db, int userID, const std::string& password);
    static bool updateUserRole(Database& db, int userID, char newRole, int& outReleasedRepairs);
    static bool deleteUser(Database& db, int userID, const std::string& reason);

    // Model & pricing queries
    static mysqlpp::StoreQueryResult getModelsWithRates(Database& db) {
        return db(
            "SELECT m.ModelID AS 'Model ID', m.ModelName AS 'Model Name', "
            "CONCAT('RM ', FORMAT(COALESCE(r.HourlyRate, 0.00), 2)) AS 'Rate (RM/hr)', "
            "COALESCE(DATE_FORMAT(r.StartDate, '%Y-%m-%d'), 'N/A') AS 'Effective Date', "
            "(SELECT COUNT(*) FROM BIKE WHERE ModelID = m.ModelID) AS TotalBikes, "
            "COALESCE(r.HourlyRate, 0.00) AS HourlyRate, r.StartDate AS StartDate "
            "FROM MODEL m LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL "
            "ORDER BY m.ModelID ASC;");
    }
    static double getActiveDiscount(Database& db) {
        mysqlpp::StoreQueryResult result = db(
            "SELECT DiscountPercent FROM DISCOUNT_HISTORY WHERE EndDate IS NULL ORDER BY StartDate DESC, DiscountID DESC LIMIT 1;");
        return result.empty() ? 0.0 : static_cast<double>(result[0]["DiscountPercent"]);
    }
    static bool updatePricingHistory(Database& db, int modelID, double newValue);
    static mysqlpp::StoreQueryResult getPricingHistory(Database& db, int modelID = 0) {
        return db(
            std::string("SELECT ")
            + (modelID > 0 ? "RateID AS 'Rate ID', CONCAT('RM ', FORMAT(HourlyRate, 2)) AS 'Rate (RM/hr)'"
                           : "DiscountID AS 'Discount ID', CONCAT(FORMAT(DiscountPercent, 2), '%') AS 'Discount (%)'")
            + ", COALESCE(DATE_FORMAT(StartDate, '%Y-%m-%d %H:%i:%s'), 'N/A') AS 'Start Date', "
              "COALESCE(DATE_FORMAT(EndDate, '%Y-%m-%d %H:%i:%s'), 'Active Now') AS 'End Date' FROM "
            + (modelID > 0 ? ("RATE_HISTORY WHERE ModelID = " + std::to_string(modelID) + " ORDER BY StartDate DESC, RateID DESC;")
                           : "DISCOUNT_HISTORY ORDER BY StartDate DESC, DiscountID DESC;"));
    }

    // Bike fleet & location queries
    static BikeDashboardStats getBikeDashboardStats(Database& db, int userID = 0);
    static mysqlpp::StoreQueryResult getStationsWithCounts(Database& db) {
        return db(
            "SELECT l.LocationID AS 'Location ID', l.LocationName AS 'Location Name', "
            "COUNT(b.State = 'A' OR NULL) AS Available, "
            "COUNT(b.State NOT IN ('I', 'S', 'X') OR NULL) AS 'Parked Bikes', l.Capacity, "
            "GREATEST(0, l.Capacity - COUNT(b.State NOT IN ('I', 'S', 'X') OR NULL)) AS 'Free Slots', "
            "COUNT(b.BikeID) AS TotalBikes "
            "FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID "
            "GROUP BY l.LocationID, l.LocationName, l.Capacity ORDER BY l.LocationID ASC;");
    }
    static int updateLocationCapacity(Database& db, int locationID, int newCapacity);
    static int insertBikes(Database& db, int modelID, int locationID, int quantity);
    static mysqlpp::StoreQueryResult getBikes(Database& db, int stationID, bool modeFlag);
    static mysqlpp::StoreQueryResult getBikeDetails(Database& db, int bikeID) {
        return db(
            "SELECT m.ModelName, b.LocationID, l.LocationName, b.State, "
            "COALESCE(DATE_FORMAT(b.DeletionDate, '%%Y-%%m-%%d %%H:%%i'), 'N/A') AS DeletionDate, "
            "COALESCE(b.DeletionReason, 'N/A') AS DeletionReason, "
            "COALESCE((SELECT u.Name FROM RENTAL r JOIN USER u ON r.UserID = u.UserID "
            "WHERE r.BikeID = b.BikeID ORDER BY r.StartTime DESC, r.RentalID DESC LIMIT 1), 'N/A') AS LastUser "
            "FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
            "JOIN LOCATION l ON b.LocationID = l.LocationID WHERE b.BikeID = %0;",
            bikeID);
    }
    static bool updateBikeState(Database& db, int bikeID, char newState, const std::string& reason = "") {
        std::string sql = std::string("UPDATE BIKE SET State = %0q")
            + (newState == 'X' ? ", DeletionReason = %2q, DeletionDate = NOW()"
                               : (newState == 'S' ? ", DeletionReason = NULL, DeletionDate = NOW()" : ""))
            + " WHERE BikeID = %1 AND State NOT IN ("
            + (newState == 'X' ? "'I', 'R', 'X'" : "'I', 'R', 'S', 'X'")
            + ") AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %1 AND DateFixed IS NULL);";
        return (newState == 'X' ? db.execute(sql, newState, bikeID, reason)
                                : db.execute(sql, newState, bikeID)).rows() > 0;
    }
    static int moveBikeToLocation(Database& db, int bikeID, int locationID, char recoveredState = '\0');
    static mysqlpp::StoreQueryResult getMaintenanceStations(Database& db, bool forRepair) {
        return db(
            std::string("SELECT l.LocationID AS 'Location ID', l.LocationName AS 'Location Name', ")
            + (forRepair ? "COUNT(b.State = 'D' OR NULL) AS 'Damaged', COUNT(b.State = 'R' OR NULL) AS 'Under Repair'"
                         : "COUNT(b.State = 'L' OR NULL) AS 'Low Battery', COUNT(b.State = 'C' OR NULL) AS 'Charging'")
            + " FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID GROUP BY l.LocationID, l.LocationName ORDER BY "
            + (forRepair ? "(COUNT(b.State = 'D' OR NULL) > 0) DESC, (COUNT(b.State = 'R' OR NULL) > 0) DESC"
                         : "(COUNT(b.State IN ('L', 'C') OR NULL) > 0) DESC")
            + ", l.LocationID ASC;");
    }

    // Repair queries
    static mysqlpp::StoreQueryResult getActiveRepair(Database& db, int targetID, bool byUser = false) {
        return db(
            std::string("SELECT r.RepairID, r.UserID, r.BikeID, u.Name AS StaffName, u.Username AS StaffUsername, "
                        "m.ModelName, l.LocationName, b.State, ")
            + (byUser ? "r.DateReported" : "COALESCE(DATE_FORMAT(r.DateReported, '%%Y-%%m-%%d %%H:%%i'), 'N/A') AS DateReported")
            + ", r.Description, r.RepairCost "
              "FROM REPAIR r JOIN USER u ON r.UserID = u.UserID "
              "JOIN BIKE b ON r.BikeID = b.BikeID JOIN MODEL m ON b.ModelID = m.ModelID "
              "JOIN LOCATION l ON b.LocationID = l.LocationID WHERE "
            + (byUser ? "r.UserID" : "r.BikeID") + " = %0 AND r.DateFixed IS NULL "
            "ORDER BY r.DateReported DESC, r.RepairID DESC LIMIT 1;",
            targetID);
    }
    static bool finishRepair(Database& db, int repairID, int bikeID, bool isComplete = false);

    // Rental & report queries
    static int returnBike(Database& db, int rentalID, int bikeID, int dropOffStationID, long long* outElapsedSeconds = nullptr);
    static int markBikeStolen(Database& db, int rentalID, int bikeID, int offenderUserID,
                              bool banUser, bool allowBanPrivileged, long long minSeconds);
    static mysqlpp::StoreQueryResult getRentalHistory(Database& db, int userID);
    static mysqlpp::StoreQueryResult getRentalDetails(Database& db, int targetID, bool byUser = false);
    static mysqlpp::StoreQueryResult getUserRentalSummary(Database& db, int userID);
    static ReportData generateReport(Database& db, ReportPeriod period);
};

#endif // QUERY_H
