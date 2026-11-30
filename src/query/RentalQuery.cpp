#include "query/Query.h"
#include "Settings.h"
#include "rental/RentalManagement.h"

std::string Query::billableMinutesSql(const std::string& endTimeSql) {
    return "GREATEST(1, (TIMESTAMPDIFF(SECOND, r.StartTime, " + endTimeSql + ") + 59) DIV 60)";
}

std::string Query::effectiveRateSql() {
    return "COALESCE((SELECT rh.HourlyRate FROM RATE_HISTORY rh "
           "WHERE rh.ModelID = b.ModelID AND (rh.StartDate <= r.StartTime OR rh.EndDate IS NULL) "
           "ORDER BY (rh.StartDate <= r.StartTime) DESC, rh.StartDate DESC, rh.RateID DESC LIMIT 1), 0.00)";
}

// Fetch the single ongoing rental (EndTime IS NULL) for a user, including rate and elapsed seconds
mysqlpp::StoreQueryResult Query::getActiveRentalForUser(Database& db, int userID) {
    return db.getConnection().query(
        "SELECT r.RentalID, r.BikeID, r.StartTime, "
        "TIMESTAMPDIFF(SECOND, r.StartTime, NOW()) AS ElapsedSeconds, "
        "m.ModelName, l.LocationName, " + effectiveRateSql() + " AS HourlyRate "
        "FROM RENTAL r JOIN BIKE b ON r.BikeID = b.BikeID "
        "JOIN MODEL m ON b.ModelID = m.ModelID "
        "JOIN LOCATION l ON b.LocationID = l.LocationID "
        "WHERE r.UserID = " + std::to_string(userID) + " AND r.EndTime IS NULL LIMIT 1;"
    ).store();
}

// Lightweight elapsed-seconds refresh for an active rental by primary key
long long Query::getRentalElapsedSeconds(Database& db, int rentalID) {
    mysqlpp::StoreQueryResult result = db.getConnection().query(
        "SELECT TIMESTAMPDIFF(SECOND, StartTime, NOW()) AS ElapsedSeconds "
        "FROM RENTAL WHERE RentalID = " + std::to_string(rentalID) + " LIMIT 1;"
    ).store();
    return !result.empty() ? static_cast<long long>(result[0]["ElapsedSeconds"]) : -1;
}

// Start a new rental and mark the bike In Use ('I'); returns the new RentalID
int Query::createRental(Database& db, int userID, int bikeID) {
    mysqlpp::Transaction transaction(db.getConnection());
    mysqlpp::Query query = db.getConnection().query();
    int newRentalID = static_cast<int>(query.execute(
        "INSERT INTO RENTAL (UserID, BikeID, StartTime) VALUES (" +
        std::to_string(userID) + ", " + std::to_string(bikeID) + ", NOW());"
    ).insert_id());
    query.execute("UPDATE BIKE SET State = 'I' WHERE BikeID = " + std::to_string(bikeID) + ";");
    transaction.commit();
    return newRentalID;
}

// Complete a rental at EndTime = NOW() and dock the bike as Low Battery ('L') for charging check
void Query::returnBike(Database& db, int rentalID, int bikeID, int dropOffStationID) {
    mysqlpp::Transaction transaction(db.getConnection());
    mysqlpp::Query query = db.getConnection().query();
    query.execute("UPDATE RENTAL SET EndTime = NOW() WHERE RentalID = " + std::to_string(rentalID) + ";");
    query.execute(
        "UPDATE BIKE SET LocationID = " + std::to_string(dropOffStationID) +
        ", State = 'L' WHERE BikeID = " + std::to_string(bikeID) + ";");
    transaction.commit();
}

// End a stolen rental, mark the bike Stolen ('S') with Stolen Date, and optionally ban the rider
void Query::markBikeStolen(Database& db, int rentalID, int bikeID, int offenderUserID, bool banUser) {
    mysqlpp::Transaction transaction(db.getConnection());
    db.getConnection().query(
        "UPDATE RENTAL SET EndTime = NOW() WHERE RentalID = " + std::to_string(rentalID) + ";"
    ).execute();
    updateBikeState(db, bikeID, 'S');
    if (banUser) {
        deleteUser(db, offenderUserID,
            "Banned for stealing Bike #" + std::to_string(bikeID) + " (Rental #" + std::to_string(rentalID) + ")");
    }
    transaction.commit();
}

// Count total active and completed rentals across the system for admin headers
void Query::getRentalCounts(Database& db, int& activeCount, int& completedCount) {
    activeCount = 0;
    completedCount = 0;
    try {
        mysqlpp::StoreQueryResult result = db.getConnection().query(
            "SELECT COUNT(CASE WHEN EndTime IS NULL THEN 1 END) AS activeCount, "
            "COUNT(CASE WHEN EndTime IS NOT NULL THEN 1 END) AS completedCount FROM RENTAL;"
        ).store();
        if (!result.empty()) {
            activeCount = static_cast<int>(result[0]["activeCount"]);
            completedCount = static_cast<int>(result[0]["completedCount"]);
        }
    } catch (const mysqlpp::Exception&) {}
}

// Fetch paginated rental history with precomputed duration/fee (filtered by rider userID and statusFilter: 0=all, 1=active, 2=completed)
mysqlpp::StoreQueryResult Query::getRentalHistory(Database& db, int userID, int statusFilter) {
    std::string whereClause;
    if (userID > 0) {
        whereClause = "WHERE r.UserID = " + std::to_string(userID) + " ";
    }
    if (statusFilter == 1 || statusFilter == 2) {
        whereClause += whereClause.empty() ? "WHERE " : "AND ";
        whereClause += (statusFilter == 1) ? "r.EndTime IS NULL " : "r.EndTime IS NOT NULL ";
    }

    std::string innerSql =
        "SELECT r.RentalID, r.UserID, u.Name AS RiderName, u.Username AS RiderUsername, "
        "u.Role AS RiderRole, r.BikeID, m.ModelName, "
        + std::string(statusFilter == 1 ? "l.LocationName AS CurrentLocation, " : "")
        + "r.StartTime, r.EndTime, "
          "TIMESTAMPDIFF(SECOND, r.StartTime, COALESCE(r.EndTime, NOW())) AS ElapsedSeconds, "
        + billableMinutesSql("COALESCE(r.EndTime, NOW())") + " AS BillableMinutes, "
        + effectiveRateSql() + " AS HourlyRate "
          "FROM RENTAL r JOIN USER u ON r.UserID = u.UserID "
          "JOIN BIKE b ON r.BikeID = b.BikeID JOIN MODEL m ON b.ModelID = m.ModelID "
        + std::string(statusFilter == 1 ? "JOIN LOCATION l ON b.LocationID = l.LocationID " : "")
        + whereClause;

    std::string feeSql = "CONCAT('RM ', FORMAT((t.BillableMinutes / 60.0) * t.HourlyRate * "
                         "CASE WHEN t.RiderRole = 'S' THEN " + std::to_string(Settings::applyDiscount(1.0, 'S'))
                       + " ELSE 1.0 END, 2))";

    std::string sql = "SELECT t.RentalID AS 'Rental ID', ";
    if (userID <= 0) sql += "t.RiderUsername AS 'Rider', ";
    sql += "CONCAT('#', t.BikeID, ' ', t.ModelName) AS 'Bike', "
           "DATE_FORMAT(t.StartTime, '%Y-%m-%d %H:%i') AS 'Start Time', ";
    if (userID > 0) sql += "COALESCE(DATE_FORMAT(t.EndTime, '%Y-%m-%d %H:%i'), '-') AS 'End Time', ";
    sql += "CONCAT(t.BillableMinutes, ' min') AS 'Duration', "
         + feeSql + " AS '" + (statusFilter == 1 ? "Est. Fee" : "Total") + "', ";
    if (userID <= 0) sql += "t.UserID AS RawUserID, t.RiderName, t.RiderUsername, ";
    sql += "t.RiderRole, t.BikeID AS RawBikeID, t.ModelName AS RawModelName, ";
    if (statusFilter == 1) sql += "t.CurrentLocation, ";
    sql += "DATE_FORMAT(t.StartTime, '%Y-%m-%d %H:%i:%s') AS FullStartTime, "
           "DATE_FORMAT(t.EndTime, '%Y-%m-%d %H:%i:%s') AS FullEndTime, "
           "t.ElapsedSeconds, t.HourlyRate "
           "FROM (" + innerSql + ") t "
           "ORDER BY " + std::string(statusFilter == 0 ? "(t.EndTime IS NULL) DESC, " : "")
         + "t.StartTime DESC, t.RentalID DESC;";
    return db.getConnection().query(sql).store();
}

// Fetch a rider's total completed trip count and most recent completed ride summary for the main menu banner
UserRentalSummary Query::getUserRentalSummary(Database& db, int userID, char role) {
    UserRentalSummary summary;
    try {
        std::string userIdStr = std::to_string(userID);
        mysqlpp::StoreQueryResult result = db.getConnection().query(
            "SELECT r.BikeID, m.ModelName, TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime) AS ElapsedSeconds, "
            + effectiveRateSql() + " AS HourlyRate, "
            "(SELECT COUNT(*) FROM RENTAL WHERE UserID = " + userIdStr + " AND EndTime IS NOT NULL) AS TotalTrips "
            "FROM RENTAL r JOIN BIKE b ON r.BikeID = b.BikeID JOIN MODEL m ON b.ModelID = m.ModelID "
            "WHERE r.UserID = " + userIdStr + " AND r.EndTime IS NOT NULL "
            "ORDER BY r.EndTime DESC LIMIT 1;"
        ).store();
        if (!result.empty()) {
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
    } catch (const mysqlpp::Exception&) {}
    return summary;
}
