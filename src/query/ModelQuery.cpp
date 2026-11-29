#include "query/Query.h"

// List all bike models alongside their currently active hourly rate
mysqlpp::StoreQueryResult Query::getAllModelsWithRates(Database& db) {
    return db.getConnection().query(R"(
        SELECT m.ModelID AS 'Model ID',
               m.ModelName AS 'Model Name',
               CONCAT('RM ', FORMAT(COALESCE(r.HourlyRate, 0.00), 2)) AS 'Rate (RM/hr)',
               COALESCE(DATE_FORMAT(r.StartDate, '%Y-%m-%d'), 'N/A') AS 'Effective Date',
               COALESCE(r.HourlyRate, 0.00) AS RawHourlyRate
        FROM MODEL m
        LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL
        ORDER BY m.ModelID ASC;
    )").store();
}

// Fetch model metadata and current hourly rate for a specific model ID
mysqlpp::StoreQueryResult Query::getModelDetails(Database& db, int modelID) {
    return db.getConnection().query(
        "SELECT m.ModelID, m.ModelName, COALESCE(r.HourlyRate, 0.00) AS HourlyRate, r.StartDate "
        "FROM MODEL m LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL "
        "WHERE m.ModelID = " + std::to_string(modelID) + ";"
    ).store();
}

// Check if a model name already exists
bool Query::modelExists(Database& db, const std::string& modelName) {
    mysqlpp::Query query = db.getConnection().query(
        "SELECT ModelID FROM MODEL WHERE ModelName = %0q;");
    query.parse();
    return !query.store(modelName).empty();
}

// Create a new bike model and its initial active hourly rate entry atomically
int Query::addModelWithRate(Database& db, const std::string& modelName, double hourlyRate) {
    mysqlpp::Transaction transaction(db.getConnection());

    mysqlpp::Query modelQuery = db.getConnection().query(
        "INSERT INTO MODEL (ModelName) VALUES (%0q);");
    modelQuery.parse();
    int newModelID = static_cast<int>(modelQuery.execute(modelName).insert_id());

    mysqlpp::Query rateQuery = db.getConnection().query(
        "INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) VALUES (%0, %1, NOW(), NULL);");
    rateQuery.parse();
    rateQuery.execute(newModelID, hourlyRate);

    transaction.commit();
    return newModelID;
}

// Rename an existing bike model
void Query::updateModelName(Database& db, int modelID, const std::string& newName) {
    mysqlpp::Query query = db.getConnection().query(
        "UPDATE MODEL SET ModelName = %0q WHERE ModelID = %1;");
    query.parse();
    query.execute(newName, modelID);
}

// Close the previous active rate and insert a new active hourly rate atomically
void Query::updateHourlyRate(Database& db, int modelID, double newRate) {
    mysqlpp::Transaction transaction(db.getConnection());
    db.getConnection().query(
        "UPDATE RATE_HISTORY SET EndDate = NOW() WHERE ModelID = " + std::to_string(modelID) + " AND EndDate IS NULL;"
    ).execute();

    mysqlpp::Query query = db.getConnection().query(
        "INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) VALUES (%0, %1, NOW(), NULL);");
    query.parse();
    query.execute(modelID, newRate);
    transaction.commit();
}

// Fetch chronological pricing history formatted for tabular display
mysqlpp::StoreQueryResult Query::getRateHistory(Database& db, int modelID) {
    return db.getConnection().query(
        "SELECT RateID AS 'Rate ID', "
        "CONCAT('RM ', FORMAT(HourlyRate, 2)) AS 'Rate (RM/hr)', "
        "COALESCE(DATE_FORMAT(StartDate, '%Y-%m-%d %H:%i:%s'), 'N/A') AS 'Start Date', "
        "COALESCE(DATE_FORMAT(EndDate, '%Y-%m-%d %H:%i:%s'), 'Active Now') AS 'End Date' "
        "FROM RATE_HISTORY WHERE ModelID = " + std::to_string(modelID) + " ORDER BY StartDate DESC;"
    ).store();
}

// Count total bikes assigned to a model before allowing deletion
long long Query::countBikesUsingModel(Database& db, int modelID) {
    mysqlpp::StoreQueryResult result = db.getConnection().query(
        "SELECT COUNT(*) AS total FROM BIKE WHERE ModelID = " + std::to_string(modelID) + ";"
    ).store();
    return !result.empty() ? static_cast<long long>(result[0]["total"]) : 0;
}

// Permanently delete an unused bike model
void Query::deleteModel(Database& db, int modelID) {
    db.getConnection().query("DELETE FROM MODEL WHERE ModelID = " + std::to_string(modelID) + ";").execute();
}
