#include "query/Query.h"

// Aggregate fleet state counts and total station capacity in one query
BikeDashboardStats Query::getBikeDashboardStats(Database& db) {
    BikeDashboardStats stats;
    try {
        mysqlpp::StoreQueryResult result = db.getConnection().query(R"(
            SELECT b.*, l.*, u.activeUsers FROM (
                SELECT
                    COUNT(CASE WHEN State != 'X' THEN 1 END) AS totalBikes,
                    COUNT(CASE WHEN State = 'A' THEN 1 END) AS availableCount,
                    COUNT(CASE WHEN State = 'I' THEN 1 END) AS inUseCount,
                    COUNT(CASE WHEN State = 'L' THEN 1 END) AS lowBattery,
                    COUNT(CASE WHEN State = 'C' THEN 1 END) AS charging,
                    COUNT(CASE WHEN State = 'D' THEN 1 END) AS damagedCount,
                    COUNT(CASE WHEN State = 'R' THEN 1 END) AS repairCount,
                    COUNT(CASE WHEN State = 'X' THEN 1 END) AS deletedCount
                FROM BIKE
            ) b CROSS JOIN (
                SELECT COUNT(*) AS totalLocations, COALESCE(SUM(Capacity), 0) AS totalCapacity
                FROM LOCATION
            ) l CROSS JOIN (
                SELECT COUNT(*) AS activeUsers
                FROM USER
                WHERE DeletionDate IS NULL
            ) u;
        )").store();
        if (result && !result.empty()) {
            stats.totalBikes       = static_cast<int>(result[0]["totalBikes"]);
            stats.availableCount   = static_cast<int>(result[0]["availableCount"]);
            stats.inUseCount       = static_cast<int>(result[0]["inUseCount"]);
            stats.lowBatteryCount  = static_cast<int>(result[0]["lowBattery"]);
            stats.chargingCount    = static_cast<int>(result[0]["charging"]);
            stats.damagedCount     = static_cast<int>(result[0]["damagedCount"]);
            stats.repairCount      = static_cast<int>(result[0]["repairCount"]);
            stats.deletedCount     = static_cast<int>(result[0]["deletedCount"]);
            stats.totalLocations   = static_cast<int>(result[0]["totalLocations"]);
            stats.totalCapacity    = static_cast<int>(result[0]["totalCapacity"]);
            stats.activeUsers      = static_cast<int>(result[0]["activeUsers"]);
        }
    } catch (const mysqlpp::Exception&) {
        // Fall back to empty defaults on query failure
    }
    return stats;
}

// List locations with available, parked, capacity, and free-slot counts (all or filtered by locationID)
mysqlpp::StoreQueryResult Query::getStationsWithCounts(Database& db, int locationID) {
    mysqlpp::Query query = db.getConnection().query(R"(
        SELECT l.LocationID AS 'Location ID',
               l.LocationName AS 'Location Name',
               COUNT(CASE WHEN b.State = 'A' THEN 1 END) AS 'Available',
               COUNT(CASE WHEN b.State NOT IN ('I', 'X') THEN 1 END) AS 'Parked Bikes',
               l.Capacity AS 'Capacity',
               GREATEST(0, l.Capacity - COUNT(CASE WHEN b.State NOT IN ('I', 'X') THEN 1 END)) AS 'Free Slots'
        FROM LOCATION l
        LEFT JOIN BIKE b ON l.LocationID = b.LocationID
        %0
        GROUP BY l.LocationID, l.LocationName, l.Capacity
        ORDER BY l.LocationID ASC;
    )");
    query.parse();
    std::string whereClause = locationID > 0 ? ("WHERE l.LocationID = " + std::to_string(locationID)) : "";
    return query.store(whereClause);
}

// Check whether a location name already exists
bool Query::locationExists(Database& db, const std::string& locationName) {
    mysqlpp::Query query = db.getConnection().query(
        "SELECT LocationID FROM LOCATION WHERE LocationName = %0q;");
    query.parse();
    return !query.store(locationName).empty();
}

// Insert a new dock location and return its generated LocationID
int Query::addLocation(Database& db, const std::string& locationName, int capacity) {
    mysqlpp::Query query = db.getConnection().query(
        "INSERT INTO LOCATION (LocationName, Capacity) VALUES (%0q, %1);");
    query.parse();
    return static_cast<int>(query.execute(locationName, capacity).insert_id());
}

// Rename a dock location
void Query::updateLocationName(Database& db, int locationID, const std::string& newName) {
    mysqlpp::Query query = db.getConnection().query(
        "UPDATE LOCATION SET LocationName = %0q WHERE LocationID = %1;");
    query.parse();
    query.execute(newName, locationID);
}

// Update the maximum dock capacity for a location
void Query::updateLocationCapacity(Database& db, int locationID, int newCapacity) {
    db.getConnection().query(
        "UPDATE LOCATION SET Capacity = " + std::to_string(newCapacity) +
        " WHERE LocationID = " + std::to_string(locationID) + ";"
    ).execute();
}

// List active parked bikes currently stationed at a given location
mysqlpp::StoreQueryResult Query::getBikesAtLocation(Database& db, int locationID) {
    mysqlpp::Query query = db.getConnection().query(R"(
        SELECT b.BikeID, m.ModelName, b.State
        FROM BIKE b
        JOIN MODEL m ON b.ModelID = m.ModelID
        WHERE b.LocationID = %0
          AND b.State NOT IN ('I', 'X')
        ORDER BY b.BikeID ASC;
    )");
    query.parse();
    return query.store(locationID);
}

// Permanently delete an empty location
void Query::deleteLocation(Database& db, int locationID) {
    db.getConnection().query("DELETE FROM LOCATION WHERE LocationID = " + std::to_string(locationID) + ";").execute();
}

// Batch-insert 'quantity' new available bikes at a model/location and return the first BikeID
int Query::insertBikes(Database& db, int modelID, int locationID, int quantity) {
    std::string sql = "INSERT INTO BIKE (ModelID, LocationID, State) VALUES ";
    std::string row = "(" + std::to_string(modelID) + ", " + std::to_string(locationID) + ", 'A')";
    for (int i = 0; i < quantity; ++i) {
        if (i > 0) sql += ", ";
        sql += row;
    }
    return static_cast<int>(db.getConnection().query(sql + ";").execute().insert_id());
}

// Fetch bikes optionally filtered by locationID (station-specific columns) and/or single-char state
mysqlpp::StoreQueryResult Query::getBikes(Database& db, int stationID, char stateFilter) {
    std::string sql = (stationID > 0)
        ? std::string(R"(
            SELECT b.BikeID AS 'Bike ID',
                   m.ModelName AS 'Model Name',
                   CONCAT('RM ', FORMAT(COALESCE(r.HourlyRate, 0.00), 2)) AS 'Rate (RM/hr)',
                   COALESCE(r.HourlyRate, 0.00) AS RawHourlyRate
            FROM BIKE b
            JOIN MODEL m ON b.ModelID = m.ModelID
            LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL
            WHERE b.LocationID = )") + std::to_string(stationID) + " "
        : std::string(R"(
            SELECT b.BikeID AS 'Bike ID',
                   m.ModelName AS 'Model Name',
                   l.LocationName AS 'Current Location',
                   CASE b.State
                       WHEN 'A' THEN 'Available'
                       WHEN 'I' THEN 'In Use'
                       WHEN 'L' THEN 'Low Battery'
                       WHEN 'C' THEN 'Charging'
                       WHEN 'D' THEN 'Damaged'
                       WHEN 'R' THEN 'Under Repair'
                       WHEN 'X' THEN 'Disposed'
                       ELSE b.State
                   END AS 'State',
                   COALESCE(r.HourlyRate, 0.00) AS RawHourlyRate
            FROM BIKE b
            JOIN MODEL m ON b.ModelID = m.ModelID
            JOIN LOCATION l ON b.LocationID = l.LocationID
            LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL
            WHERE 1 = 1 )");

    if (stateFilter != '\0') {
        mysqlpp::Query query = db.getConnection().query(sql + "AND b.State = %0q ORDER BY b.BikeID ASC;");
        query.parse();
        return query.store(stateFilter);
    }

    sql += (stationID > 0 ? "AND b.State NOT IN ('I', 'X') " : "AND b.State != 'X' ");
    return db.getConnection().query(sql + "ORDER BY b.BikeID ASC;").store();
}

// Fetch model, location, and state details for one bike
mysqlpp::StoreQueryResult Query::getBikeDetails(Database& db, int bikeID) {
    return db.getConnection().query(std::string(R"(
        SELECT m.ModelName, l.LocationName, b.State
        FROM BIKE b
        JOIN MODEL m ON b.ModelID = m.ModelID
        JOIN LOCATION l ON b.LocationID = l.LocationID
        WHERE b.BikeID = )") + std::to_string(bikeID) + ";"
    ).store();
}

// Reassign a bike to another dock location
void Query::updateBikeLocation(Database& db, int bikeID, int newLocationID) {
    db.getConnection().query(
        "UPDATE BIKE SET LocationID = " + std::to_string(newLocationID) +
        " WHERE BikeID = " + std::to_string(bikeID) + ";"
    ).execute();
}

// Change a bike's operational state ('A', 'I', 'L', 'C', 'D', 'R')
void Query::updateBikeState(Database& db, int bikeID, char newState) {
    mysqlpp::Query query = db.getConnection().query(
        "UPDATE BIKE SET State = %0q WHERE BikeID = %1;");
    query.parse();
    query.execute(newState, bikeID);
}

// Soft-delete (dispose) a bike with a reason and timestamp
void Query::deleteBike(Database& db, int bikeID, const std::string& reason) {
    mysqlpp::Query query = db.getConnection().query(
        "UPDATE BIKE SET State = 'X', DeletionReason = %0q, DeletionDate = NOW() WHERE BikeID = %1;");
    query.parse();
    query.execute(reason, bikeID);
}

// List all disposed bikes ordered most recent first
mysqlpp::StoreQueryResult Query::getDeletedBikes(Database& db) {
    return db.getConnection().query(R"(
        SELECT b.BikeID AS 'Bike ID',
               m.ModelName AS 'Model Name',
               l.LocationName AS 'Last Location',
               COALESCE(DATE_FORMAT(b.DeletionDate, '%Y-%m-%d %H:%i'), 'N/A') AS 'Deletion Date',
               COALESCE(b.DeletionReason, 'N/A') AS 'Deletion Reason'
        FROM BIKE b
        JOIN MODEL m ON b.ModelID = m.ModelID
        JOIN LOCATION l ON b.LocationID = l.LocationID
        WHERE b.State = 'X'
        ORDER BY b.DeletionDate DESC, b.BikeID DESC;
    )").store();
}

// Count low-battery ('L') and currently charging ('C') bikes at one location
void Query::getStationBatteryCounts(Database& db, int stationID, long long& lowBattery, long long& charging) {
    mysqlpp::Query query = db.getConnection().query(R"(
        SELECT
            COUNT(CASE WHEN State = 'L' THEN 1 END) AS lowBattery,
            COUNT(CASE WHEN State = 'C' THEN 1 END) AS charging
        FROM BIKE
        WHERE LocationID = %0;
    )");
    query.parse();
    mysqlpp::StoreQueryResult result = query.store(stationID);
    lowBattery = 0;
    charging = 0;
    if (result && !result.empty()) {
        lowBattery = static_cast<long long>(result[0]["lowBattery"]);
        charging = static_cast<long long>(result[0]["charging"]);
    }
}

// Transition bikes at a location from oldState to newState (for all matches or a single bikeID)
int Query::batchUpdateBikeState(Database& db, int stationID, char oldState, char newState, int bikeID) {
    std::string sql = "UPDATE BIKE SET State = %0q WHERE LocationID = %1 AND State = %2q";
    if (bikeID > 0) {
        sql += " AND BikeID = " + std::to_string(bikeID);
    }
    mysqlpp::Query query = db.getConnection().query(sql + ";");
    query.parse();
    return static_cast<int>(query.execute(newState, stationID, oldState).rows());
}
