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
    double grossRevenue = 0.0;
    int completedTrips = 0;
    int totalTripMinutes = 0;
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
};

class Query {
public:
    // Generic single-table helpers
    static bool recordExists(Database& db, const char* table, const char* column,
                             const std::string& value, int excludeID = 0);

    template <typename ValueType>
    static void updateField(Database& db, const char* table, int id,
                            const char* column, const ValueType& value) {
        db.execute(std::string("UPDATE ") + table + " SET " + column + " = %0q WHERE " + table + "ID = %1;", value, id);
    }

    static void deleteByID(Database& db, const char* table, int id) {
        db.execute(std::string("DELETE FROM ") + table + " WHERE " + table + "ID = %0;", id);
    }

    // User queries
    static mysqlpp::StoreQueryResult authenticate(Database& db, const std::string& username, const std::string& password);
    static mysqlpp::StoreQueryResult getAllUsers(Database& db);
    static mysqlpp::StoreQueryResult getUserDetails(Database& db, int userID, bool includeDependencies);
    static void createUser(Database& db, const std::string& name, const std::string& email,
                           const std::string& username, const std::string& phone,
                           const std::string& password, char role);
    static void updateUserPassword(Database& db, int userID, const std::string& password);
    static bool verifyPassword(Database& db, int userID, const std::string& password);
    static void deleteUser(Database& db, int userID, const std::string& reason) {
        db.execute("UPDATE USER SET DeletionReason = %0q, DeletionDate = NOW() WHERE UserID = %1 AND DeletionDate IS NULL;",
                   reason, userID);
    }

    // Model & pricing queries
    static mysqlpp::StoreQueryResult getModelsWithRates(Database& db);
    static int addModelWithRate(Database& db, const std::string& modelName, double hourlyRate);
    static void updateHourlyRate(Database& db, int modelID, double newRate);
    static mysqlpp::StoreQueryResult getRateHistory(Database& db, int modelID);

    // Bike fleet & location queries
    static BikeDashboardStats getBikeDashboardStats(Database& db, bool includeUsers = false,
                                                    int userID = 0, bool includeRepair = true);
    static mysqlpp::StoreQueryResult getStationsWithCounts(Database& db);
    static int addLocation(Database& db, const std::string& locationName, int capacity) {
        return static_cast<int>(db.execute(
            "INSERT INTO LOCATION (LocationName, Capacity) VALUES (%0q, %1);", locationName, capacity).insert_id());
    }
    static int insertBikes(Database& db, int modelID, int locationID, int quantity);
    static mysqlpp::StoreQueryResult getAllBikes(Database& db, bool includeDisposed);
    static mysqlpp::StoreQueryResult getStationBikes(Database& db, int stationID, bool availableOnly);
    static mysqlpp::StoreQueryResult getBikeDetails(Database& db, int bikeID);
    static void updateBikeState(Database& db, int bikeID, char newState);
    static bool deleteBike(Database& db, int bikeID, const std::string& reason) {
        return db.execute(
            "UPDATE BIKE SET State = 'X', DeletionReason = %0q, DeletionDate = NOW() "
            "WHERE BikeID = %1 AND State NOT IN ('I', 'R', 'X');",
            reason, bikeID).rows() > 0;
    }
    static void recoverBike(Database& db, int bikeID, int locationID, char newState) {
        db.execute("UPDATE BIKE SET State = %0q, LocationID = %1, DeletionReason = NULL, DeletionDate = NULL WHERE BikeID = %2;",
                   newState, locationID, bikeID);
    }
    static mysqlpp::StoreQueryResult getChargingStations(Database& db);
    static mysqlpp::StoreQueryResult getStationChargingBikes(Database& db, int stationID);
    static int batchUpdateBikeState(Database& db, int stationID, char oldState, char newState, int bikeID);

    // Repair queries
    static mysqlpp::StoreQueryResult getActiveRepairForStaff(Database& db, int staffID);
    static void completeRepair(Database& db, int repairID, int bikeID);
    static mysqlpp::StoreQueryResult getDamagedBikesByStation(Database& db, int stationID);
    static bool startRepair(Database& db, int staffID, int bikeID, int existingRepairID, const std::string& description);

    // Rental & report queries
    static mysqlpp::StoreQueryResult getActiveRentalForUser(Database& db, int userID);
    static int createRental(Database& db, int userID, int bikeID);
    static bool returnBike(Database& db, int rentalID, int bikeID, int dropOffStationID, long long* outElapsedSeconds = nullptr);
    static bool markBikeStolen(Database& db, int rentalID, int bikeID, int offenderUserID, bool banUser, long long minSeconds);
    static mysqlpp::StoreQueryResult getRentalHistory(Database& db, int userID);
    static UserRentalSummary getUserRentalSummary(Database& db, int userID);
    static ReportData generateReport(Database& db, ReportPeriod period);
};

#endif // QUERY_H
