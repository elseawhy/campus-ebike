#include "query/Query.h"
#include "rental/RentalManagement.h"

// Fetch the single ongoing rental (EndTime IS NULL) for a user, including rate and elapsed seconds
mysqlpp::StoreQueryResult Query::getActiveRentalForUser(Database& db, int userID) {
    mysqlpp::Query query = db.getConnection().query(R"(
        SELECT r.RentalID, r.BikeID, r.StartTime,
               TIMESTAMPDIFF(SECOND, r.StartTime, NOW()) AS ElapsedSeconds,
               b.ModelID, m.ModelName, b.LocationID, l.LocationName,
               COALESCE(rh.HourlyRate, 0.00) AS HourlyRate
        FROM RENTAL r
        JOIN BIKE b ON r.BikeID = b.BikeID
        JOIN MODEL m ON b.ModelID = m.ModelID
        JOIN LOCATION l ON b.LocationID = l.LocationID
        LEFT JOIN RATE_HISTORY rh ON m.ModelID = rh.ModelID AND rh.EndDate IS NULL
        WHERE r.UserID = %0 AND r.EndTime IS NULL
        LIMIT 1;
    )");
    query.parse();
    return query.store(userID);
}

// Start a new rental and mark the bike In Use ('I'); returns the new RentalID
int Query::createRental(Database& db, int userID, int bikeID) {
    mysqlpp::Query query = db.getConnection().query();
    // Insert active rental record starting now
    int newRentalID = static_cast<int>(query.execute(
        "INSERT INTO RENTAL (UserID, BikeID, StartTime) VALUES (" +
        std::to_string(userID) + ", " + std::to_string(bikeID) + ", NOW());"
    ).insert_id());
    // Lock the bike as In Use ('I')
    query.execute("UPDATE BIKE SET State = 'I' WHERE BikeID = " + std::to_string(bikeID) + ";");
    return newRentalID;
}

// Complete a rental at EndTime = NOW() and dock the bike as Low Battery ('L') for charging check
void Query::returnBike(Database& db, int rentalID, int bikeID, int dropOffStationID) {
    mysqlpp::Query query = db.getConnection().query();
    // Close the rental timestamp
    query.execute("UPDATE RENTAL SET EndTime = NOW() WHERE RentalID = " + std::to_string(rentalID) + ";");
    // Move bike to drop-off location and require recharge check ('L')
    query.execute(
        "UPDATE BIKE SET LocationID = " + std::to_string(dropOffStationID) +
        ", State = 'L' WHERE BikeID = " + std::to_string(bikeID) + ";");
}

// End a stolen rental, permanently dispose the bike ('X'), and optionally ban the rider
void Query::markBikeStolen(Database& db, int rentalID, int bikeID, int offenderUserID, bool banUser) {
    // 1. Close the active rental so it no longer appears as ongoing
    db.getConnection().query(
        "UPDATE RENTAL SET EndTime = NOW() WHERE RentalID = " + std::to_string(rentalID) + ";"
    ).execute();

    // 2. Soft-dispose the stolen bike
    mysqlpp::Query bikeQuery = db.getConnection().query(
        "UPDATE BIKE SET State = 'X', DeletionReason = %0q, DeletionDate = NOW() WHERE BikeID = %1;");
    bikeQuery.parse();
    bikeQuery.execute("Stolen during Rental #" + std::to_string(rentalID), bikeID);

    // 3. Optionally soft-delete/ban the offending user account
    if (banUser) {
        mysqlpp::Query userQuery = db.getConnection().query(R"(
            UPDATE USER SET DeletionReason = %0q, DeletionDate = NOW()
            WHERE UserID = %1 AND DeletionDate IS NULL;
        )");
        userQuery.parse();
        userQuery.execute(
            "Banned for stealing Bike #" + std::to_string(bikeID) + " (Rental #" + std::to_string(rentalID) + ")",
            offenderUserID);
    }
}

// Count total active and completed rentals across the system for admin headers
void Query::getRentalCounts(Database& db, int& activeCount, int& completedCount) {
    activeCount = 0;
    completedCount = 0;
    try {
        mysqlpp::StoreQueryResult result = db.getConnection().query(R"(
            SELECT
                COUNT(CASE WHEN EndTime IS NULL THEN 1 END) AS activeCount,
                COUNT(CASE WHEN EndTime IS NOT NULL THEN 1 END) AS completedCount
            FROM RENTAL;
        )").store();
        if (result && !result.empty()) {
            activeCount = static_cast<int>(result[0]["activeCount"]);
            completedCount = static_cast<int>(result[0]["completedCount"]);
        }
    } catch (const mysqlpp::Exception&) {}
}

// Fetch paginated rental history with precomputed duration/fee (filtered by rider userID and statusFilter: 0=all, 1=active, 2=completed)
mysqlpp::StoreQueryResult Query::getRentalHistory(Database& db, int userID, int statusFilter) {
    double studentMultiplier = 1.0 - (Settings::discount / 100.0);
    std::string billableMinsExpr = "GREATEST(1, FLOOR((TIMESTAMPDIFF(SECOND, r.StartTime, COALESCE(r.EndTime, NOW())) + 59) / 60))";
    std::string feeExpr = "CONCAT('RM ', FORMAT((" + billableMinsExpr + " / 60.0) * COALESCE(rh.HourlyRate, 5.00) * "
                        + "CASE WHEN u.Role = 'S' THEN " + std::to_string(studentMultiplier) + " ELSE 1.0 END, 2))";

    std::string sql = "SELECT r.RentalID AS 'Rental ID', ";
    if (userID <= 0) {
        sql += "u.Username AS 'Rider', ";
    }
    sql += R"(
        CONCAT('#', r.BikeID, ' ', m.ModelName) AS 'Bike',
        DATE_FORMAT(r.StartTime, '%Y-%m-%d %H:%i') AS 'Start Time', )";
    if (userID > 0) {
        sql += "COALESCE(DATE_FORMAT(r.EndTime, '%Y-%m-%d %H:%i'), '-') AS 'End Time', ";
    }
    sql += "CONCAT(" + billableMinsExpr + ", ' min') AS 'Duration', "
         + feeExpr + " AS '" + (statusFilter == 1 ? "Est. Fee" : "Total") + "', "
         + std::string(R"(
        r.UserID AS RawUserID, u.Name AS RiderName, u.Username AS RiderUsername, u.Role AS RiderRole,
        r.BikeID AS RawBikeID, m.ModelName AS RawModelName, )");
    if (statusFilter == 1) {
        sql += "l.LocationName AS CurrentLocation, ";
    }
    sql += R"(
        DATE_FORMAT(r.StartTime, '%Y-%m-%d %H:%i:%s') AS FullStartTime,
        DATE_FORMAT(r.EndTime, '%Y-%m-%d %H:%i:%s') AS FullEndTime,
        TIMESTAMPDIFF(SECOND, r.StartTime, COALESCE(r.EndTime, NOW())) AS ElapsedSeconds,
        COALESCE(rh.HourlyRate, 5.00) AS HourlyRate
        FROM RENTAL r
        JOIN USER u ON r.UserID = u.UserID
        JOIN BIKE b ON r.BikeID = b.BikeID
        JOIN MODEL m ON b.ModelID = m.ModelID )";
    if (statusFilter == 1) {
        sql += "JOIN LOCATION l ON b.LocationID = l.LocationID ";
    }
    sql += "LEFT JOIN RATE_HISTORY rh ON m.ModelID = rh.ModelID AND rh.EndDate IS NULL WHERE 1 = 1 ";
    if (userID > 0) {
        sql += "AND r.UserID = " + std::to_string(userID) + " ";
    }
    if (statusFilter == 1) {
        sql += "AND r.EndTime IS NULL ";
    } else if (statusFilter == 2) {
        sql += "AND r.EndTime IS NOT NULL ";
    }
    sql += std::string("ORDER BY ") + (statusFilter == 0 ? "(r.EndTime IS NULL) DESC, " : "") +
           "r.StartTime DESC, r.RentalID DESC;";
    return db.getConnection().query(sql).store();
}

// Fetch a rider's total completed trip count and most recent completed ride summary for the main menu banner
UserRentalSummary Query::getUserRentalSummary(Database& db, int userID, char role) {
    UserRentalSummary summary;
    try {
        mysqlpp::Query query = db.getConnection().query(R"(
            SELECT r.BikeID, m.ModelName,
                   TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime) AS ElapsedSeconds,
                   COALESCE(rh.HourlyRate, 5.00) AS HourlyRate,
                   (SELECT COUNT(*) FROM RENTAL WHERE UserID = %0 AND EndTime IS NOT NULL) AS TotalTrips
            FROM RENTAL r
            JOIN BIKE b ON r.BikeID = b.BikeID
            JOIN MODEL m ON b.ModelID = m.ModelID
            LEFT JOIN RATE_HISTORY rh ON m.ModelID = rh.ModelID AND rh.EndDate IS NULL
            WHERE r.UserID = %0 AND r.EndTime IS NOT NULL
            ORDER BY r.EndTime DESC
            LIMIT 1;
        )");
        query.parse();
        mysqlpp::StoreQueryResult result = query.store(userID);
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
