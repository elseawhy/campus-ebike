#include "query/Query.h"
#include <iomanip>

mysqlpp::StoreQueryResult Query::getActiveRepairForStaff(Database& db, int staffID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT r.RepairID, r.BikeID, m.ModelName, l.LocationName, b.State, "
          << "       r.DateReported, r.Description, r.RepairCost "
          << "FROM REPAIR r "
          << "JOIN BIKE b ON r.BikeID = b.BikeID "
          << "JOIN MODEL m ON b.ModelID = m.ModelID "
          << "JOIN LOCATION l ON b.LocationID = l.LocationID "
          << "WHERE r.UserID = " << staffID << " AND r.DateFixed IS NULL "
          << "LIMIT 1;";
    return query.store();
}

void Query::updateRepairCost(Database& db, int repairID, double cost) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE REPAIR SET RepairCost = " << std::fixed << std::setprecision(2) << cost
          << " WHERE RepairID = " << repairID << ";";
    query.execute();
}

void Query::completeRepair(Database& db, int repairID, int bikeID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE REPAIR SET DateFixed = NOW() WHERE RepairID = " << repairID << ";";
    query.execute();

    query.reset();
    query << "UPDATE BIKE SET State = 'A' WHERE BikeID = " << bikeID << ";";
    query.execute();
}

mysqlpp::StoreQueryResult Query::getDamagedBikesByStation(Database& db, int stationID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT b.BikeID AS 'Bike ID', "
          << "       m.ModelName AS 'Model Name', "
          << "       COALESCE(r.Description, 'Awaiting inspection') AS 'Reported Issue', "
          << "       COALESCE(r.RepairID, 0) AS RawRepairID "
          << "FROM BIKE b "
          << "JOIN MODEL m ON b.ModelID = m.ModelID "
          << "LEFT JOIN REPAIR r ON b.BikeID = r.BikeID AND r.DateFixed IS NULL "
          << "WHERE b.LocationID = " << stationID << " AND b.State = 'D' "
          << "ORDER BY b.BikeID ASC;";
    return query.store();
}

void Query::assignExistingRepair(Database& db, int repairID, int staffID, int bikeID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE REPAIR SET UserID = " << staffID
          << " WHERE RepairID = " << repairID << ";";
    query.execute();

    query.reset();
    query << "UPDATE BIKE SET State = 'R' WHERE BikeID = " << bikeID << ";";
    query.execute();
}

void Query::createNewRepair(Database& db, int staffID, int bikeID, const std::string& desc) {
    std::string finalDesc = desc.empty() ? "Damaged bike undergoing maintenance." : desc;

    mysqlpp::Query query = db.getConnection().query();
    query << "INSERT INTO REPAIR (UserID, BikeID, Description, DateReported) "
          << "VALUES (" << staffID << ", " << bikeID << ", "
          << mysqlpp::quote << finalDesc << ", NOW());";
    query.execute();

    query.reset();
    query << "UPDATE BIKE SET State = 'R' WHERE BikeID = " << bikeID << ";";
    query.execute();
}
