#include "Query.h"
#include "Settings.h"

using namespace std;

// --- Shared SQL Fragments ---

static const char* stateCaseSql =
    "CASE b.State "
    "WHEN 'A' THEN 'Available' WHEN 'I' THEN 'In Use' WHEN 'L' THEN 'Low Battery' "
    "WHEN 'C' THEN 'Charging' WHEN 'D' THEN 'Damaged' WHEN 'R' THEN 'Under Repair' "
    "WHEN 'S' THEN 'Stolen' WHEN 'X' THEN 'Disposed' ELSE b.State END";

static const char* roleCaseSql =
    "CASE u.Role WHEN 'S' THEN 'Student' WHEN 'N' THEN 'Non-Student' WHEN 'E' THEN 'Staff' WHEN 'A' THEN 'Admin' ELSE u.Role END";

static const char* passwordMatchSql =
    "Password = CONCAT(SUBSTRING_INDEX(Password, ':', 1), ':', SHA2(CONCAT(SUBSTRING_INDEX(Password, ':', 1), %1q), 256))";

static string saltedHashSql(const string& placeholder) {
    return "(SELECT CONCAT(salt, ':', SHA2(CONCAT(salt, " + placeholder + "), 256)) FROM (SELECT LOWER(HEX(RANDOM_BYTES(16))) AS salt) t)";
}

static string effectiveRateSql() {
    return "COALESCE("
           "(SELECT rh.HourlyRate FROM RATE_HISTORY rh "
           "WHERE rh.ModelID = b.ModelID AND rh.StartDate <= r.StartTime "
           "ORDER BY rh.StartDate DESC, rh.RateID DESC LIMIT 1), "
           "(SELECT rh.HourlyRate FROM RATE_HISTORY rh "
           "WHERE rh.ModelID = b.ModelID AND rh.EndDate IS NULL LIMIT 1), "
           "0.00)";
}

static string discountFactorSql(const string& roleColumn) {
    return "CASE WHEN " + roleColumn + " = 'S' THEN " + to_string(Settings::applyDiscount(1.0, 'S')) + " ELSE 1.0 END";
}

// --- Generic Helpers ---

bool Query::recordExists(Database& db,
                         const char* table,
                         const char* column,
                         const string& value,
                         const char* idColumn,
                         int excludeID) {
    string sql = string("SELECT 1 FROM ") + table + " WHERE " + column + " = %0q";
    if (excludeID > 0 && idColumn[0] != '\0') {
        sql += string(" AND ") + idColumn + " != " + to_string(excludeID);
    }
    return !db.store(sql + " LIMIT 1;", value).empty();
}

// --- User Queries ---

mysqlpp::StoreQueryResult Query::authenticate(Database& db, const string& username, const string& password) {
    return db.store(
        string("SELECT UserID, Name, Role, DATE_FORMAT(DeletionDate, '%%Y-%%m-%%d %%H:%%i') AS DeletionDate, "
               "DeletionReason FROM USER WHERE Username = %0q AND ") + passwordMatchSql + ";",
        username, password);
}

mysqlpp::StoreQueryResult Query::getAllUsers(Database& db) {
    return db.store(
        string("SELECT u.UserID AS 'User ID', ") + roleCaseSql + " AS 'Role', "
        "u.Username AS 'Username', u.Name AS 'Full Name', u.Email AS 'Email Address', "
        "CASE WHEN u.DeletionDate IS NULL THEN 'Active' ELSE 'Deleted' END AS 'Status', "
        "(u.DeletionDate IS NOT NULL) AS IsDeleted "
        "FROM USER u ORDER BY (u.DeletionDate IS NOT NULL) ASC, u.DeletionDate DESC, u.UserID ASC;");
}

mysqlpp::StoreQueryResult Query::getUserDetails(Database& db, int userID, bool includeDependencies) {
    string sql = "SELECT u.UserID, u.Name, u.Email, u.Username, u.PhoneNumber, u.Role, "
                 "(u.DeletionDate IS NOT NULL) AS IsDeleted, "
                 "COALESCE(DATE_FORMAT(u.DeletionDate, '%Y-%m-%d %H:%i'), 'N/A') AS DeletionDate, "
                 "COALESCE(u.DeletionReason, 'N/A') AS DeletionReason";
    if (includeDependencies) {
        sql += ", (SELECT COUNT(*) FROM RENTAL WHERE UserID = u.UserID AND EndTime IS NULL) AS ActiveRentals"
               ", (SELECT COUNT(*) FROM REPAIR WHERE UserID = u.UserID AND DateFixed IS NULL) AS ActiveRepairs";
    }
    return db.store(sql + " FROM USER u WHERE u.UserID = " + to_string(userID) + ";");
}

void Query::createUser(Database& db, const string& name, const string& email, const string& username, const string& phone, const string& password, char role) {
    db.execute(
        "INSERT INTO USER (Name, Email, Username, PhoneNumber, Password, Role) "
        "VALUES (%0q, %1q, %2q, %3q, " + saltedHashSql("%4q") + ", %5q);",
        name, email, username, phone, password, role);
}

void Query::updateUserField(Database& db, int userID, const string& column, const string& value) {
    db.execute(
        "UPDATE USER SET " + column + " = " + (column == "Password" ? saltedHashSql("%0q") : "%0q") + " WHERE UserID = %1;",
        value, userID);
}

bool Query::verifyPassword(Database& db, int userID, const string& password) {
    return !db.store(string("SELECT UserID FROM USER WHERE UserID = %0 AND ") + passwordMatchSql + ";", userID, password).empty();
}

void Query::deleteUser(Database& db, int userID, const string& reason) {
    db.execute("UPDATE USER SET DeletionReason = %0q, DeletionDate = NOW() WHERE UserID = %1 AND DeletionDate IS NULL;", reason, userID);
}

// --- Model & Pricing Queries ---

mysqlpp::StoreQueryResult Query::getModelsWithRates(Database& db, int modelID) {
    string whereClause = modelID > 0 ? ("WHERE m.ModelID = " + to_string(modelID) + " ") : "";
    return db.store(
        "SELECT m.ModelID AS 'Model ID', m.ModelName AS 'Model Name', "
        "CONCAT('RM ', FORMAT(COALESCE(r.HourlyRate, 0.00), 2)) AS 'Rate (RM/hr)', "
        "COALESCE(DATE_FORMAT(r.StartDate, '%Y-%m-%d'), 'N/A') AS 'Effective Date', "
        "(SELECT COUNT(*) FROM BIKE WHERE ModelID = m.ModelID) AS TotalBikes, "
        "COALESCE(r.HourlyRate, 0.00) AS HourlyRate, r.StartDate AS StartDate "
        "FROM MODEL m LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL "
        + whereClause + "ORDER BY m.ModelID ASC;");
}

int Query::addModelWithRate(Database& db, const string& modelName, double hourlyRate) {
    mysqlpp::Transaction transaction(db.getConnection());
    int newModelID = static_cast<int>(db.execute("INSERT INTO MODEL (ModelName) VALUES (%0q);", modelName).insert_id());
    db.execute("INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) VALUES (%0, %1, NOW(), NULL);", newModelID, hourlyRate);
    transaction.commit();
    return newModelID;
}

void Query::updateHourlyRate(Database& db, int modelID, double newRate) {
    mysqlpp::Transaction transaction(db.getConnection());
    db.execute("UPDATE RATE_HISTORY SET EndDate = NOW() WHERE ModelID = %0 AND EndDate IS NULL;", modelID);
    db.execute("INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) VALUES (%0, %1, NOW(), NULL);", modelID, newRate);
    transaction.commit();
}

mysqlpp::StoreQueryResult Query::getRateHistory(Database& db, int modelID) {
    return db.store(
        "SELECT RateID AS 'Rate ID', "
        "CONCAT('RM ', FORMAT(HourlyRate, 2)) AS 'Rate (RM/hr)', "
        "COALESCE(DATE_FORMAT(StartDate, '%Y-%m-%d %H:%i:%s'), 'N/A') AS 'Start Date', "
        "COALESCE(DATE_FORMAT(EndDate, '%Y-%m-%d %H:%i:%s'), 'Active Now') AS 'End Date' "
        "FROM RATE_HISTORY WHERE ModelID = " + to_string(modelID) + " ORDER BY StartDate DESC;");
}

// --- Bike Fleet & Location Queries ---

BikeDashboardStats Query::getBikeDashboardStats(Database& db, bool includeUsers, int staffID) {
    BikeDashboardStats stats;
    try {
        string sql = string("SELECT b.*, l.*")
                   + (includeUsers ? ", u.*" : "")
                   + (staffID > 0 ? ", rep.activeRepairBikeID, rep.activeRepairModel" : "")
                   + R"( FROM (
                SELECT
                    COUNT(CASE WHEN State NOT IN ('S', 'X') THEN 1 END) AS totalBikes,
                    COUNT(CASE WHEN State = 'A' THEN 1 END) AS availableCount,
                    COUNT(CASE WHEN State = 'I' THEN 1 END) AS inUseCount,
                    COUNT(CASE WHEN State = 'L' THEN 1 END) AS lowBattery,
                    COUNT(CASE WHEN State = 'C' THEN 1 END) AS charging,
                    COUNT(CASE WHEN State = 'D' THEN 1 END) AS damagedCount,
                    COUNT(CASE WHEN State = 'R' THEN 1 END) AS repairCount,
                    COUNT(CASE WHEN State = 'S' THEN 1 END) AS stolenCount,
                    COUNT(CASE WHEN State = 'X' THEN 1 END) AS disposedCount
                FROM BIKE
            ) b CROSS JOIN (
                SELECT COUNT(*) AS totalLocations, COALESCE(SUM(Capacity), 0) AS totalCapacity
                FROM LOCATION
            ) l)";
        if (includeUsers) {
            sql += " CROSS JOIN ("
                   "SELECT COUNT(*) AS activeUsers, "
                   "COUNT(CASE WHEN Role = 'S' THEN 1 END) AS studentCount, "
                   "COUNT(CASE WHEN Role = 'N' THEN 1 END) AS nonStudentCount, "
                   "COUNT(CASE WHEN Role = 'E' THEN 1 END) AS staffCount, "
                   "COUNT(CASE WHEN Role = 'A' THEN 1 END) AS adminCount "
                   "FROM USER WHERE DeletionDate IS NULL) u";
        }
        if (staffID > 0) {
            sql += " LEFT JOIN ("
                   "SELECT r.BikeID AS activeRepairBikeID, m.ModelName AS activeRepairModel "
                   "FROM REPAIR r JOIN BIKE bk ON r.BikeID = bk.BikeID JOIN MODEL m ON bk.ModelID = m.ModelID "
                   "WHERE r.UserID = " + to_string(staffID) + " AND r.DateFixed IS NULL LIMIT 1) rep ON 1 = 1";
        }

        mysqlpp::StoreQueryResult result = db.store(sql + ";");
        if (!result.empty()) {
            const mysqlpp::Row& row = result[0];
            stats.totalBikes      = static_cast<int>(row["totalBikes"]);
            stats.availableCount  = static_cast<int>(row["availableCount"]);
            stats.inUseCount      = static_cast<int>(row["inUseCount"]);
            stats.lowBatteryCount = static_cast<int>(row["lowBattery"]);
            stats.chargingCount   = static_cast<int>(row["charging"]);
            stats.damagedCount    = static_cast<int>(row["damagedCount"]);
            stats.repairCount     = static_cast<int>(row["repairCount"]);
            stats.stolenCount     = static_cast<int>(row["stolenCount"]);
            stats.disposedCount   = static_cast<int>(row["disposedCount"]);
            stats.totalLocations  = static_cast<int>(row["totalLocations"]);
            stats.totalCapacity   = static_cast<int>(row["totalCapacity"]);
            if (includeUsers) {
                stats.activeUsers     = static_cast<int>(row["activeUsers"]);
                stats.studentCount    = static_cast<int>(row["studentCount"]);
                stats.nonStudentCount = static_cast<int>(row["nonStudentCount"]);
                stats.staffCount      = static_cast<int>(row["staffCount"]);
                stats.adminCount      = static_cast<int>(row["adminCount"]);
            }
            if (staffID > 0 && !row["activeRepairBikeID"].is_null()) {
                stats.activeRepairBikeID = static_cast<int>(row["activeRepairBikeID"]);
                stats.activeRepairModel  = string(row["activeRepairModel"]);
            }
        }
    } catch (const mysqlpp::Exception&) {}
    return stats;
}

mysqlpp::StoreQueryResult Query::getStationsWithCounts(Database& db, int locationID) {
    string whereClause = locationID > 0 ? ("WHERE l.LocationID = " + to_string(locationID)) : "";
    return db.store(R"(
        SELECT l.LocationID AS 'Location ID',
               l.LocationName AS 'Location Name',
               COUNT(CASE WHEN b.State = 'A' THEN 1 END) AS 'Available',
               COUNT(CASE WHEN b.State NOT IN ('I', 'S', 'X') THEN 1 END) AS 'Parked Bikes',
               l.Capacity AS 'Capacity',
               GREATEST(0, l.Capacity - COUNT(CASE WHEN b.State NOT IN ('I', 'S', 'X') THEN 1 END)) AS 'Free Slots',
               COUNT(b.BikeID) AS TotalBikes
        FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID )"
        + whereClause +
        " GROUP BY l.LocationID, l.LocationName, l.Capacity ORDER BY l.LocationID ASC;");
}

int Query::addLocation(Database& db, const string& locationName, int capacity) {
    return static_cast<int>(db.execute("INSERT INTO LOCATION (LocationName, Capacity) VALUES (%0q, %1);", locationName, capacity).insert_id());
}

mysqlpp::StoreQueryResult Query::getBikesAtLocation(Database& db, int locationID) {
    return db.store(
        string("SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', ") + stateCaseSql + " AS 'State' "
        "FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
        "WHERE b.LocationID = %0 AND b.State NOT IN ('I', 'S', 'X') ORDER BY b.BikeID ASC;",
        locationID);
}

int Query::insertBikes(Database& db, int modelID, int locationID, int quantity) {
    string row = "(" + to_string(modelID) + ", " + to_string(locationID) + ", 'A')";
    string sql = "INSERT INTO BIKE (ModelID, LocationID, State) VALUES ";
    sql.reserve(sql.length() + static_cast<size_t>(quantity) * (row.length() + 2) + 2);
    for (int i = 0; i < quantity; ++i) {
        if (i > 0) sql += ", ";
        sql += row;
    }
    return static_cast<int>(db.execute(sql + ";").insert_id());
}

mysqlpp::StoreQueryResult Query::getBikes(Database& db, int stationID, char stateFilter, bool includeRate, bool includeDisposed) {
    if (stationID > 0) {
        string sql = "SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name'";
        if (includeRate) {
            sql += ", CONCAT('RM ', FORMAT(COALESCE(r.HourlyRate, 0.00), 2)) AS 'Rate (RM/hr)', "
                   "COALESCE(r.HourlyRate, 0.00) AS RawHourlyRate";
        }
        sql += " FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID ";
        if (includeRate) {
            sql += "LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL ";
        }
        return db.store(sql + "WHERE b.LocationID = %0 AND b.State = %1q ORDER BY b.BikeID ASC;", stationID, stateFilter);
    }

    string sql = string("SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', "
                        "l.LocationName AS 'Current Location', ") + stateCaseSql + " AS 'State', b.State AS RawState "
                 "FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
                 "JOIN LOCATION l ON b.LocationID = l.LocationID ";
    if (!includeDisposed) sql += "WHERE b.State != 'X' ";
    return db.store(sql + "ORDER BY CASE WHEN b.State = 'X' THEN 2 WHEN b.State = 'S' THEN 1 ELSE 0 END, b.BikeID ASC;");
}

mysqlpp::StoreQueryResult Query::getBikeDetails(Database& db, int bikeID) {
    return db.store(
        "SELECT m.ModelName, b.LocationID, l.LocationName, b.State, "
        "COALESCE(DATE_FORMAT(b.DeletionDate, '%Y-%m-%d %H:%i'), 'N/A') AS DeletionDate, "
        "COALESCE(b.DeletionReason, 'N/A') AS DeletionReason, "
        "COALESCE((SELECT u.Name FROM RENTAL r JOIN USER u ON r.UserID = u.UserID "
        "WHERE r.BikeID = b.BikeID ORDER BY r.StartTime DESC, r.RentalID DESC LIMIT 1), 'N/A') AS LastUser "
        "FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
        "JOIN LOCATION l ON b.LocationID = l.LocationID WHERE b.BikeID = " + to_string(bikeID) + ";");
}

void Query::updateBikeState(Database& db, int bikeID, char newState) {
    if (newState == 'S') {
        db.execute("UPDATE BIKE SET State = 'S', DeletionReason = NULL, DeletionDate = NOW() WHERE BikeID = %0;", bikeID);
    } else {
        db.execute("UPDATE BIKE SET State = %0q WHERE BikeID = %1;", newState, bikeID);
    }
}

void Query::deleteBike(Database& db, int bikeID, const string& reason) {
    db.execute("UPDATE BIKE SET State = 'X', DeletionReason = %0q, DeletionDate = NOW() WHERE BikeID = %1;", reason, bikeID);
}

void Query::recoverBike(Database& db, int bikeID, int locationID, char newState) {
    db.execute("UPDATE BIKE SET State = %0q, LocationID = %1, DeletionReason = NULL, DeletionDate = NULL WHERE BikeID = %2;",
               newState, locationID, bikeID);
}

void Query::getStationBatteryCounts(Database& db, int stationID, long long& lowBattery, long long& charging) {
    mysqlpp::StoreQueryResult result = db.store(
        "SELECT COUNT(CASE WHEN State = 'L' THEN 1 END) AS lowBattery, "
        "COUNT(CASE WHEN State = 'C' THEN 1 END) AS charging "
        "FROM BIKE WHERE LocationID = %0;",
        stationID);
    if (!result.empty()) {
        lowBattery = static_cast<long long>(result[0]["lowBattery"]);
        charging = static_cast<long long>(result[0]["charging"]);
    }
}

int Query::batchUpdateBikeState(Database& db, int stationID, char oldState, char newState, int bikeID) {
    string sql = "UPDATE BIKE SET State = %0q WHERE LocationID = %1 AND State = %2q";
    if (bikeID > 0) sql += " AND BikeID = " + to_string(bikeID);
    return static_cast<int>(db.execute(sql + ";", newState, stationID, oldState).rows());
}

// --- Repair Queries ---

mysqlpp::StoreQueryResult Query::getActiveRepairForStaff(Database& db, int staffID) {
    return db.store(
        "SELECT r.RepairID, r.BikeID, m.ModelName, l.LocationName, b.State, "
        "r.DateReported, r.Description, r.RepairCost "
        "FROM REPAIR r JOIN BIKE b ON r.BikeID = b.BikeID "
        "JOIN MODEL m ON b.ModelID = m.ModelID "
        "JOIN LOCATION l ON b.LocationID = l.LocationID "
        "WHERE r.UserID = %0 AND r.DateFixed IS NULL LIMIT 1;",
        staffID);
}

void Query::completeRepair(Database& db, int repairID, int bikeID) {
    mysqlpp::Transaction transaction(db.getConnection());
    db.execute("UPDATE REPAIR SET DateFixed = NOW() WHERE RepairID = %0;", repairID);
    db.execute("UPDATE BIKE SET State = 'A' WHERE BikeID = %0;", bikeID);
    transaction.commit();
}

mysqlpp::StoreQueryResult Query::getDamagedBikesByStation(Database& db, int stationID) {
    return db.store(
        "SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', "
        "COALESCE(r.Description, 'Awaiting inspection') AS 'Reported Issue', "
        "COALESCE(r.RepairID, 0) AS RawRepairID "
        "FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
        "LEFT JOIN REPAIR r ON b.BikeID = r.BikeID AND r.DateFixed IS NULL "
        "WHERE b.LocationID = %0 AND b.State = 'D' ORDER BY b.BikeID ASC;",
        stationID);
}

void Query::startRepair(Database& db, int staffID, int bikeID, int existingRepairID, const string& description) {
    mysqlpp::Transaction transaction(db.getConnection());
    if (existingRepairID > 0) {
        db.execute("UPDATE REPAIR SET UserID = %0 WHERE RepairID = %1;", staffID, existingRepairID);
    } else {
        db.execute(
            "INSERT INTO REPAIR (UserID, BikeID, Description, DateReported) VALUES (%0, %1, %2q, NOW());",
            staffID, bikeID, description.empty() ? "Damaged bike undergoing maintenance." : description);
    }
    db.execute("UPDATE BIKE SET State = 'R' WHERE BikeID = %0;", bikeID);
    transaction.commit();
}

// --- Rental & Report Queries ---

mysqlpp::StoreQueryResult Query::getActiveRentalForUser(Database& db, int userID) {
    return db.store(
        "SELECT r.RentalID, r.BikeID, r.StartTime, "
        "TIMESTAMPDIFF(SECOND, r.StartTime, NOW()) AS ElapsedSeconds, "
        "m.ModelName, l.LocationName, " + effectiveRateSql() + " AS HourlyRate "
        "FROM RENTAL r JOIN BIKE b ON r.BikeID = b.BikeID "
        "JOIN MODEL m ON b.ModelID = m.ModelID "
        "JOIN LOCATION l ON b.LocationID = l.LocationID "
        "WHERE r.UserID = %0 AND r.EndTime IS NULL LIMIT 1;",
        userID);
}

long long Query::getRentalElapsedSeconds(Database& db, int rentalID) {
    mysqlpp::StoreQueryResult result = db.store(
        "SELECT TIMESTAMPDIFF(SECOND, StartTime, NOW()) AS ElapsedSeconds FROM RENTAL WHERE RentalID = %0 LIMIT 1;",
        rentalID);
    return !result.empty() ? static_cast<long long>(result[0]["ElapsedSeconds"]) : -1;
}

int Query::createRental(Database& db, int userID, int bikeID) {
    mysqlpp::Transaction transaction(db.getConnection());
    int newRentalID = static_cast<int>(db.execute(
        "INSERT INTO RENTAL (UserID, BikeID, StartTime) VALUES (%0, %1, NOW());", userID, bikeID).insert_id());
    db.execute("UPDATE BIKE SET State = 'I' WHERE BikeID = %0;", bikeID);
    transaction.commit();
    return newRentalID;
}

void Query::returnBike(Database& db, int rentalID, int bikeID, int dropOffStationID) {
    mysqlpp::Transaction transaction(db.getConnection());
    db.execute("UPDATE RENTAL SET EndTime = NOW() WHERE RentalID = %0;", rentalID);
    db.execute("UPDATE BIKE SET LocationID = %0, State = 'L' WHERE BikeID = %1;", dropOffStationID, bikeID);
    transaction.commit();
}

void Query::markBikeStolen(Database& db, int rentalID, int bikeID, int offenderUserID, bool banUser) {
    mysqlpp::Transaction transaction(db.getConnection());
    db.execute("UPDATE RENTAL SET EndTime = NOW() WHERE RentalID = %0;", rentalID);
    updateBikeState(db, bikeID, 'S');
    if (banUser) {
        deleteUser(db, offenderUserID,
            "Banned for stealing Bike #" + to_string(bikeID) + " (Rental #" + to_string(rentalID) + ")");
    }
    transaction.commit();
}

mysqlpp::StoreQueryResult Query::getRentalHistory(Database& db, int userID) {
    const string billableSql = "GREATEST(1, (t.ElapsedSeconds + 59) DIV 60)";
    string innerSql =
        "SELECT r.RentalID, r.UserID, r.BikeID, r.StartTime, r.EndTime, "
        "u.Name AS RiderName, u.Username AS RiderUsername, u.Role AS RiderRole, m.ModelName, "
        + string(userID <= 0 ? "l.LocationName AS CurrentLocation, " : "")
        + "TIMESTAMPDIFF(SECOND, r.StartTime, COALESCE(r.EndTime, NOW())) AS ElapsedSeconds, "
        + effectiveRateSql() + " AS HourlyRate, "
        + discountFactorSql("u.Role") + " AS DiscountFactor "
        "FROM RENTAL r JOIN USER u ON r.UserID = u.UserID "
        "JOIN BIKE b ON r.BikeID = b.BikeID JOIN MODEL m ON b.ModelID = m.ModelID "
        + (userID <= 0 ? "JOIN LOCATION l ON b.LocationID = l.LocationID"
                       : ("WHERE r.UserID = " + to_string(userID)));

    string sql = "SELECT t.RentalID AS 'Rental ID', ";
    if (userID <= 0) sql += "t.RiderUsername AS 'Rider', ";
    sql += "CONCAT('#', t.BikeID, ' ', t.ModelName) AS 'Bike', "
           "DATE_FORMAT(t.StartTime, '%Y-%m-%d %H:%i') AS 'Start Time', ";
    if (userID > 0) sql += "COALESCE(DATE_FORMAT(t.EndTime, '%Y-%m-%d %H:%i'), '-') AS 'End Time', ";
    sql += "CONCAT(" + billableSql + ", ' min') AS 'Duration', "
           "CONCAT('RM ', FORMAT((" + billableSql + " / 60.0) * t.HourlyRate * t.DiscountFactor, 2)) AS 'Total', ";
    if (userID <= 0) {
        sql += "CASE WHEN t.EndTime IS NULL THEN 'Active' ELSE 'Completed' END AS 'Status', "
               "t.UserID AS RawUserID, t.RiderName, t.RiderUsername, t.CurrentLocation, ";
    }
    sql += "t.RiderRole, t.BikeID AS RawBikeID, t.ModelName AS RawModelName, "
           "DATE_FORMAT(t.StartTime, '%Y-%m-%d %H:%i:%s') AS FullStartTime, "
           "DATE_FORMAT(t.EndTime, '%Y-%m-%d %H:%i:%s') AS FullEndTime, "
           "t.ElapsedSeconds, t.HourlyRate "
           "FROM (" + innerSql + ") t "
           "ORDER BY (t.EndTime IS NULL) DESC, t.StartTime DESC, t.RentalID DESC;";
    return db.store(sql);
}

UserRentalSummary Query::getUserRentalSummary(Database& db, int userID) {
    UserRentalSummary summary;
    try {
        mysqlpp::StoreQueryResult result = db.store(
            "SELECT "
            "(SELECT COUNT(*) FROM RENTAL WHERE UserID = %0 AND EndTime IS NOT NULL) AS TotalTrips, "
            "(SELECT COUNT(*) FROM BIKE WHERE State = 'A') AS AvailableBikes, "
            "(SELECT COUNT(*) FROM LOCATION) AS TotalLocations, "
            "lastRide.BikeID, lastRide.ModelName, lastRide.ElapsedSeconds, lastRide.HourlyRate "
            "FROM (SELECT 1 AS id) anchor LEFT JOIN ("
            "SELECT r.BikeID, m.ModelName, TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime) AS ElapsedSeconds, "
            + effectiveRateSql() + " AS HourlyRate "
            "FROM RENTAL r JOIN BIKE b ON r.BikeID = b.BikeID JOIN MODEL m ON b.ModelID = m.ModelID "
            "WHERE r.UserID = %0 AND r.EndTime IS NOT NULL ORDER BY r.EndTime DESC, r.RentalID DESC LIMIT 1"
            ") lastRide ON 1 = 1;",
            userID);
        if (!result.empty()) {
            const mysqlpp::Row& row = result[0];
            summary.totalCompletedRides = static_cast<int>(row["TotalTrips"]);
            summary.availableBikes = static_cast<int>(row["AvailableBikes"]);
            summary.totalLocations = static_cast<int>(row["TotalLocations"]);
            if (!row["BikeID"].is_null()) {
                summary.hasLastRide = true;
                summary.lastBikeID = static_cast<int>(row["BikeID"]);
                summary.lastModelName = string(row["ModelName"]);
                summary.lastElapsedSeconds = static_cast<long long>(row["ElapsedSeconds"]);
                summary.lastHourlyRate = static_cast<double>(row["HourlyRate"]);
            }
        }
    } catch (const mysqlpp::Exception&) {}
    return summary;
}

ReportData Query::generateReport(Database& db, ReportPeriod period) {
    struct PeriodSpec { const char* label; const char* cutoffSql; };
    static const PeriodSpec specs[] = {
        { "All-Time",     "" },
        { "Today",        "CURDATE()" },
        { "Past 7 Days",  "DATE_SUB(NOW(), INTERVAL 7 DAY)" },
        { "Past 30 Days", "DATE_SUB(NOW(), INTERVAL 30 DAY)" }
    };

    int periodIndex = static_cast<int>(period) - 1;
    if (periodIndex < 0 || periodIndex > 3) periodIndex = 0;

    ReportData data;
    data.periodLabel = specs[periodIndex].label;
    string cutoff = specs[periodIndex].cutoffSql;
    string rentalDateFilter = cutoff.empty() ? "" : (" AND r.StartTime >= " + cutoff);
    string repairFixedCondition = "rep.DateFixed IS NOT NULL" + (cutoff.empty() ? "" : (" AND rep.DateFixed >= " + cutoff));

    try {
        mysqlpp::StoreQueryResult modelResult = db.store(
            "SELECT ModelName, COUNT(*) AS Trips, SUM(BillableMinutes) AS TotalMinutes, "
            "SUM((BillableMinutes / 60.0) * EffectiveRate * DiscountFactor) AS Revenue "
            "FROM ("
            "SELECT m.ModelID, m.ModelName, "
            "GREATEST(1, (TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime) + 59) DIV 60) AS BillableMinutes, "
            + effectiveRateSql() + " AS EffectiveRate, "
            + discountFactorSql("u.Role") + " AS DiscountFactor "
            "FROM RENTAL r JOIN USER u ON r.UserID = u.UserID "
            "JOIN BIKE b ON r.BikeID = b.BikeID JOIN MODEL m ON b.ModelID = m.ModelID "
            "WHERE r.EndTime IS NOT NULL" + rentalDateFilter +
            ") trips GROUP BY ModelID, ModelName ORDER BY Trips DESC, Revenue DESC;");

        for (size_t i = 0; i < modelResult.size(); ++i) {
            int trips = static_cast<int>(modelResult[i]["Trips"]);
            double revenue = static_cast<double>(modelResult[i]["Revenue"]);
            data.completedTrips += trips;
            data.totalTripMinutes += static_cast<int>(modelResult[i]["TotalMinutes"]);
            data.grossRevenue += revenue;
            if (data.popularModelCount < 5) {
                data.popularModels[data.popularModelCount++] = { string(modelResult[i]["ModelName"]), trips, revenue };
            }
        }

        mysqlpp::StoreQueryResult summaryResult = db.store(
            "SELECT COALESCE(SUM(CASE WHEN " + repairFixedCondition + " THEN rep.RepairCost ELSE 0 END), 0.00) AS TotalCost, "
            "COUNT(CASE WHEN " + repairFixedCondition + " THEN 1 END) AS TotalCount, "
            "COUNT(CASE WHEN rep.DateFixed IS NULL THEN 1 END) AS OngoingCount "
            "FROM REPAIR rep;");
        if (!summaryResult.empty()) {
            data.repairCosts = static_cast<double>(summaryResult[0]["TotalCost"]);
            data.completedRepairs = static_cast<int>(summaryResult[0]["TotalCount"]);
            data.ongoingRepairs = static_cast<int>(summaryResult[0]["OngoingCount"]);
        }

        data.netProfit = data.grossRevenue - data.repairCosts;
    } catch (const mysqlpp::Exception&) {}

    return data;
}
