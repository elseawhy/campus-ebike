#include "query/Query.h"

BikeDashboardStats Query::getBikeDashboardStats(Database& db) {
    BikeDashboardStats stats;
    try {
        mysqlpp::Query query = db.getConnection().query();
        query << "SELECT "
              << "  COUNT(CASE WHEN State != 'X' THEN 1 END) AS totalBikes, "
              << "  COUNT(CASE WHEN State = 'A' THEN 1 END) AS availableCount, "
              << "  COUNT(CASE WHEN State = 'I' THEN 1 END) AS inUseCount, "
              << "  COUNT(CASE WHEN State = 'L' THEN 1 END) AS lowBattery, "
              << "  COUNT(CASE WHEN State = 'C' THEN 1 END) AS charging, "
              << "  COUNT(CASE WHEN State = 'D' THEN 1 END) AS damagedCount, "
              << "  COUNT(CASE WHEN State = 'R' THEN 1 END) AS repairCount, "
              << "  COUNT(CASE WHEN State = 'X' THEN 1 END) AS deletedCount "
              << "FROM BIKE;";
        mysqlpp::StoreQueryResult res = query.store();
        if (res && !res.empty()) {
            stats.totalBikes       = static_cast<int>(res[0]["totalBikes"]);
            stats.availableCount   = static_cast<int>(res[0]["availableCount"]);
            stats.inUseCount       = static_cast<int>(res[0]["inUseCount"]);
            stats.lowBatteryCount  = static_cast<int>(res[0]["lowBattery"]);
            stats.chargingCount    = static_cast<int>(res[0]["charging"]);
            stats.damagedCount     = static_cast<int>(res[0]["damagedCount"]);
            stats.repairCount      = static_cast<int>(res[0]["repairCount"]);
            stats.deletedCount     = static_cast<int>(res[0]["deletedCount"]);
        }

        query.reset();
        query << "SELECT COUNT(*) AS totalLocations, COALESCE(SUM(Capacity), 0) AS totalCapacity FROM LOCATION;";
        mysqlpp::StoreQueryResult locRes = query.store();
        if (locRes && !locRes.empty()) {
            stats.totalLocations = static_cast<int>(locRes[0]["totalLocations"]);
            stats.totalCapacity  = static_cast<int>(locRes[0]["totalCapacity"]);
        }
    } catch (...) {
        // Fall back to empty defaults on query failure
    }
    return stats;
}

mysqlpp::StoreQueryResult Query::getStationsWithCounts(Database& db) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT l.LocationID AS 'Location ID', "
          << "       l.LocationName AS 'Location Name', "
          << "       COUNT(CASE WHEN b.State = 'A' THEN 1 END) AS 'Available', "
          << "       COUNT(CASE WHEN b.State NOT IN ('I', 'X') THEN 1 END) AS 'Parked Bikes', "
          << "       l.Capacity AS 'Capacity', "
          << "       GREATEST(0, l.Capacity - COUNT(CASE WHEN b.State NOT IN ('I', 'X') THEN 1 END)) AS 'Free Slots' "
          << "FROM LOCATION l "
          << "LEFT JOIN BIKE b ON l.LocationID = b.LocationID "
          << "GROUP BY l.LocationID, l.LocationName, l.Capacity "
          << "ORDER BY l.LocationID ASC;";
    return query.store();
}

bool Query::locationExists(Database& db, const std::string& locationName) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT LocationID FROM LOCATION WHERE LocationName = " << mysqlpp::quote << locationName << ";";
    mysqlpp::StoreQueryResult res = query.store();
    return (res && !res.empty());
}

int Query::addLocation(Database& db, const std::string& locationName, int capacity) {
    mysqlpp::Query query = db.getConnection().query();
    query << "INSERT INTO LOCATION (LocationName, Capacity) VALUES ("
          << mysqlpp::quote << locationName << ", " << capacity << ");";
    query.execute();
    return static_cast<int>(query.insert_id());
}

void Query::updateLocationName(Database& db, int locationID, const std::string& newName) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE LOCATION SET LocationName = " << mysqlpp::quote << newName
          << " WHERE LocationID = " << locationID << ";";
    query.execute();
}

void Query::updateLocationCapacity(Database& db, int locationID, int newCapacity) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE LOCATION SET Capacity = " << newCapacity
          << " WHERE LocationID = " << locationID << ";";
    query.execute();
}

mysqlpp::StoreQueryResult Query::getBikesAtLocation(Database& db, int locationID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT b.BikeID, m.ModelName, b.State "
          << "FROM BIKE b "
          << "JOIN MODEL m ON b.ModelID = m.ModelID "
          << "WHERE b.LocationID = " << locationID << " "
          << "  AND b.State NOT IN ('I', 'X') "
          << "ORDER BY b.BikeID ASC;";
    return query.store();
}

void Query::deleteLocation(Database& db, int locationID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "DELETE FROM LOCATION WHERE LocationID = " << locationID << ";";
    query.execute();
}

int Query::insertBikes(Database& db, int modelID, int locationID, int quantity) {
    mysqlpp::Query query = db.getConnection().query();
    query << "INSERT INTO BIKE (ModelID, LocationID, State) VALUES ";
    for (int i = 0; i < quantity; ++i) {
        if (i > 0) query << ", ";
        query << "(" << modelID << ", " << locationID << ", 'A')";
    }
    query << ";";
    query.execute();
    return static_cast<int>(query.insert_id());
}

mysqlpp::StoreQueryResult Query::getBikes(Database& db, int stationID, char stateFilter) {
    mysqlpp::Query query = db.getConnection().query();
    if (stationID > 0) {
        query << "SELECT b.BikeID AS 'Bike ID', "
              << "       m.ModelName AS 'Model Name', "
              << "       CONCAT('RM ', FORMAT(COALESCE(r.HourlyRate, 0.00), 2)) AS 'Rate (RM/hr)', "
              << "       COALESCE(r.HourlyRate, 0.00) AS RawHourlyRate "
              << "FROM BIKE b "
              << "JOIN MODEL m ON b.ModelID = m.ModelID "
              << "JOIN LOCATION l ON b.LocationID = l.LocationID "
              << "LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL "
              << "WHERE b.LocationID = " << stationID << " ";
        if (stateFilter != '\0') {
            query << "AND b.State = " << mysqlpp::quote << std::string(1, stateFilter) << " ";
        } else {
            query << "AND b.State NOT IN ('I', 'X') ";
        }
        query << "ORDER BY b.BikeID ASC;";
    } else {
        query << "SELECT b.BikeID AS 'Bike ID', "
              << "       m.ModelName AS 'Model Name', "
              << "       l.LocationName AS 'Current Location', "
              << "       CASE b.State "
              << "           WHEN 'A' THEN 'Available' "
              << "           WHEN 'I' THEN 'In Use' "
              << "           WHEN 'L' THEN 'Low Battery' "
              << "           WHEN 'C' THEN 'Charging' "
              << "           WHEN 'D' THEN 'Damaged' "
              << "           WHEN 'R' THEN 'Under Repair' "
              << "           WHEN 'X' THEN 'Disposed' "
              << "           ELSE b.State "
              << "       END AS 'State', "
              << "       b.State AS RawState, "
              << "       COALESCE(r.HourlyRate, 0.00) AS RawHourlyRate "
              << "FROM BIKE b "
              << "JOIN MODEL m ON b.ModelID = m.ModelID "
              << "JOIN LOCATION l ON b.LocationID = l.LocationID "
              << "LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL "
              << "WHERE 1 = 1 ";
        if (stateFilter != '\0') {
            query << "AND b.State = " << mysqlpp::quote << std::string(1, stateFilter) << " ";
        } else {
            query << "AND b.State != 'X' ";
        }
        query << "ORDER BY b.BikeID ASC;";
    }
    return query.store();
}

mysqlpp::StoreQueryResult Query::getBikeDetails(Database& db, int bikeID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT b.BikeID, m.ModelName, l.LocationName, b.State, "
          << "       b.DeletionReason, DATE_FORMAT(b.DeletionDate, '%Y-%m-%d %H:%i') AS DeletionDate "
          << "FROM BIKE b "
          << "JOIN MODEL m ON b.ModelID = m.ModelID "
          << "JOIN LOCATION l ON b.LocationID = l.LocationID "
          << "WHERE b.BikeID = " << bikeID << ";";
    return query.store();
}

void Query::updateBikeLocation(Database& db, int bikeID, int newLocationID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE BIKE SET LocationID = " << newLocationID << " WHERE BikeID = " << bikeID << ";";
    query.execute();
}

void Query::updateBikeState(Database& db, int bikeID, char newState) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE BIKE SET State = " << mysqlpp::quote << std::string(1, newState)
          << " WHERE BikeID = " << bikeID << ";";
    query.execute();
}

void Query::deleteBike(Database& db, int bikeID, const std::string& reason) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE BIKE SET State = 'X', "
          << "  DeletionReason = " << mysqlpp::quote << reason << ", "
          << "  DeletionDate = NOW() "
          << "WHERE BikeID = " << bikeID << ";";
    query.execute();
}

mysqlpp::StoreQueryResult Query::getDeletedBikes(Database& db) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT b.BikeID AS 'Bike ID', "
          << "       m.ModelName AS 'Model Name', "
          << "       l.LocationName AS 'Last Location', "
          << "       COALESCE(DATE_FORMAT(b.DeletionDate, '%Y-%m-%d %H:%i'), 'N/A') AS 'Deletion Date', "
          << "       COALESCE(b.DeletionReason, 'N/A') AS 'Deletion Reason' "
          << "FROM BIKE b "
          << "JOIN MODEL m ON b.ModelID = m.ModelID "
          << "JOIN LOCATION l ON b.LocationID = l.LocationID "
          << "WHERE b.State = 'X' "
          << "ORDER BY b.DeletionDate DESC, b.BikeID DESC;";
    return query.store();
}

void Query::getStationBatteryCounts(Database& db, int stationID, long long& lowBattery, long long& charging) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT "
          << "  COUNT(CASE WHEN State = 'L' THEN 1 END) AS lowBattery, "
          << "  COUNT(CASE WHEN State = 'C' THEN 1 END) AS charging "
          << "FROM BIKE WHERE LocationID = " << stationID << ";";
    mysqlpp::StoreQueryResult res = query.store();
    lowBattery = 0;
    charging = 0;
    if (res && !res.empty()) {
        lowBattery = static_cast<long long>(res[0]["lowBattery"]);
        charging = static_cast<long long>(res[0]["charging"]);
    }
}

mysqlpp::StoreQueryResult Query::getBikesByStationAndState(Database& db, int stationID, char state) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT b.BikeID, m.ModelName "
          << "FROM BIKE b "
          << "JOIN MODEL m ON b.ModelID = m.ModelID "
          << "WHERE b.LocationID = " << stationID << " AND b.State = " << mysqlpp::quote << std::string(1, state) << " "
          << "ORDER BY b.BikeID ASC;";
    return query.store();
}

int Query::batchUpdateBikeState(Database& db, int stationID, char oldState, char newState, int bikeID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE BIKE SET State = " << mysqlpp::quote << std::string(1, newState)
          << " WHERE LocationID = " << stationID << " AND State = " << mysqlpp::quote << std::string(1, oldState);
    if (bikeID > 0) {
        query << " AND BikeID = " << bikeID;
    }
    query << ";";
    mysqlpp::SimpleResult sRes = query.execute();
    return static_cast<int>(sRes.rows());
}
