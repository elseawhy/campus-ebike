#ifndef QUERY_H
#define QUERY_H

#include "Database.h"
#include <string>

enum class ReportPeriod {
    ALL_TIME = 1,
    TODAY = 2,
    PAST_7_DAYS = 3,
    PAST_30_DAYS = 4
};

struct ModelTripStat {
    std::string modelName;
    int trips = 0;
    double revenue = 0.0;
};

struct UserRoleCounts {
    int totalUsers = 0;
    int studentCount = 0;
    int nonStudentCount = 0;
    int staffCount = 0;
    int adminCount = 0;
};

struct BikeDashboardStats {
    int totalBikes = 0;
    int availableCount = 0;
    int inUseCount = 0;
    int lowBatteryCount = 0;
    int chargingCount = 0;
    int damagedCount = 0;
    int repairCount = 0;
    int stolenCount = 0;
    int totalLocations = 0;
    int totalCapacity = 0;
    int activeUsers = 0;
};

struct ReportData {
    std::string periodLabel = "All-Time";

    // Financial
    double grossRevenue = 0.0;
    int completedTrips = 0;
    int totalTripMinutes = 0;
    double repairCosts = 0.0;
    int completedRepairs = 0;
    int ongoingRepairs = 0;
    double netProfit = 0.0;

    // Fleet, Popular Models & User Demographics
    int activeRentals = 0;
    BikeDashboardStats fleet;
    ModelTripStat popularModels[5];
    int popularModelCount = 0;
    UserRoleCounts users;
};

struct UserRentalSummary {
    int totalCompletedRides = 0;
    bool hasLastRide = false;
    int lastBikeID = 0;
    std::string lastModelName;
    int lastMinutes = 0;
    double lastFee = 0.0;
};

class Query {
public:
    // --- User Queries (implemented in UserQuery.cpp) ---
    static mysqlpp::StoreQueryResult authenticate(Database& db, const std::string& username, const std::string& password);
    static mysqlpp::StoreQueryResult getAllUsers(Database& db);
    static mysqlpp::StoreQueryResult getUserDetails(Database& db, int userID, bool includeDependencies = false);
    static bool usernameExists(Database& db, const std::string& username, int excludeUserID = 0);
    static bool emailExists(Database& db, const std::string& email, int excludeUserID = 0);
    static void createUser(Database& db, const std::string& name, const std::string& email, const std::string& username, const std::string& phone, const std::string& password, char role);
    static void updateUserField(Database& db, int userID, const std::string& column, const std::string& value);
    static bool verifyPassword(Database& db, int userID, const std::string& password);
    static void deleteUser(Database& db, int userID, const std::string& reason);
    static mysqlpp::StoreQueryResult getDeletedUsers(Database& db);
    static UserRoleCounts getUserRoleCounts(Database& db);

    // --- Model & Pricing Queries (implemented in ModelQuery.cpp) ---
    static mysqlpp::StoreQueryResult getAllModelsWithRates(Database& db);
    static mysqlpp::StoreQueryResult getModelDetails(Database& db, int modelID);
    static bool modelExists(Database& db, const std::string& modelName);
    static int addModelWithRate(Database& db, const std::string& modelName, double hourlyRate);
    static void updateModelName(Database& db, int modelID, const std::string& newName);
    static void updateHourlyRate(Database& db, int modelID, double newRate);
    static mysqlpp::StoreQueryResult getRateHistory(Database& db, int modelID);
    static long long countBikesUsingModel(Database& db, int modelID);
    static void deleteModel(Database& db, int modelID);

    // --- Bike Fleet & Location Queries (implemented in BikeQuery.cpp) ---
    static BikeDashboardStats getBikeDashboardStats(Database& db, bool includeUsers = false);
    static void getRiderFleetSummary(Database& db, int& availableBikes, int& totalLocations);
    static mysqlpp::StoreQueryResult getStationsWithCounts(Database& db, int locationID = 0);
    static bool locationExists(Database& db, const std::string& locationName);
    static int addLocation(Database& db, const std::string& locationName, int capacity);
    static void updateLocationName(Database& db, int locationID, const std::string& newName);
    static void updateLocationCapacity(Database& db, int locationID, int newCapacity);
    static mysqlpp::StoreQueryResult getBikesAtLocation(Database& db, int locationID);
    static void deleteLocation(Database& db, int locationID);
    static int insertBikes(Database& db, int modelID, int locationID, int quantity);
    static mysqlpp::StoreQueryResult getBikes(Database& db, int stationID = 0, char stateFilter = '\0');
    static mysqlpp::StoreQueryResult getBikeDetails(Database& db, int bikeID);
    static void updateBikeLocation(Database& db, int bikeID, int newLocationID);
    static void updateBikeState(Database& db, int bikeID, char newState);
    static void deleteBike(Database& db, int bikeID, const std::string& reason);
    static mysqlpp::StoreQueryResult getDeletedBikes(Database& db);
    static mysqlpp::StoreQueryResult getStolenBikes(Database& db);
    static void recoverBike(Database& db, int bikeID, int locationID, char newState);
    static void getStationBatteryCounts(Database& db, int stationID, long long& lowBattery, long long& charging);
    static int batchUpdateBikeState(Database& db, int stationID, char oldState, char newState, int bikeID = 0);

    // --- Repair Queries (implemented in RepairQuery.cpp) ---
    static mysqlpp::StoreQueryResult getActiveRepairForStaff(Database& db, int staffID);
    static void updateRepairCost(Database& db, int repairID, double cost);
    static void completeRepair(Database& db, int repairID, int bikeID);
    static mysqlpp::StoreQueryResult getDamagedBikesByStation(Database& db, int stationID);
    static void assignExistingRepair(Database& db, int repairID, int staffID, int bikeID);
    static void createNewRepair(Database& db, int staffID, int bikeID, const std::string& description);

    // --- Rental Queries (implemented in RentalQuery.cpp) ---
    static mysqlpp::StoreQueryResult getActiveRentalForUser(Database& db, int userID);
    static long long getRentalElapsedSeconds(Database& db, int rentalID);
    static int createRental(Database& db, int userID, int bikeID);
    static void returnBike(Database& db, int rentalID, int bikeID, int dropOffStationID);
    static void markBikeStolen(Database& db, int rentalID, int bikeID, int offenderUserID, bool banUser);
    static void getRentalCounts(Database& db, int& activeCount, int& completedCount);
    static mysqlpp::StoreQueryResult getRentalHistory(Database& db, int userID = 0, int statusFilter = 0);
    static UserRentalSummary getUserRentalSummary(Database& db, int userID, char role);
    static std::string billableMinutesSql(const std::string& endTimeSql);
    static std::string effectiveRateSql();

    // --- Report & Analytics Queries (implemented in ReportQuery.cpp) ---
    static ReportData generateReport(Database& db, ReportPeriod period);

private:
    static bool recordExists(Database& db,
                             const std::string& table,
                             const std::string& column,
                             const std::string& value,
                             const std::string& idColumn = "",
                             int excludeID = 0);
};

#endif // QUERY_H
