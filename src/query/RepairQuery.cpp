#include "query/Query.h"

// Fetch the single unfinished repair assigned to a staff member (if any)
mysqlpp::StoreQueryResult Query::getActiveRepairForStaff(Database& db, int staffID) {
    return db.getConnection().query(
        "SELECT r.RepairID, r.BikeID, m.ModelName, l.LocationName, b.State, "
        "r.DateReported, r.Description, r.RepairCost "
        "FROM REPAIR r JOIN BIKE b ON r.BikeID = b.BikeID "
        "JOIN MODEL m ON b.ModelID = m.ModelID "
        "JOIN LOCATION l ON b.LocationID = l.LocationID "
        "WHERE r.UserID = " + std::to_string(staffID) + " AND r.DateFixed IS NULL LIMIT 1;"
    ).store();
}

// Record or update the logged maintenance cost on a repair ticket
void Query::updateRepairCost(Database& db, int repairID, double cost) {
    mysqlpp::Query query = db.getConnection().query(
        "UPDATE REPAIR SET RepairCost = %0 WHERE RepairID = %1;");
    query.parse();
    query.execute(cost, repairID);
}

// Close a repair ticket and mark the bike Available again atomically
void Query::completeRepair(Database& db, int repairID, int bikeID) {
    mysqlpp::Transaction transaction(db.getConnection());
    mysqlpp::Query query = db.getConnection().query();
    query.execute("UPDATE REPAIR SET DateFixed = NOW() WHERE RepairID = " + std::to_string(repairID) + ";");
    query.execute("UPDATE BIKE SET State = 'A' WHERE BikeID = " + std::to_string(bikeID) + ";");
    transaction.commit();
}

// List damaged bikes ('D') at a location along with any open rider-reported issue description
mysqlpp::StoreQueryResult Query::getDamagedBikesByStation(Database& db, int stationID) {
    return db.getConnection().query(
        "SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', "
        "COALESCE(r.Description, 'Awaiting inspection') AS 'Reported Issue', "
        "COALESCE(r.RepairID, 0) AS RawRepairID "
        "FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
        "LEFT JOIN REPAIR r ON b.BikeID = r.BikeID AND r.DateFixed IS NULL "
        "WHERE b.LocationID = " + std::to_string(stationID) + " AND b.State = 'D' ORDER BY b.BikeID ASC;"
    ).store();
}

// Claim an existing rider-reported repair ticket for staff and put the bike Under Repair
void Query::assignExistingRepair(Database& db, int repairID, int staffID, int bikeID) {
    mysqlpp::Transaction transaction(db.getConnection());
    mysqlpp::Query query = db.getConnection().query();
    query.execute("UPDATE REPAIR SET UserID = " + std::to_string(staffID) + " WHERE RepairID = " + std::to_string(repairID) + ";");
    query.execute("UPDATE BIKE SET State = 'R' WHERE BikeID = " + std::to_string(bikeID) + ";");
    transaction.commit();
}

// Create a new repair ticket for a damaged bike and set the bike Under Repair
void Query::createNewRepair(Database& db, int staffID, int bikeID, const std::string& description) {
    mysqlpp::Transaction transaction(db.getConnection());
    mysqlpp::Query insertQuery = db.getConnection().query(
        "INSERT INTO REPAIR (UserID, BikeID, Description, DateReported) VALUES (%0, %1, %2q, NOW());");
    insertQuery.parse();
    insertQuery.execute(staffID, bikeID, description.empty() ? "Damaged bike undergoing maintenance." : description);
    db.getConnection().query("UPDATE BIKE SET State = 'R' WHERE BikeID = " + std::to_string(bikeID) + ";").execute();
    transaction.commit();
}
