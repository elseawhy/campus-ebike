#include "query/Query.h"

// Fetch the single unfinished repair assigned to a staff member (if any)
mysqlpp::StoreQueryResult Query::getActiveRepairForStaff(Database& db, int staffID) {
    mysqlpp::Query query = db.getConnection().query(R"(
        SELECT r.RepairID, r.BikeID, m.ModelName, l.LocationName, b.State,
               r.DateReported, r.Description, r.RepairCost
        FROM REPAIR r
        JOIN BIKE b ON r.BikeID = b.BikeID
        JOIN MODEL m ON b.ModelID = m.ModelID
        JOIN LOCATION l ON b.LocationID = l.LocationID
        WHERE r.UserID = %0 AND r.DateFixed IS NULL
        LIMIT 1;
    )");
    query.parse();
    return query.store(staffID);
}

// Record or update the logged maintenance cost on a repair ticket
void Query::updateRepairCost(Database& db, int repairID, double cost) {
    mysqlpp::Query query = db.getConnection().query(
        "UPDATE REPAIR SET RepairCost = %0 WHERE RepairID = %1;");
    query.parse();
    query.execute(cost, repairID);
}

// Close a repair ticket and mark the bike Available again
void Query::completeRepair(Database& db, int repairID, int bikeID) {
    mysqlpp::Query query = db.getConnection().query();
    // Mark repair ticket fixed now
    query.execute("UPDATE REPAIR SET DateFixed = NOW() WHERE RepairID = " + std::to_string(repairID) + ";");
    // Restore bike state to Available ('A')
    query.execute("UPDATE BIKE SET State = 'A' WHERE BikeID = " + std::to_string(bikeID) + ";");
}

// List damaged bikes ('D') at a location along with any open rider-reported issue description
mysqlpp::StoreQueryResult Query::getDamagedBikesByStation(Database& db, int stationID) {
    mysqlpp::Query query = db.getConnection().query(R"(
        SELECT b.BikeID AS 'Bike ID',
               m.ModelName AS 'Model Name',
               COALESCE(r.Description, 'Awaiting inspection') AS 'Reported Issue',
               COALESCE(r.RepairID, 0) AS RawRepairID
        FROM BIKE b
        JOIN MODEL m ON b.ModelID = m.ModelID
        LEFT JOIN REPAIR r ON b.BikeID = r.BikeID AND r.DateFixed IS NULL
        WHERE b.LocationID = %0 AND b.State = 'D'
        ORDER BY b.BikeID ASC;
    )");
    query.parse();
    return query.store(stationID);
}

// Claim an existing rider-reported repair ticket for staff and put the bike Under Repair
void Query::assignExistingRepair(Database& db, int repairID, int staffID, int bikeID) {
    mysqlpp::Query query = db.getConnection().query();
    // Reassign ticket ownership from reporter to the technician
    query.execute(
        "UPDATE REPAIR SET UserID = " + std::to_string(staffID) +
        " WHERE RepairID = " + std::to_string(repairID) + ";");
    // Transition bike from Damaged ('D') to Under Repair ('R')
    query.execute("UPDATE BIKE SET State = 'R' WHERE BikeID = " + std::to_string(bikeID) + ";");
}

// Create a new repair ticket for a damaged bike and set the bike Under Repair
void Query::createNewRepair(Database& db, int staffID, int bikeID, const std::string& desc) {
    // Insert new repair ticket owned by staff
    mysqlpp::Query insertQuery = db.getConnection().query(R"(
        INSERT INTO REPAIR (UserID, BikeID, Description, DateReported)
        VALUES (%0, %1, %2q, NOW());
    )");
    insertQuery.parse();
    insertQuery.execute(staffID, bikeID, desc.empty() ? "Damaged bike undergoing maintenance." : desc);

    // Transition bike from Damaged ('D') to Under Repair ('R')
    db.getConnection().query("UPDATE BIKE SET State = 'R' WHERE BikeID = " + std::to_string(bikeID) + ";").execute();
}
