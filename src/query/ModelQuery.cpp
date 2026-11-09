#include "query/Query.h"
#include <iomanip>

mysqlpp::StoreQueryResult Query::getAllModelsWithRates(Database& db) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT m.ModelID AS 'Model ID', "
          << "       m.ModelName AS 'Model Name', "
          << "       CONCAT('RM ', FORMAT(COALESCE(r.HourlyRate, 0.00), 2)) AS 'Rate (RM/hr)', "
          << "       COALESCE(DATE_FORMAT(r.StartDate, '%Y-%m-%d'), 'N/A') AS 'Effective Date', "
          << "       COALESCE(r.HourlyRate, 0.00) AS RawHourlyRate "
          << "FROM MODEL m "
          << "LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL "
          << "ORDER BY m.ModelID ASC;";
    return query.store();
}

mysqlpp::StoreQueryResult Query::getModelDetails(Database& db, int modelID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT m.ModelID, m.ModelName, "
          << "       COALESCE(r.HourlyRate, 0.00) AS HourlyRate, "
          << "       r.StartDate "
          << "FROM MODEL m "
          << "LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL "
          << "WHERE m.ModelID = " << modelID << ";";
    return query.store();
}

bool Query::modelExists(Database& db, const std::string& modelName) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT ModelID FROM MODEL WHERE ModelName = " << mysqlpp::quote << modelName << ";";
    mysqlpp::StoreQueryResult res = query.store();
    return (res && !res.empty());
}

int Query::addModelWithRate(Database& db, const std::string& modelName, double hourlyRate) {
    mysqlpp::Query query = db.getConnection().query();
    query << "INSERT INTO MODEL (ModelName) VALUES (" << mysqlpp::quote << modelName << ");";
    query.execute();

    int newModelID = static_cast<int>(query.insert_id());

    query.reset();
    query << "INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) "
          << "VALUES (" << newModelID << ", " << std::fixed << std::setprecision(2) << hourlyRate
          << ", NOW(), NULL);";
    query.execute();

    return newModelID;
}

void Query::updateModelName(Database& db, int modelID, const std::string& newName) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE MODEL SET ModelName = " << mysqlpp::quote << newName
          << " WHERE ModelID = " << modelID << ";";
    query.execute();
}

void Query::updateHourlyRate(Database& db, int modelID, double newRate) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE RATE_HISTORY SET EndDate = NOW() "
          << "WHERE ModelID = " << modelID << " AND EndDate IS NULL;";
    query.execute();

    query.reset();
    query << "INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) "
          << "VALUES (" << modelID << ", " << std::fixed << std::setprecision(2) << newRate
          << ", NOW(), NULL);";
    query.execute();
}

mysqlpp::StoreQueryResult Query::getRateHistory(Database& db, int modelID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT RateID, HourlyRate, StartDate, EndDate "
          << "FROM RATE_HISTORY WHERE ModelID = " << modelID << " "
          << "ORDER BY StartDate DESC;";
    return query.store();
}

long long Query::countBikesUsingModel(Database& db, int modelID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT COUNT(*) AS total FROM BIKE WHERE ModelID = " << modelID << ";";
    mysqlpp::StoreQueryResult res = query.store();
    long long count = 0;
    if (res && !res.empty()) {
        count = static_cast<long long>(res[0]["total"]);
    }
    return count;
}

void Query::deleteModel(Database& db, int modelID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "DELETE FROM MODEL WHERE ModelID = " << modelID << ";";
    query.execute();
}
