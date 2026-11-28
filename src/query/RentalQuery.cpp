#include "query/Query.h"
#include "rental/RentalManagement.h"

mysqlpp::StoreQueryResult Query::getActiveRentalForUser(Database& db, int userID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT r.RentalID, r.BikeID, r.StartTime, "
          << "       TIMESTAMPDIFF(SECOND, r.StartTime, NOW()) AS ElapsedSeconds, "
          << "       b.ModelID, m.ModelName, b.LocationID, l.LocationName, "
          << "       COALESCE(rh.HourlyRate, 0.00) AS HourlyRate "
          << "FROM RENTAL r "
          << "JOIN BIKE b ON r.BikeID = b.BikeID "
          << "JOIN MODEL m ON b.ModelID = m.ModelID "
          << "JOIN LOCATION l ON b.LocationID = l.LocationID "
          << "LEFT JOIN RATE_HISTORY rh ON m.ModelID = rh.ModelID AND rh.EndDate IS NULL "
          << "WHERE r.UserID = " << userID << " AND r.EndTime IS NULL "
          << "LIMIT 1;";
    return query.store();
}

int Query::createRental(Database& db, int userID, int bikeID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "INSERT INTO RENTAL (UserID, BikeID, StartTime) VALUES ("
          << userID << ", " << bikeID << ", NOW());";
    query.execute();
    int newRentalID = static_cast<int>(query.insert_id());

    query.reset();
    query << "UPDATE BIKE SET State = 'I' WHERE BikeID = " << bikeID << ";";
    query.execute();

    return newRentalID;
}

void Query::returnBike(Database& db, int rentalID, int bikeID, int dropOffStationID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE RENTAL SET EndTime = NOW() WHERE RentalID = " << rentalID << ";";
    query.execute();

    query.reset();
    query << "UPDATE BIKE SET LocationID = " << dropOffStationID << ", State = 'L' WHERE BikeID = " << bikeID << ";";
    query.execute();
}

void Query::markBikeStolen(Database& db, int rentalID, int bikeID, int offenderUserID, bool banUser) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE RENTAL SET EndTime = NOW() WHERE RentalID = " << rentalID << ";";
    query.execute();

    query.reset();
    query << "UPDATE BIKE SET State = 'X', DeletionReason = "
          << mysqlpp::quote << ("Stolen during Rental #" + std::to_string(rentalID))
          << ", DeletionDate = NOW() WHERE BikeID = " << bikeID << ";";
    query.execute();

    if (banUser) {
        query.reset();
        query << "UPDATE USER SET DeletionReason = "
              << mysqlpp::quote << ("Banned for stealing Bike #" + std::to_string(bikeID)
                                    + " (Rental #" + std::to_string(rentalID) + ")")
              << ", DeletionDate = NOW() WHERE UserID = " << offenderUserID << " AND DeletionDate IS NULL;";
        query.execute();
    }
}

void Query::getRentalCounts(Database& db, int& activeCount, int& completedCount) {
    activeCount = 0;
    completedCount = 0;
    try {
        mysqlpp::Query query = db.getConnection().query();
        query << "SELECT "
              << "  COUNT(CASE WHEN EndTime IS NULL THEN 1 END) AS activeCount, "
              << "  COUNT(CASE WHEN EndTime IS NOT NULL THEN 1 END) AS completedCount "
              << "FROM RENTAL;";
        mysqlpp::StoreQueryResult result = query.store();
        if (result && !result.empty()) {
            activeCount = static_cast<int>(result[0]["activeCount"]);
            completedCount = static_cast<int>(result[0]["completedCount"]);
        }
    } catch (const mysqlpp::Exception&) {}
}

mysqlpp::StoreQueryResult Query::getRentalHistory(Database& db, int userID, int statusFilter) {
    double studentMultiplier = 1.0 - (Settings::discount / 100.0);
    std::string billableMinsExpr = "GREATEST(1, FLOOR((TIMESTAMPDIFF(SECOND, r.StartTime, COALESCE(r.EndTime, NOW())) + 59) / 60))";
    std::string feeExpr = "CONCAT('RM ', FORMAT((" + billableMinsExpr + " / 60.0) * COALESCE(rh.HourlyRate, 5.00) * "
                        + "CASE WHEN u.Role = 'S' THEN " + std::to_string(studentMultiplier) + " ELSE 1.0 END, 2))";

    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT r.RentalID AS 'Rental ID', ";
    if (userID <= 0) {
        query << "       u.Username AS 'Rider', ";
    }
    query << "       CONCAT('#', r.BikeID, ' ', m.ModelName) AS 'Bike', "
          << "       DATE_FORMAT(r.StartTime, '%Y-%m-%d %H:%i') AS 'Start Time', ";
    if (userID > 0) {
        query << "       COALESCE(DATE_FORMAT(r.EndTime, '%Y-%m-%d %H:%i'), '-') AS 'End Time', ";
    }
    query << "       CONCAT(" << billableMinsExpr << ", ' min') AS 'Duration', "
          << "       " << feeExpr << " AS '" << (statusFilter == 1 ? "Est. Fee" : "Total") << "', "
          << "       r.UserID AS RawUserID, u.Name AS RiderName, u.Username AS RiderUsername, u.Role AS RiderRole, "
          << "       r.BikeID AS RawBikeID, m.ModelName AS RawModelName, ";
    if (statusFilter == 1) {
        query << "       l.LocationName AS CurrentLocation, ";
    }
    query << "       DATE_FORMAT(r.StartTime, '%Y-%m-%d %H:%i:%s') AS FullStartTime, "
          << "       DATE_FORMAT(r.EndTime, '%Y-%m-%d %H:%i:%s') AS FullEndTime, "
          << "       TIMESTAMPDIFF(SECOND, r.StartTime, COALESCE(r.EndTime, NOW())) AS ElapsedSeconds, "
          << "       COALESCE(rh.HourlyRate, 5.00) AS HourlyRate "
          << "FROM RENTAL r "
          << "JOIN USER u ON r.UserID = u.UserID "
          << "JOIN BIKE b ON r.BikeID = b.BikeID "
          << "JOIN MODEL m ON b.ModelID = m.ModelID ";
    if (statusFilter == 1) {
        query << "JOIN LOCATION l ON b.LocationID = l.LocationID ";
    }
    query << "LEFT JOIN RATE_HISTORY rh ON m.ModelID = rh.ModelID AND rh.EndDate IS NULL "
          << "WHERE 1 = 1 ";
    if (userID > 0) {
        query << "AND r.UserID = " << userID << " ";
    }
    if (statusFilter == 1) {
        query << "AND r.EndTime IS NULL ";
    } else if (statusFilter == 2) {
        query << "AND r.EndTime IS NOT NULL ";
    }
    query << "ORDER BY " << (statusFilter == 0 ? "(r.EndTime IS NULL) DESC, " : "")
          << "r.StartTime DESC, r.RentalID DESC;";
    return query.store();
}

UserRentalSummary Query::getUserRentalSummary(Database& db, int userID, char role) {
    UserRentalSummary summary;
    try {
        mysqlpp::Query query = db.getConnection().query();
        query << "SELECT r.BikeID, m.ModelName, "
              << "       TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime) AS ElapsedSeconds, "
              << "       COALESCE(rh.HourlyRate, 5.00) AS HourlyRate, "
              << "       (SELECT COUNT(*) FROM RENTAL WHERE UserID = " << userID << " AND EndTime IS NOT NULL) AS TotalTrips "
              << "FROM RENTAL r "
              << "JOIN BIKE b ON r.BikeID = b.BikeID "
              << "JOIN MODEL m ON b.ModelID = m.ModelID "
              << "LEFT JOIN RATE_HISTORY rh ON m.ModelID = rh.ModelID AND rh.EndDate IS NULL "
              << "WHERE r.UserID = " << userID << " AND r.EndTime IS NOT NULL "
              << "ORDER BY r.EndTime DESC "
              << "LIMIT 1;";
        mysqlpp::StoreQueryResult result = query.store();
        if (result && !result.empty()) {
            summary.totalCompletedRides = static_cast<int>(result[0]["TotalTrips"]);
            summary.hasLastRide = true;
            summary.lastBikeID = static_cast<int>(result[0]["BikeID"]);
            summary.lastModelName = std::string(result[0]["ModelName"]);
            RentalManagement::RentalCost cost = RentalManagement::calculateCost(
                static_cast<long long>(result[0]["ElapsedSeconds"]),
                static_cast<double>(result[0]["HourlyRate"]),
                role);
            summary.lastMinutes = cost.billableMinutes;
            summary.lastFee = cost.totalPayable;
        }
    } catch (const mysqlpp::Exception&) {
        // Fallback silently
    }
    return summary;
}
