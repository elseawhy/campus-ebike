#ifndef QUERY_H
#define QUERY_H

#include "Database.h"
#include <string>

enum class ReportPeriod { ALL_TIME = 1, TODAY, PAST_7_DAYS, PAST_30_DAYS };

struct BikeDashboardStats {
    int totalBikes = 0;
    int availableCount = 0;
    int inUseCount = 0;
    int lowBatteryCount = 0;
    int chargingCount = 0;
    int damagedCount = 0;
    int repairCount = 0;
    int stolenCount = 0;
    int disposedCount = 0;
    int totalLocations = 0;
    int totalCapacity = 0;
    int activeUsers = 0;
    int studentCount = 0;
    int nonStudentCount = 0;
    int staffCount = 0;
    int adminCount = 0;
    int activeRentalBikeID = 0;
    int activeRepairBikeID = 0;
    std::string activeRepairModel;
};

struct ReportData {
    struct ModelTripStat {
        std::string modelName;
        int trips = 0;
        double revenue = 0.0;
    };

    std::string periodLabel = "All-Time";
    std::string generatedAt = "N/A";
    double grossRevenue = 0.0;
    int completedTrips = 0;
    long long totalTripMinutes = 0;
    double repairCosts = 0.0;
    int completedRepairs = 0;
    int ongoingRepairs = 0;
    double netProfit = 0.0;
    ModelTripStat popularModels[5];
    int popularModelCount = 0;
};

struct UserRentalSummary {
    int totalCompletedRides = 0;
    int availableBikes = 0;
    int totalLocations = 0;
    bool hasLastRide = false;
    int lastBikeID = 0;
    std::string lastModelName;
    long long lastElapsedSeconds = 0;
    double lastHourlyRate = 0.0;
    double lastDiscountPercent = 0.0;
};

class Query {
public:
    // Generic single-table helpers
    static bool recordExists(Database& db, const char* table, const char* column,
                             const std::string& value, int excludeID = 0) {
        std::string sql = std::string("SELECT 1 FROM ") + table + " WHERE " + column + " = %0q";
        if (excludeID > 0) sql += std::string(" AND ") + table + "ID != " + std::to_string(excludeID);
        return !db.store(sql + " LIMIT 1;", value).empty();
    }

    static bool updateField(Database& db, const char* table, int id,
                            const char* column, const std::string& value) {
        return db.execute(std::string("UPDATE ") + table + " SET " + column + " = %0q WHERE " + table + "ID = %1;", value, id).rows() > 0;
    }

    static bool deleteCatalogEntity(Database& db, const char* table, int entityID) {
        return db.execute(
            std::string("DELETE FROM ") + table + " WHERE " + table + "ID = %0 "
            "AND NOT EXISTS (SELECT 1 FROM BIKE WHERE " + table + "ID = %0);",
            entityID).rows() > 0;
    }

    // User queries
    static mysqlpp::StoreQueryResult authenticate(Database& db, const std::string& username, const std::string& password);
    static mysqlpp::StoreQueryResult getSessionUser(Database& db, int userID) {
        return db.store(
            "SELECT Name, Role, DATE_FORMAT(DeletionDate, '%%Y-%%m-%%d %%H:%%i') AS DeletionDate, "
            "COALESCE(DeletionReason, 'No reason provided') AS DeletionReason "
            "FROM USER WHERE UserID = %0;",
            userID);
    }
    static bool isSessionValid(Database& db, int userID, char requiredRole = '\0');
    static mysqlpp::StoreQueryResult getAllUsers(Database& db) {
        return db.store(
            "SELECT u.UserID AS 'User ID', "
            "CASE u.Role WHEN 'S' THEN 'Student' WHEN 'N' THEN 'Non-Student' WHEN 'E' THEN 'Staff' WHEN 'A' THEN 'Admin' ELSE u.Role END AS 'Role', "
            "u.Username AS 'Username', u.Name AS 'Full Name', u.Email AS 'Email Address', "
            "CASE WHEN u.DeletionDate IS NULL THEN 'Active' ELSE 'Deleted' END AS 'Status', "
            "(u.DeletionDate IS NOT NULL) AS IsDeleted "
            "FROM USER u ORDER BY (u.DeletionDate IS NOT NULL) ASC, u.DeletionDate DESC, u.UserID ASC;");
    }
    static mysqlpp::StoreQueryResult getUserDetails(Database& db, int userID, bool includeDependencies) {
        std::string sql = "SELECT u.UserID, u.Name, u.Email, u.Username, u.PhoneNumber, u.Role, "
                          "(u.DeletionDate IS NOT NULL) AS IsDeleted, "
                          "COALESCE(DATE_FORMAT(u.DeletionDate, '%%Y-%%m-%%d %%H:%%i'), 'N/A') AS DeletionDate, "
                          "COALESCE(u.DeletionReason, 'N/A') AS DeletionReason";
        if (includeDependencies) {
            sql += ", (SELECT COUNT(*) FROM RENTAL WHERE UserID = u.UserID AND EndTime IS NULL) AS ActiveRentals"
                   ", (SELECT COUNT(*) FROM REPAIR WHERE UserID = u.UserID AND DateFixed IS NULL) AS ActiveRepairs";
        }
        return db.store(sql + " FROM USER u WHERE u.UserID = %0;", userID);
    }
    static void createUser(Database& db, const std::string& name, const std::string& email,
                           const std::string& username, const std::string& phone,
                           const std::string& password, char role);
    static bool updateUserPassword(Database& db, int userID, const std::string& password);
    static bool updateUserField(Database& db, int userID, const char* column, const std::string& value) {
        return db.execute(
            std::string("UPDATE USER SET ") + column + " = %0q WHERE UserID = %1 AND DeletionDate IS NULL;",
            value, userID).rows() > 0;
    }
    static bool updateUserRole(Database& db, int userID, char newRole, int& outReleasedRepairs);
    static bool verifyPassword(Database& db, int userID, const std::string& password);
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
    static int addModelWithRate(Database& db, const std::string& modelName, double hourlyRate);
    static bool updateHourlyRate(Database& db, int modelID, double newRate);
    static mysqlpp::StoreQueryResult getRateHistory(Database& db, int modelID) {
        return db.store(
            "SELECT RateID AS 'Rate ID', "
            "CONCAT('RM ', FORMAT(HourlyRate, 2)) AS 'Rate (RM/hr)', "
            "COALESCE(DATE_FORMAT(StartDate, '%%Y-%%m-%%d %%H:%%i:%%s'), 'N/A') AS 'Start Date', "
            "COALESCE(DATE_FORMAT(EndDate, '%%Y-%%m-%%d %%H:%%i:%%s'), 'Active Now') AS 'End Date' "
            "FROM RATE_HISTORY WHERE ModelID = %0 ORDER BY StartDate DESC, RateID DESC;",
            modelID);
    }
    static double getActiveDiscount(Database& db);
    static void updateStudentDiscount(Database& db, double newDiscount);
    static mysqlpp::StoreQueryResult getDiscountHistory(Database& db) {
        return db.store(
            "SELECT DiscountID AS 'Discount ID', "
            "CONCAT(FORMAT(DiscountPercent, 2), '%') AS 'Discount (%)', "
            "COALESCE(DATE_FORMAT(StartDate, '%Y-%m-%d %H:%i:%s'), 'N/A') AS 'Start Date', "
            "COALESCE(DATE_FORMAT(EndDate, '%Y-%m-%d %H:%i:%s'), 'Active Now') AS 'End Date' "
            "FROM DISCOUNT_HISTORY ORDER BY StartDate DESC, DiscountID DESC;");
    }

    // Bike fleet & location queries
    static BikeDashboardStats getBikeDashboardStats(Database& db, bool includeUsers = false,
                                                    int userID = 0, bool includeRepair = true,
                                                    bool includeLocations = true, bool includeRental = true);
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
    static mysqlpp::StoreQueryResult getBikeStolenHistory(Database& db, int bikeID) {
        return db.store(
            "SELECT COALESCE(DATE_FORMAT(r.EndTime, '%%Y-%%m-%%d %%H:%%i'), 'N/A') AS StolenDate, "
            "u.Name AS RiderName, u.Username AS RiderUsername "
            "FROM RENTAL r JOIN USER u ON r.UserID = u.UserID "
            "WHERE r.BikeID = %0 AND r.IsStolen = 1 "
            "ORDER BY r.EndTime DESC, r.RentalID DESC;",
            bikeID);
    }
    static bool updateBikeState(Database& db, int bikeID, char newState) {
        return db.execute(
            std::string("UPDATE BIKE SET State = %0q")
            + (newState == 'S' ? ", DeletionReason = NULL, DeletionDate = NOW()" : "")
            + " WHERE BikeID = %1 AND State NOT IN ('I', 'R', 'S', 'X') "
              "AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %1 AND DateFixed IS NULL);",
            newState, bikeID).rows() > 0;
    }
    static int relocateBike(Database& db, int bikeID, int locationID);
    static bool deleteBike(Database& db, int bikeID, const std::string& reason) {
        return db.execute(
            "UPDATE BIKE SET State = 'X', DeletionReason = %0q, DeletionDate = NOW() "
            "WHERE BikeID = %1 AND State NOT IN ('I', 'R', 'X') "
            "AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %1 AND DateFixed IS NULL);",
            reason, bikeID).rows() > 0;
    }
    static int recoverBike(Database& db, int bikeID, int locationID, char newState);
    static mysqlpp::StoreQueryResult getChargingStations(Database& db) {
        return db.store(
            "SELECT l.LocationID AS 'Location ID', l.LocationName AS 'Location Name', "
            "COUNT(b.State = 'L' OR NULL) AS 'Low Battery', COUNT(b.State = 'C' OR NULL) AS 'Charging' "
            "FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID "
            "GROUP BY l.LocationID, l.LocationName "
            "ORDER BY (COUNT(b.State IN ('L', 'C') OR NULL) > 0) DESC, l.LocationID ASC;");
    }
    static mysqlpp::StoreQueryResult getStationChargingBikes(Database& db, int stationID) {
        return db.store(
            "SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', "
            "CASE b.State WHEN 'L' THEN 'Low Battery -> Plug In' WHEN 'C' THEN 'Charging    -> Unplug' END AS 'Status', "
            "b.State AS RawState "
            "FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
            "WHERE b.LocationID = %0 AND b.State IN ('L', 'C') "
            "ORDER BY CASE b.State WHEN 'L' THEN 0 ELSE 1 END, b.BikeID ASC;",
            stationID);
    }
    static int batchUpdateBikeState(Database& db, int stationID, char oldState, char newState, int bikeID) {
        std::string sql = "UPDATE BIKE SET State = %0q WHERE LocationID = %1 AND State = %2q";
        if (bikeID > 0) sql += " AND BikeID = " + std::to_string(bikeID);
        return static_cast<int>(db.execute(sql + ";", newState, stationID, oldState).rows());
    }

    // Repair queries
    static mysqlpp::StoreQueryResult getActiveRepairForStaff(Database& db, int staffID) {
        return db.store(
            "SELECT r.RepairID, r.BikeID, m.ModelName, l.LocationName, b.State, "
            "r.DateReported, r.Description, r.RepairCost "
            "FROM REPAIR r JOIN BIKE b ON r.BikeID = b.BikeID "
            "JOIN MODEL m ON b.ModelID = m.ModelID "
            "JOIN LOCATION l ON b.LocationID = l.LocationID "
            "WHERE r.UserID = %0 AND r.DateFixed IS NULL "
            "ORDER BY r.DateReported DESC, r.RepairID DESC LIMIT 1;",
            staffID);
    }
    static mysqlpp::StoreQueryResult getDamagedStations(Database& db) {
        return db.store(
            "SELECT l.LocationID AS 'Location ID', l.LocationName AS 'Location Name', "
            "COUNT(b.State = 'D' OR NULL) AS 'Damaged', COUNT(b.State = 'R' OR NULL) AS 'Under Repair' "
            "FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID "
            "GROUP BY l.LocationID, l.LocationName "
            "ORDER BY (COUNT(b.State = 'D' OR NULL) > 0) DESC, (COUNT(b.State = 'R' OR NULL) > 0) DESC, l.LocationID ASC;");
    }
    static bool updateRepairCost(Database& db, int repairID, double repairCost) {
        return db.execute(
            "UPDATE REPAIR SET RepairCost = %0 WHERE RepairID = %1 AND DateFixed IS NULL;",
            repairCost, repairID).rows() > 0;
    }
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
    static bool cancelRepair(Database& db, int repairID, int bikeID);
    static bool completeRepair(Database& db, int repairID, int bikeID);
    static mysqlpp::StoreQueryResult getDamagedBikesByStation(Database& db, int stationID) {
        return db.store(
            "SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', "
            "COALESCE(r.Description, 'Awaiting inspection') AS 'Reported Issue', "
            "COALESCE(r.RepairID, 0) AS RawRepairID "
            "FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
            "LEFT JOIN REPAIR r ON r.RepairID = (SELECT r2.RepairID FROM REPAIR r2 "
            "WHERE r2.BikeID = b.BikeID AND r2.DateFixed IS NULL "
            "ORDER BY r2.DateReported DESC, r2.RepairID DESC LIMIT 1) "
            "WHERE b.LocationID = %0 AND b.State = 'D' ORDER BY b.BikeID ASC;",
            stationID);
    }
    static int startRepair(Database& db, int staffID, int bikeID, int existingRepairID, const std::string& description);

    // Rental & report queries
    static mysqlpp::StoreQueryResult getActiveRentalForUser(Database& db, int userID);
    static int createRental(Database& db, int userID, int bikeID);
    static int returnBike(Database& db, int rentalID, int bikeID, int dropOffStationID, long long* outElapsedSeconds = nullptr);
    static int markBikeStolen(Database& db, int rentalID, int bikeID, int offenderUserID,
                              bool banUser, bool allowBanPrivileged, long long minSeconds);
    static mysqlpp::StoreQueryResult getRentalHistory(Database& db, int userID);
    static mysqlpp::StoreQueryResult getRentalDetails(Database& db, int rentalID);
    static UserRentalSummary getUserRentalSummary(Database& db, int userID);
    static ReportData generateReport(Database& db, ReportPeriod period);
};

#endif // QUERY_H
