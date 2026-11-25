#include "query/Query.h"
#include "Settings.h"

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

void Query::returnBike(Database& db, int rentalID, int bikeID, int dropOffStationID, char newState) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE RENTAL SET EndTime = NOW() WHERE RentalID = " << rentalID << ";";
    query.execute();

    query.reset();
    query << "UPDATE BIKE SET LocationID = " << dropOffStationID << ", State = "
          << mysqlpp::quote << std::string(1, newState) << " WHERE BikeID = " << bikeID << ";";
    query.execute();
}

UserRentalSummary Query::getUserRentalSummary(Database& db, int userID, char role) {
    UserRentalSummary summary;
    try {
        mysqlpp::Query query = db.getConnection().query();
        query << "SELECT r.RentalID, r.BikeID, m.ModelName, "
              << "       TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime) AS ElapsedSeconds, "
              << "       COALESCE(rh.HourlyRate, 5.00) AS HourlyRate "
              << "FROM RENTAL r "
              << "JOIN BIKE b ON r.BikeID = b.BikeID "
              << "JOIN MODEL m ON b.ModelID = m.ModelID "
              << "LEFT JOIN RATE_HISTORY rh ON m.ModelID = rh.ModelID AND rh.EndDate IS NULL "
              << "WHERE r.UserID = " << userID << " AND r.EndTime IS NOT NULL "
              << "ORDER BY r.EndTime DESC;";
        mysqlpp::StoreQueryResult result = query.store();
        if (result && !result.empty()) {
            summary.totalCompletedRides = static_cast<int>(result.size());
            summary.hasLastRide = true;
            summary.lastBikeID = static_cast<int>(result[0]["BikeID"]);
            summary.lastModelName = std::string(result[0]["ModelName"]);
            long long elapsedSec = static_cast<long long>(result[0]["ElapsedSeconds"]);
            int mins = static_cast<int>((elapsedSec + 59) / 60);
            if (mins < 1) mins = 1;
            summary.lastMinutes = mins;
            double hourlyRate = static_cast<double>(result[0]["HourlyRate"]);
            double standardFee = (mins / 60.0) * hourlyRate;
            summary.lastFee = (role == 'S')
                              ? (standardFee * (1.0 - (Settings::discount / 100.0)))
                              : standardFee;
        }
    } catch (const mysqlpp::Exception&) {
        // Fallback silently
    }
    return summary;
}
