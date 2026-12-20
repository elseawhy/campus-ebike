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

struct UserRentalSummary {
    int totalCompletedRides = 0, availableBikes = 0, totalLocations = 0, lastBikeID = 0;
    bool hasLastRide = false;
    std::string lastModelName;
    long long lastElapsedSeconds = 0;
    double lastHourlyRate = 0.0, lastDiscountPercent = 0.0;
};

class Query {
public:
    // Generic single-table helpers
    static bool recordExists(Database& db, const char* table, const char* column,
                             const std::string& value, int excludeID = 0) {
        return !db.store(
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

    static bool deleteCatalogEntity(Database& db, const char* table, int entityID) {
        return db.execute(
            std::string("DELETE FROM ") + table + " WHERE " + table + "ID = %0 "
            "AND NOT EXISTS (SELECT 1 FROM BIKE WHERE " + table + "ID = %0);",
            entityID).rows() > 0;
    }

    // User queries
    static mysqlpp::StoreQueryResult getUserAuth(Database& db, int userID, const std::string& username = "", const std::string& password = "");
    static bool isSessionValid(Database& db, int userID, char requiredRole = '\0') {
        return !db.store(
            std::string("SELECT 1 FROM USER WHERE UserID = %0 AND DeletionDate IS NULL")
            + (requiredRole == 'A' ? " AND Role = 'A';"
               : (requiredRole == 'E' ? " AND Role IN ('E', 'A');" : ";")),
            userID).empty();
    }
    static mysqlpp::StoreQueryResult getUserDetails(Database& db, int userID) {
        return db.store(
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
        return db.store(
            "SELECT m.ModelID AS 'Model ID', m.ModelName AS 'Model Name', "
            "CONCAT('RM ', FORMAT(COALESCE(r.HourlyRate, 0.00), 2)) AS 'Rate (RM/hr)', "
            "COALESCE(DATE_FORMAT(r.StartDate, '%Y-%m-%d'), 'N/A') AS 'Effective Date', "
            "(SELECT COUNT(*) FROM BIKE WHERE ModelID = m.ModelID) AS TotalBikes, "
            "COALESCE(r.HourlyRate, 0.00) AS HourlyRate, r.StartDate AS StartDate "
            "FROM MODEL m LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL "
            "ORDER BY m.ModelID ASC;");
    }
    static double getActiveDiscount(Database& db) {
        mysqlpp::StoreQueryResult result = db.store(
            "SELECT DiscountPercent FROM DISCOUNT_HISTORY WHERE EndDate IS NULL ORDER BY StartDate DESC, DiscountID DESC LIMIT 1;");
        return result.empty() ? 0.0 : static_cast<double>(result[0]["DiscountPercent"]);
    }
    static bool updatePricingHistory(Database& db, int modelID, double newValue);
    static mysqlpp::StoreQueryResult getPricingHistory(Database& db, int modelID = 0) {
        return db.store(
            std::string("SELECT ")
            + (modelID > 0 ? "RateID AS 'Rate ID', CONCAT('RM ', FORMAT(HourlyRate, 2)) AS 'Rate (RM/hr)'"
                           : "DiscountID AS 'Discount ID', CONCAT(FORMAT(DiscountPercent, 2), '%') AS 'Discount (%)'")
            + ", COALESCE(DATE_FORMAT(StartDate, '%Y-%m-%d %H:%i:%s'), 'N/A') AS 'Start Date', "
              "COALESCE(DATE_FORMAT(EndDate, '%Y-%m-%d %H:%i:%s'), 'Active Now') AS 'End Date' FROM "
            + (modelID > 0 ? ("RATE_HISTORY WHERE ModelID = " + std::to_string(modelID) + " ORDER BY StartDate DESC, RateID DESC;")
                           : "DISCOUNT_HISTORY ORDER BY StartDate DESC, DiscountID DESC;"));
    }

    // Bike fleet & location queries
    static BikeDashboardStats getBikeDashboardStats(Database& db, bool includeUsers, int userID,
                                                    bool includeRepair, bool includeLocations, bool includeRental);
    static mysqlpp::StoreQueryResult getStationsWithCounts(Database& db) {
        return db.store(R"(
            SELECT LocationID AS 'Location ID', LocationName AS 'Location Name',
                   Available, ParkedBikes AS 'Parked Bikes', Capacity,
                   GREATEST(0, Capacity - ParkedBikes) AS 'Free Slots', TotalBikes
            FROM (
                SELECT l.LocationID, l.LocationName, l.Capacity,
                       COUNT(b.State = 'A' OR NULL) AS Available,
                       COUNT(b.State NOT IN ('I', 'S', 'X') OR NULL) AS ParkedBikes,
                       COUNT(b.BikeID) AS TotalBikes
                FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID
                GROUP BY l.LocationID, l.LocationName, l.Capacity
            ) s ORDER BY LocationID ASC;)");
    }
    static int addLocation(Database& db, const std::string& locationName, int capacity) {
        return static_cast<int>(db.execute(
            "INSERT INTO LOCATION (LocationName, Capacity) VALUES (%0q, %1);", locationName, capacity).insert_id());
    }
    static int updateLocationCapacity(Database& db, int locationID, int newCapacity);
    static int insertBikes(Database& db, int modelID, int locationID, int quantity);
    static mysqlpp::StoreQueryResult getAllBikes(Database& db, bool includeDisposed);
    static mysqlpp::StoreQueryResult getStationBikes(Database& db, int stationID, bool availableOnly);
    static mysqlpp::StoreQueryResult getBikeDetails(Database& db, int bikeID) {
        return db.store(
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
        return db.store(
            std::string("SELECT l.LocationID AS 'Location ID', l.LocationName AS 'Location Name', ")
            + (forRepair ? "COUNT(b.State = 'D' OR NULL) AS 'Damaged', COUNT(b.State = 'R' OR NULL) AS 'Under Repair'"
                         : "COUNT(b.State = 'L' OR NULL) AS 'Low Battery', COUNT(b.State = 'C' OR NULL) AS 'Charging'")
            + " FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID GROUP BY l.LocationID, l.LocationName ORDER BY "
            + (forRepair ? "(COUNT(b.State = 'D' OR NULL) > 0) DESC, (COUNT(b.State = 'R' OR NULL) > 0) DESC"
                         : "(COUNT(b.State IN ('L', 'C') OR NULL) > 0) DESC")
            + ", l.LocationID ASC;");
    }
    static int batchUpdateBikeState(Database& db, int stationID, char oldState, char newState, int bikeID) {
        return static_cast<int>(db.execute(
            std::string("UPDATE BIKE SET State = %0q WHERE LocationID = %1 AND State = %2q")
            + (bikeID > 0 ? (" AND BikeID = " + std::to_string(bikeID) + ";") : ";"),
            newState, stationID, oldState).rows());
    }

    // Repair queries
    static mysqlpp::StoreQueryResult getActiveRepairForBike(Database& db, int bikeID) {
        return db.store(
            "SELECT r.RepairID, r.UserID, u.Name AS StaffName, u.Username AS StaffUsername, "
            "COALESCE(DATE_FORMAT(r.DateReported, '%%Y-%%m-%%d %%H:%%i'), 'N/A') AS DateReported, "
            "r.Description, r.RepairCost "
            "FROM REPAIR r JOIN USER u ON r.UserID = u.UserID "
            "WHERE r.BikeID = %0 AND r.DateFixed IS NULL "
            "ORDER BY r.DateReported DESC, r.RepairID DESC LIMIT 1;",
            bikeID);
    }
    static bool finishRepair(Database& db, int repairID, int bikeID, bool isComplete = false);

    // Rental & report queries
    static int createRental(Database& db, int userID, int bikeID);
    static int returnBike(Database& db, int rentalID, int bikeID, int dropOffStationID, long long* outElapsedSeconds = nullptr);
    static int markBikeStolen(Database& db, int rentalID, int bikeID, int offenderUserID,
                              bool banUser, bool allowBanPrivileged, long long minSeconds);
    static mysqlpp::StoreQueryResult getRentalHistory(Database& db, int userID);
    static mysqlpp::StoreQueryResult getRentalDetails(Database& db, int targetID, bool byUser = false);
    static UserRentalSummary getUserRentalSummary(Database& db, int userID);
    static ReportData generateReport(Database& db, ReportPeriod period);
};

#endif // QUERY_H
