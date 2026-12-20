#include "Query.h"

using namespace std;

// --- Shared SQL Fragments ---

static const char* stateCaseSql =
    "CASE b.State "
    "WHEN 'A' THEN 'Available' WHEN 'I' THEN 'In Use' WHEN 'L' THEN 'Low Battery' "
    "WHEN 'C' THEN 'Charging' WHEN 'D' THEN 'Damaged' WHEN 'R' THEN 'Under Repair' "
    "WHEN 'S' THEN 'Stolen' WHEN 'X' THEN 'Disposed' ELSE b.State END";

static const char* passwordMatchSql =
    "Password = CONCAT(SUBSTRING_INDEX(Password, ':', 1), ':', SHA2(CONCAT(SUBSTRING_INDEX(Password, ':', 1), %1q), 256))";

static string saltedHashSql(const string& placeholder) {
    return "(SELECT CONCAT(salt, ':', SHA2(CONCAT(salt, " + placeholder + "), 256)) FROM (SELECT LOWER(SUBSTRING(SHA2(CONCAT(UUID(), RAND(), CONNECTION_ID()), 256), 1, 32)) AS salt) t)";
}

static const char* effectiveRateSql =
    "COALESCE(rh_snap.HourlyRate, "
    "(SELECT rh.HourlyRate FROM RATE_HISTORY rh "
    "WHERE rh.ModelID = b.ModelID AND rh.StartDate <= r.StartTime "
    "ORDER BY rh.StartDate DESC, rh.RateID DESC LIMIT 1), "
    "(SELECT rh.HourlyRate FROM RATE_HISTORY rh "
    "WHERE rh.ModelID = b.ModelID AND rh.EndDate IS NULL "
    "ORDER BY rh.StartDate DESC, rh.RateID DESC LIMIT 1), "
    "0.00)";

static const char* payBasisPointsSql = "(10000 - ROUND(COALESCE(dh.DiscountPercent, 0.00) * 100))";

static string billableMinutesSql(const char* secondsExpr) {
    return string("GREATEST(1, (") + secondsExpr + " + 59) DIV 60)";
}

static string billedAmountSql(const string& minutesExpr, const char* rateExpr, const char* basisPointsExpr) {
    return "(((" + minutesExpr + ") * ROUND((" + rateExpr + ") * 100) * (" + basisPointsExpr + ") + 300000) DIV 600000) / 100";
}

static const char* rentalPricingJoinSql =
    "FROM RENTAL r JOIN USER u ON r.UserID = u.UserID "
    "JOIN BIKE b ON r.BikeID = b.BikeID JOIN MODEL m ON b.ModelID = m.ModelID "
    "LEFT JOIN RATE_HISTORY rh_snap ON r.RateID = rh_snap.RateID "
    "LEFT JOIN DISCOUNT_HISTORY dh ON r.DiscountID = dh.DiscountID ";

static int rowInt(const mysqlpp::Row& row, const char* column) {
    return static_cast<int>(row[column]);
}

static int lockLocationCounts(Database& db, int locationID, int& outParked) {
    mysqlpp::StoreQueryResult locationResult = db.store(
        "SELECT Capacity FROM LOCATION WHERE LocationID = %0 FOR UPDATE;", locationID);
    if (locationResult.empty()) return -1;
    mysqlpp::StoreQueryResult countResult = db.store(
        "SELECT COUNT(*) AS ParkedBikes FROM BIKE WHERE LocationID = %0 AND State NOT IN ('I', 'S', 'X') FOR UPDATE;",
        locationID);
    outParked = countResult.empty() ? 0 : rowInt(countResult[0], "ParkedBikes");
    return rowInt(locationResult[0], "Capacity");
}

static int checkLocationFreeSlots(Database& db, int locationID, int requiredSlots) {
    int parked = 0;
    int capacity = lockLocationCounts(db, locationID, parked);
    return (capacity < 0) ? -2 : ((capacity - parked >= requiredSlots) ? 1 : -1);
}

// --- User Queries ---

mysqlpp::StoreQueryResult Query::authenticate(Database& db, const string& username, const string& password) {
    return db.store(
        string("SELECT UserID, Name, Role, DATE_FORMAT(DeletionDate, '%%Y-%%m-%%d %%H:%%i') AS DeletionDate, "
               "COALESCE(DeletionReason, 'No reason provided') AS DeletionReason FROM USER WHERE Username = %0q AND ")
        + passwordMatchSql + ";",
        username, password);
}

void Query::createUser(Database& db, const string& name, const string& email, const string& username,
                       const string& phone, const string& password, char role) {
    db.execute(
        "INSERT INTO USER (Name, Email, Username, PhoneNumber, Password, Role) "
        "VALUES (%0q, %1q, %2q, %3q, " + saltedHashSql("%4q") + ", %5q);",
        name, email, username, phone, password, role);
}

bool Query::updateUserPassword(Database& db, int userID, const string& password) {
    return db.execute(
        "UPDATE USER SET Password = " + saltedHashSql("%0q") + " WHERE UserID = %1 AND DeletionDate IS NULL;",
        password, userID).rows() > 0;
}

static bool canModifyPrivilegedRole(Database& db, int userID, char targetRole, bool rejectStudent = false) {
    mysqlpp::StoreQueryResult userRow = db.store(
        "SELECT Role FROM USER WHERE UserID = %0 AND DeletionDate IS NULL FOR UPDATE;", userID);
    if (userRow.empty()) return false;
    char currentRole = userRow[0]["Role"].at(0);
    if (rejectStudent && currentRole == 'S') return false;
    return !(currentRole == 'A' && targetRole != 'A' &&
             db.store("SELECT UserID FROM USER WHERE Role = 'A' AND DeletionDate IS NULL AND UserID != %0 LIMIT 1 FOR UPDATE;",
                      userID).empty());
}

bool Query::updateUserRole(Database& db, int userID, char newRole, int& outReleasedRepairs) {
    outReleasedRepairs = 0;
    if (newRole == 'S') return false;
    mysqlpp::Transaction transaction(db.getConnection());
    if (!canModifyPrivilegedRole(db, userID, newRole, true)) return false;
    if (db.execute(
            "UPDATE USER SET Role = %0q WHERE UserID = %1 AND DeletionDate IS NULL AND Role != 'S';",
            newRole, userID).rows() == 0) {
        return false;
    }
    if (newRole == 'N') {
        db.execute(
            "UPDATE BIKE b JOIN REPAIR r ON b.BikeID = r.BikeID "
            "SET b.State = 'D' "
            "WHERE r.UserID = %0 AND r.DateFixed IS NULL AND b.State = 'R';",
            userID);
        outReleasedRepairs = static_cast<int>(db.execute(
            "DELETE FROM REPAIR WHERE UserID = %0 AND DateFixed IS NULL;",
            userID).rows());
    }
    transaction.commit();
    return true;
}

bool Query::deleteUser(Database& db, int userID, const string& reason) {
    mysqlpp::Transaction transaction(db.getConnection());
    if (!canModifyPrivilegedRole(db, userID, '\0')) return false;
    if (db.execute(
            "UPDATE USER SET DeletionReason = %0q, DeletionDate = NOW() "
            "WHERE UserID = %1 AND DeletionDate IS NULL "
            "AND NOT EXISTS (SELECT 1 FROM RENTAL WHERE UserID = %1 AND EndTime IS NULL) "
            "AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE UserID = %1 AND DateFixed IS NULL);",
            reason, userID).rows() == 0) {
        return false;
    }
    transaction.commit();
    return true;
}

bool Query::isSessionValid(Database& db, int userID, char requiredRole) {
    return !db.store(
        string("SELECT 1 FROM USER WHERE UserID = %0 AND DeletionDate IS NULL")
        + (requiredRole == 'A' ? " AND Role = 'A';"
           : (requiredRole == 'E' ? " AND Role IN ('E', 'A');" : ";")),
        userID).empty();
}

bool Query::verifyPassword(Database& db, int userID, const string& password) {
    return !db.store(string("SELECT UserID FROM USER WHERE UserID = %0 AND DeletionDate IS NULL AND ") + passwordMatchSql + ";", userID, password).empty();
}

// --- Model & Pricing Queries ---

int Query::addModelWithRate(Database& db, const string& modelName, double hourlyRate) {
    mysqlpp::Transaction transaction(db.getConnection());
    int newModelID = static_cast<int>(db.execute("INSERT INTO MODEL (ModelName) VALUES (%0q);", modelName).insert_id());
    db.execute("INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) VALUES (%0, %1, NOW(), NULL);",
               newModelID, hourlyRate);
    transaction.commit();
    return newModelID;
}

static string currentServerTimestamp(Database& db) {
    return string(db.store("SELECT NOW() AS CurrentTime;")[0]["CurrentTime"]);
}

bool Query::updateHourlyRate(Database& db, int modelID, double newRate) {
    mysqlpp::Transaction transaction(db.getConnection());
    if (db.store("SELECT ModelID FROM MODEL WHERE ModelID = %0 FOR UPDATE;", modelID).empty()) return false;
    string changeTime = currentServerTimestamp(db);
    db.execute("UPDATE RATE_HISTORY SET EndDate = %0q WHERE ModelID = %1 AND EndDate IS NULL;",
               changeTime, modelID);
    db.execute("INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) VALUES (%0, %1, %2q, NULL);",
               modelID, newRate, changeTime);
    transaction.commit();
    return true;
}

double Query::getActiveDiscount(Database& db) {
    mysqlpp::StoreQueryResult result = db.store(
        "SELECT DiscountPercent FROM DISCOUNT_HISTORY WHERE EndDate IS NULL ORDER BY StartDate DESC, DiscountID DESC LIMIT 1;");
    return result.empty() ? 0.0 : static_cast<double>(result[0]["DiscountPercent"]);
}

void Query::updateStudentDiscount(Database& db, double newDiscount) {
    mysqlpp::Transaction transaction(db.getConnection());
    db.store("SELECT DiscountID FROM DISCOUNT_HISTORY WHERE EndDate IS NULL FOR UPDATE;");
    string changeTime = currentServerTimestamp(db);
    db.execute("UPDATE DISCOUNT_HISTORY SET EndDate = %0q WHERE EndDate IS NULL;", changeTime);
    db.execute("INSERT INTO DISCOUNT_HISTORY (DiscountPercent, StartDate, EndDate) VALUES (%0, %1q, NULL);",
               newDiscount, changeTime);
    transaction.commit();
}

// --- Bike Fleet & Location Queries ---

BikeDashboardStats Query::getBikeDashboardStats(Database& db, bool includeUsers, int userID,
                                                 bool includeRepair, bool includeLocations, bool includeRental) {
    BikeDashboardStats stats;
    bool fetchRental = (userID > 0 && includeRental);
    bool fetchRepair = (userID > 0 && includeRepair);
    string sql = string("SELECT b.*") + (includeLocations ? ", l.*" : "") + (includeUsers ? ", u.*" : "")
               + (fetchRental ? (", (SELECT BikeID FROM RENTAL WHERE UserID = " + to_string(userID) + " AND EndTime IS NULL ORDER BY StartTime DESC, RentalID DESC LIMIT 1) AS activeRentalBikeID") : "")
               + (fetchRepair ? ", rep.activeRepairBikeID, rep.activeRepairModel" : "")
               + " FROM (SELECT "
                 "COUNT(State = 'A' OR NULL) AS availableCount, "
                 "COUNT(State = 'I' OR NULL) AS inUseCount, "
                 "COUNT(State = 'L' OR NULL) AS lowBattery, "
                 "COUNT(State = 'C' OR NULL) AS charging, "
                 "COUNT(State = 'D' OR NULL) AS damagedCount, "
                 "COUNT(State = 'R' OR NULL) AS repairCount, "
                 "COUNT(State = 'S' OR NULL) AS stolenCount, "
                 "COUNT(State = 'X' OR NULL) AS disposedCount FROM BIKE) b"
               + (includeLocations ? " CROSS JOIN (SELECT COUNT(*) AS totalLocations, COALESCE(SUM(Capacity), 0) AS totalCapacity FROM LOCATION) l" : "");
    if (includeUsers) {
        sql += " CROSS JOIN (SELECT COUNT(Role = 'S' OR NULL) AS studentCount, "
               "COUNT(Role = 'N' OR NULL) AS nonStudentCount, "
               "COUNT(Role = 'E' OR NULL) AS staffCount, "
               "COUNT(Role = 'A' OR NULL) AS adminCount FROM USER WHERE DeletionDate IS NULL) u";
    }
    if (fetchRepair) {
        sql += " LEFT JOIN (SELECT r.BikeID AS activeRepairBikeID, m.ModelName AS activeRepairModel "
               "FROM REPAIR r JOIN BIKE bk ON r.BikeID = bk.BikeID JOIN MODEL m ON bk.ModelID = m.ModelID "
               "WHERE r.UserID = " + to_string(userID) + " AND r.DateFixed IS NULL ORDER BY r.DateReported DESC, r.RepairID DESC LIMIT 1) rep ON 1 = 1";
    }

    mysqlpp::StoreQueryResult result = db.store(sql + ";");
    if (result.empty()) return stats;
    const mysqlpp::Row& row = result[0];
    stats.availableCount  = rowInt(row, "availableCount");
    stats.inUseCount      = rowInt(row, "inUseCount");
    stats.lowBatteryCount = rowInt(row, "lowBattery");
    stats.chargingCount   = rowInt(row, "charging");
    stats.damagedCount    = rowInt(row, "damagedCount");
    stats.repairCount     = rowInt(row, "repairCount");
    stats.stolenCount     = rowInt(row, "stolenCount");
    stats.disposedCount   = rowInt(row, "disposedCount");
    stats.totalBikes      = stats.availableCount + stats.inUseCount + stats.lowBatteryCount
                          + stats.chargingCount + stats.damagedCount + stats.repairCount;
    if (includeLocations) { stats.totalLocations = rowInt(row, "totalLocations"); stats.totalCapacity = rowInt(row, "totalCapacity"); }
    if (includeUsers) {
        stats.studentCount = rowInt(row, "studentCount"); stats.nonStudentCount = rowInt(row, "nonStudentCount");
        stats.staffCount   = rowInt(row, "staffCount");   stats.adminCount      = rowInt(row, "adminCount");
        stats.activeUsers  = stats.studentCount + stats.nonStudentCount + stats.staffCount + stats.adminCount;
    }
    if (fetchRental && !row["activeRentalBikeID"].is_null()) stats.activeRentalBikeID = rowInt(row, "activeRentalBikeID");
    if (fetchRepair && !row["activeRepairBikeID"].is_null()) {
        stats.activeRepairBikeID = rowInt(row, "activeRepairBikeID");
        stats.activeRepairModel  = string(row["activeRepairModel"]);
    }
    return stats;
}

int Query::updateLocationCapacity(Database& db, int locationID, int newCapacity) {
    mysqlpp::Transaction transaction(db.getConnection());
    int parked = 0;
    if (lockLocationCounts(db, locationID, parked) < 0) return 0;
    if (newCapacity < parked) return -1;
    db.execute("UPDATE LOCATION SET Capacity = %0 WHERE LocationID = %1;", newCapacity, locationID);
    transaction.commit();
    return 1;
}

int Query::insertBikes(Database& db, int modelID, int locationID, int quantity) {
    if (quantity <= 0) return 0;
    mysqlpp::Transaction transaction(db.getConnection());
    int slotStatus = checkLocationFreeSlots(db, locationID, quantity);
    if (slotStatus < 0) return slotStatus;

    string row = "(" + to_string(modelID) + ", " + to_string(locationID) + ", 'A')";
    static constexpr int BATCH_SIZE = 500;
    int firstID = 0;
    for (int offset = 0; offset < quantity; offset += BATCH_SIZE) {
        int chunkCount = (quantity - offset < BATCH_SIZE) ? (quantity - offset) : BATCH_SIZE;
        string sql = "INSERT INTO BIKE (ModelID, LocationID, State) VALUES ";
        sql.reserve(sql.length() + static_cast<size_t>(chunkCount) * (row.length() + 2) + 2);
        for (int index = 0; index < chunkCount; ++index) {
            if (index > 0) sql += ", ";
            sql += row;
        }
        int chunkFirstID = static_cast<int>(db.execute(sql + ";").insert_id());
        if (offset == 0) firstID = chunkFirstID;
    }
    transaction.commit();
    return firstID;
}

int Query::relocateBike(Database& db, int bikeID, int locationID) {
    mysqlpp::Transaction transaction(db.getConnection());
    int slotStatus = checkLocationFreeSlots(db, locationID, 1);
    if (slotStatus < 0) return slotStatus;
    if (db.execute(
            "UPDATE BIKE SET LocationID = %0 WHERE BikeID = %1 AND LocationID != %0 "
            "AND State NOT IN ('I', 'R', 'S', 'X') "
            "AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %1 AND DateFixed IS NULL);",
            locationID, bikeID).rows() == 0) {
        return 0;
    }
    transaction.commit();
    return 1;
}

int Query::recoverBike(Database& db, int bikeID, int locationID, char newState) {
    mysqlpp::Transaction transaction(db.getConnection());
    int slotStatus = checkLocationFreeSlots(db, locationID, 1);
    if (slotStatus < 0) return slotStatus;
    if (db.execute(
            "UPDATE BIKE SET State = %0q, LocationID = %1, DeletionReason = NULL, DeletionDate = NULL "
            "WHERE BikeID = %2 AND State = 'S';",
            newState, locationID, bikeID).rows() == 0) {
        return 0;
    }
    transaction.commit();
    return 1;
}

mysqlpp::StoreQueryResult Query::getStationBikes(Database& db, int stationID, bool availableOnly) {
    if (!availableOnly) {
        return db.store(
            string("SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', ") + stateCaseSql + " AS 'State' "
            "FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
            "WHERE b.LocationID = %0 AND b.State NOT IN ('I', 'S', 'X') ORDER BY b.BikeID ASC;",
            stationID);
    }
    return db.store(
        "SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', "
        "CONCAT('RM ', FORMAT(COALESCE(r.HourlyRate, 0.00), 2)) AS 'Rate (RM/hr)', "
        "COALESCE(r.HourlyRate, 0.00) AS RawHourlyRate "
        "FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
        "LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL "
        "WHERE b.LocationID = %0 AND b.State = 'A' ORDER BY b.BikeID ASC;",
        stationID);
}

mysqlpp::StoreQueryResult Query::getAllBikes(Database& db, bool includeDisposed) {
    return db.store(
        string("SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', "
               "l.LocationName AS 'Current Location', ") + stateCaseSql + " AS 'State', b.State AS RawState "
        "FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
        "JOIN LOCATION l ON b.LocationID = l.LocationID "
        + (!includeDisposed ? "WHERE b.State != 'X' " : "") +
        "ORDER BY CASE WHEN b.State = 'X' THEN 2 WHEN b.State = 'S' THEN 1 ELSE 0 END, b.BikeID ASC;");
}

// --- Repair Queries ---

bool Query::cancelRepair(Database& db, int repairID, int bikeID) {
    mysqlpp::Transaction transaction(db.getConnection());
    if (repairID > 0) {
        if (db.execute(
                "DELETE FROM REPAIR WHERE RepairID = %0 AND BikeID = %1 AND DateFixed IS NULL;",
                repairID, bikeID).rows() == 0) {
            return false;
        }
        db.execute("UPDATE BIKE SET State = 'D' WHERE BikeID = %0 AND State = 'R';", bikeID);
    } else if (db.execute(
            "UPDATE BIKE SET State = 'D' WHERE BikeID = %0 AND State = 'R' "
            "AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %0 AND DateFixed IS NULL);",
            bikeID).rows() == 0) {
        return false;
    }
    transaction.commit();
    return true;
}

bool Query::completeRepair(Database& db, int repairID, int bikeID) {
    mysqlpp::Transaction transaction(db.getConnection());
    if (db.execute(
            "UPDATE REPAIR SET DateFixed = NOW() "
            "WHERE RepairID = %0 AND BikeID = %1 AND DateFixed IS NULL AND RepairCost IS NOT NULL;",
            repairID, bikeID).rows() == 0 ||
        db.execute(
            "UPDATE BIKE SET State = 'A' WHERE BikeID = %0 AND State IN ('R', 'D');",
            bikeID).rows() == 0) {
        return false;
    }
    transaction.commit();
    return true;
}

int Query::startRepair(Database& db, int staffID, int bikeID, int existingRepairID, const string& description) {
    mysqlpp::Transaction transaction(db.getConnection());
    if (db.store(
            "SELECT UserID FROM USER WHERE UserID = %0 AND DeletionDate IS NULL AND Role IN ('E', 'A') FOR UPDATE;",
            staffID).empty()) {
        return -1;
    }
    if (db.execute(
            string("UPDATE BIKE SET State = 'R' WHERE BikeID = %0 AND State = 'D' "
                   "AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE UserID = %1 AND DateFixed IS NULL)")
            + (existingRepairID <= 0 ? " AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %0 AND DateFixed IS NULL);" : ";"),
            bikeID, staffID).rows() == 0) {
        return 0;
    }
    if (existingRepairID > 0) {
        if (db.execute(
                "UPDATE REPAIR SET UserID = %0 WHERE RepairID = %1 AND BikeID = %2 AND DateFixed IS NULL;",
                staffID, existingRepairID, bikeID).rows() == 0) {
            return 0;
        }
    } else {
        db.execute(
            "INSERT INTO REPAIR (UserID, BikeID, Description, DateReported) VALUES (%0, %1, %2q, NOW());",
            staffID, bikeID, description.empty() ? "Damaged bike undergoing maintenance." : description);
    }
    transaction.commit();
    return 1;
}

// --- Rental & Report Queries ---

mysqlpp::StoreQueryResult Query::getActiveRentalForUser(Database& db, int userID) {
    return db.store(
        string("SELECT r.RentalID, r.BikeID, r.DiscountID, r.StartTime, "
               "TIMESTAMPDIFF(SECOND, r.StartTime, NOW()) AS ElapsedSeconds, "
               "m.ModelName, l.LocationName, ") + effectiveRateSql + " AS HourlyRate, "
               "COALESCE(dh.DiscountPercent, 0.00) AS DiscountPercent "
        + rentalPricingJoinSql
        + "JOIN LOCATION l ON b.LocationID = l.LocationID "
          "WHERE r.UserID = %0 AND r.EndTime IS NULL ORDER BY r.StartTime DESC, r.RentalID DESC LIMIT 1;",
        userID);
}

int Query::createRental(Database& db, int userID, int bikeID) {
    mysqlpp::Transaction transaction(db.getConnection());
    mysqlpp::StoreQueryResult userResult = db.store(
        "SELECT Role FROM USER WHERE UserID = %0 AND DeletionDate IS NULL FOR UPDATE;", userID);
    if (userResult.empty()) return -1;

    if (db.execute(
            "UPDATE BIKE SET State = 'I' WHERE BikeID = %0 AND State = 'A' "
            "AND NOT EXISTS (SELECT 1 FROM RENTAL WHERE UserID = %1 AND EndTime IS NULL);",
            bikeID, userID).rows() == 0) {
        return 0;
    }
    int newRentalID = static_cast<int>(db.execute(
        "INSERT INTO RENTAL (UserID, BikeID, DiscountID, RateID, StartTime) VALUES (%0, %1, "
        + string(userResult[0]["Role"].at(0) == 'S'
                 ? "(SELECT DiscountID FROM DISCOUNT_HISTORY WHERE EndDate IS NULL ORDER BY StartDate DESC, DiscountID DESC LIMIT 1)"
                 : "NULL")
        + ", (SELECT rh.RateID FROM BIKE b JOIN RATE_HISTORY rh ON b.ModelID = rh.ModelID "
          "WHERE b.BikeID = %1 AND rh.EndDate IS NULL ORDER BY rh.StartDate DESC, rh.RateID DESC LIMIT 1), NOW());",
        userID, bikeID).insert_id());
    transaction.commit();
    return newRentalID;
}

int Query::returnBike(Database& db, int rentalID, int bikeID, int dropOffStationID, long long* outElapsedSeconds) {
    mysqlpp::Transaction transaction(db.getConnection());
    int slotStatus = checkLocationFreeSlots(db, dropOffStationID, 1);
    if (slotStatus < 0) return slotStatus;
    if (db.execute(
            "UPDATE RENTAL SET EndTime = NOW() WHERE RentalID = %0 AND BikeID = %1 AND EndTime IS NULL;",
            rentalID, bikeID).rows() == 0 ||
        db.execute(
            "UPDATE BIKE SET LocationID = %0, State = 'L' WHERE BikeID = %1 AND State = 'I';",
            dropOffStationID, bikeID).rows() == 0) {
        return 0;
    }
    if (outElapsedSeconds != nullptr) {
        mysqlpp::StoreQueryResult elapsed = db.store(
            "SELECT TIMESTAMPDIFF(SECOND, StartTime, EndTime) AS ElapsedSeconds FROM RENTAL WHERE RentalID = %0;",
            rentalID);
        *outElapsedSeconds = elapsed.empty() ? 0 : static_cast<long long>(elapsed[0]["ElapsedSeconds"]);
    }
    transaction.commit();
    return 1;
}

int Query::markBikeStolen(Database& db, int rentalID, int bikeID, int offenderUserID,
                          bool banUser, bool allowBanPrivileged, long long minSeconds) {
    mysqlpp::Transaction transaction(db.getConnection());
    if (db.execute(
            "UPDATE RENTAL r JOIN BIKE b ON r.BikeID = b.BikeID "
            "SET r.EndTime = NOW(), r.IsStolen = 1, b.State = 'S', b.DeletionReason = NULL, b.DeletionDate = NOW() "
            "WHERE r.RentalID = %0 AND r.BikeID = %1 AND r.EndTime IS NULL AND b.State = 'I' "
            "AND TIMESTAMPDIFF(SECOND, r.StartTime, NOW()) >= %2;",
            rentalID, bikeID, minSeconds).rows() == 0) {
        return 0;
    }
    bool banned = false;
    if (banUser && canModifyPrivilegedRole(db, offenderUserID, '\0')) {
        banned = db.execute(
            string("UPDATE USER SET DeletionReason = %0q, DeletionDate = NOW() "
                   "WHERE UserID = %1 AND DeletionDate IS NULL "
                   "AND NOT EXISTS (SELECT 1 FROM RENTAL WHERE UserID = %1 AND EndTime IS NULL) "
                   "AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE UserID = %1 AND DateFixed IS NULL)")
            + (allowBanPrivileged ? ";" : " AND Role NOT IN ('E', 'A');"),
            "Banned for stealing Bike #" + to_string(bikeID) + " (Rental #" + to_string(rentalID) + ")",
            offenderUserID).rows() > 0;
    }
    transaction.commit();
    return banned ? 2 : 1;
}

mysqlpp::StoreQueryResult Query::getRentalHistory(Database& db, int userID) {
    string sql = "SELECT t.RentalID AS 'Rental ID', ";
    if (userID <= 0) sql += "t.RiderUsername AS 'Rider', ";
    sql += "CONCAT('#', t.BikeID, ' ', t.ModelName) AS 'Bike', "
           "DATE_FORMAT(t.StartTime, '%%Y-%%m-%%d %%H:%%i') AS 'Start Time', ";
    if (userID > 0) sql += "COALESCE(DATE_FORMAT(t.EndTime, '%%Y-%%m-%%d %%H:%%i'), '-') AS 'End Time', ";
    sql += "CONCAT(t.BillableMinutes, ' min') AS 'Duration', "
           "CASE WHEN t.IsStolen THEN 'RM 0.00' ELSE CONCAT('RM ', FORMAT("
           + billedAmountSql("t.BillableMinutes", "t.HourlyRate", "t.PayBasisPoints") + ", 2)) END AS 'Total', "
           "CASE WHEN t.EndTime IS NULL THEN 'Active' WHEN t.IsStolen THEN 'Stolen' ELSE 'Completed' END AS 'Status', ";
    if (userID <= 0) sql += "t.RiderName, ";
    sql += "t.DiscountID, t.DiscountPercent, t.IsStolen, t.RiderRole, t.BikeID AS RawBikeID, t.ModelName AS RawModelName, "
           "DATE_FORMAT(t.StartTime, '%%Y-%%m-%%d %%H:%%i:%%s') AS FullStartTime, "
           "DATE_FORMAT(t.EndTime, '%%Y-%%m-%%d %%H:%%i:%%s') AS FullEndTime, "
           "t.ElapsedSeconds, t.HourlyRate FROM ("
           "SELECT r.RentalID, r.BikeID, r.DiscountID, r.StartTime, r.EndTime, r.IsStolen, "
           "u.Name AS RiderName, u.Username AS RiderUsername, u.Role AS RiderRole, m.ModelName, "
           "TIMESTAMPDIFF(SECOND, r.StartTime, COALESCE(r.EndTime, NOW())) AS ElapsedSeconds, "
           + billableMinutesSql("TIMESTAMPDIFF(SECOND, r.StartTime, COALESCE(r.EndTime, NOW()))") + " AS BillableMinutes, "
           + effectiveRateSql + " AS HourlyRate, " + payBasisPointsSql + " AS PayBasisPoints, "
           "COALESCE(dh.DiscountPercent, 0.00) AS DiscountPercent "
           + rentalPricingJoinSql
           + "WHERE (%0 <= 0 OR r.UserID = %0)) t "
           "ORDER BY (t.EndTime IS NULL) DESC, t.StartTime DESC, t.RentalID DESC;";
    return db.store(sql, userID);
}

mysqlpp::StoreQueryResult Query::getRentalDetails(Database& db, int rentalID) {
    return db.store(
        string("SELECT r.UserID AS RawUserID, u.Name AS RiderName, u.Username AS Rider, u.Role AS RiderRole, "
               "r.BikeID AS RawBikeID, m.ModelName AS RawModelName, l.LocationName AS CurrentLocation, "
               "r.DiscountID, COALESCE(dh.DiscountPercent, 0.00) AS DiscountPercent, r.IsStolen, "
               "DATE_FORMAT(r.StartTime, '%%Y-%%m-%%d %%H:%%i:%%s') AS FullStartTime, "
               "DATE_FORMAT(r.EndTime, '%%Y-%%m-%%d %%H:%%i:%%s') AS FullEndTime, "
               "TIMESTAMPDIFF(SECOND, r.StartTime, COALESCE(r.EndTime, NOW())) AS ElapsedSeconds, ")
        + effectiveRateSql + " AS HourlyRate, "
        "(SELECT COUNT(*) FROM REPAIR WHERE UserID = r.UserID AND DateFixed IS NULL) AS RiderOpenRepairs "
        + rentalPricingJoinSql
        + "JOIN LOCATION l ON b.LocationID = l.LocationID "
          "WHERE r.RentalID = %0;",
        rentalID);
}

UserRentalSummary Query::getUserRentalSummary(Database& db, int userID) {
    UserRentalSummary summary;
    mysqlpp::StoreQueryResult result = db.store(
        "SELECT "
        "(SELECT COUNT(*) FROM RENTAL WHERE UserID = %0 AND EndTime IS NOT NULL AND IsStolen = 0) AS TotalTrips, "
        "(SELECT COUNT(*) FROM BIKE WHERE State = 'A') AS AvailableBikes, "
        "(SELECT COUNT(*) FROM LOCATION) AS TotalLocations, "
        "lastRide.BikeID, lastRide.ModelName, lastRide.ElapsedSeconds, lastRide.HourlyRate, "
        "lastRide.DiscountPercent "
        "FROM (SELECT 1 AS id) anchor LEFT JOIN ("
        "SELECT r.BikeID, m.ModelName, TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime) AS ElapsedSeconds, "
        + string(effectiveRateSql) + " AS HourlyRate, "
        "COALESCE(dh.DiscountPercent, 0.00) AS DiscountPercent "
        + rentalPricingJoinSql
        + "WHERE r.UserID = %0 AND r.EndTime IS NOT NULL AND r.IsStolen = 0 "
        "ORDER BY r.EndTime DESC, r.RentalID DESC LIMIT 1"
        ") lastRide ON 1 = 1;",
        userID);
    if (result.empty()) return summary;
    const mysqlpp::Row& row = result[0];
    summary.totalCompletedRides = rowInt(row, "TotalTrips");
    summary.availableBikes = rowInt(row, "AvailableBikes");
    summary.totalLocations = rowInt(row, "TotalLocations");
    if (!row["BikeID"].is_null()) {
        summary.hasLastRide = true;
        summary.lastBikeID = rowInt(row, "BikeID");
        summary.lastModelName = string(row["ModelName"]);
        summary.lastElapsedSeconds = static_cast<long long>(row["ElapsedSeconds"]);
        summary.lastHourlyRate = static_cast<double>(row["HourlyRate"]);
        summary.lastDiscountPercent = static_cast<double>(row["DiscountPercent"]);
    }
    return summary;
}

ReportData Query::generateReport(Database& db, ReportPeriod period) {
    struct PeriodSpec { const char* label; const char* cutoffSql; const char* trendSubtitle; int trendCount; };
    static const PeriodSpec specs[] = {
        { "All-Time",     "",                                     "6-Month Financial Trend",  6 },
        { "Today",        "CURDATE()",                            "Today (4-Hour Intervals)", 6 },
        { "Past 7 Days",  "DATE_SUB(CURDATE(), INTERVAL 6 DAY)",  "Past 7 Days (Daily)",      7 },
        { "Past 30 Days", "DATE_SUB(CURDATE(), INTERVAL 29 DAY)", "Past 30 Days (Weekly)",    5 }
    };

    int periodIndex = static_cast<int>(period) - 1;
    if (periodIndex < 0 || periodIndex > 3) periodIndex = 0;

    ReportData data;
    data.periodLabel = specs[periodIndex].label;
    data.trendSubtitle = specs[periodIndex].trendSubtitle;
    data.trendCount = specs[periodIndex].trendCount;
    string cutoff = specs[periodIndex].cutoffSql;
    string repairFixedCondition = "rep.DateFixed IS NOT NULL" + (cutoff.empty() ? "" : (" AND rep.DateFixed >= " + cutoff));
    string rentalPricingCore =
        billableMinutesSql("TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime)") + " AS BillableMinutes, "
        + effectiveRateSql + " AS EffectiveRate, " + payBasisPointsSql + " AS PayBasisPoints "
        + rentalPricingJoinSql
        + (cutoff.empty() ? "WHERE r.EndTime IS NOT NULL" : ("WHERE r.EndTime >= " + cutoff)) + " AND r.IsStolen = 0";

    mysqlpp::Transaction transaction(db.getConnection());
    mysqlpp::StoreQueryResult queryResult = db.store(
        "SELECT ModelName, COUNT(*) AS Trips, SUM(BillableMinutes) AS TotalMinutes, "
        "SUM(" + billedAmountSql("BillableMinutes", "EffectiveRate", "PayBasisPoints") + ") AS Revenue "
        "FROM (SELECT m.ModelID, m.ModelName, " + rentalPricingCore +
        ") trips GROUP BY ModelID, ModelName ORDER BY Trips DESC, Revenue DESC;");

    for (size_t index = 0; index < queryResult.size(); ++index) {
        int trips = rowInt(queryResult[index], "Trips");
        double revenue = static_cast<double>(queryResult[index]["Revenue"]);
        data.completedTrips += trips;
        data.totalTripMinutes += static_cast<long long>(queryResult[index]["TotalMinutes"]);
        data.grossRevenue += revenue;
        if (data.popularModelCount < 5) {
            data.popularModels[data.popularModelCount++] = { string(queryResult[index]["ModelName"]), trips, revenue };
        }
    }

    queryResult = db.store(
        "SELECT COALESCE(SUM(CASE WHEN " + repairFixedCondition + " THEN rep.RepairCost ELSE 0 END), 0.00) AS TotalCost, "
        "COUNT((" + repairFixedCondition + ") OR NULL) AS TotalCount, "
        "COUNT((rep.DateFixed IS NULL) OR NULL) AS OngoingCount, "
        "DATE_FORMAT(NOW(), '%Y-%m-%d %H:%i:%s') AS GeneratedAt "
        "FROM REPAIR rep"
        + (cutoff.empty() ? "" : (" WHERE rep.DateFixed IS NULL OR rep.DateFixed >= " + cutoff)) + ";");
    if (!queryResult.empty()) {
        data.repairCosts = static_cast<double>(queryResult[0]["TotalCost"]);
        data.completedRepairs = rowInt(queryResult[0], "TotalCount");
        data.ongoingRepairs = rowInt(queryResult[0], "OngoingCount");
        data.generatedAt = string(queryResult[0]["GeneratedAt"]);
    }

    string rentalBucketExpr;
    string repairBucketExpr;
    if (periodIndex == 0) {
        string monthSql = "SELECT ";
        for (int index = 0; index < 6; ++index) {
            monthSql += "DATE_FORMAT(DATE_SUB(anchor, INTERVAL " + to_string(5 - index) + " MONTH), '%b %y'), ";
        }
        monthSql += "EXTRACT(YEAR_MONTH FROM anchor) AS AnchorYearMonth FROM ("
                    "SELECT STR_TO_DATE(DATE_FORMAT(COALESCE(MAX(ActivityDate), CURDATE()), '%Y-%m-01'), '%Y-%m-%d') AS anchor FROM ("
                    "SELECT MAX(EndTime) AS ActivityDate FROM RENTAL WHERE EndTime IS NOT NULL AND IsStolen = 0 "
                    "UNION ALL SELECT MAX(DateFixed) AS ActivityDate FROM REPAIR WHERE DateFixed IS NOT NULL"
                    ") activity) bounds;";
        queryResult = db.store(monthSql);
        string anchorYearMonth = "EXTRACT(YEAR_MONTH FROM CURDATE())";
        if (!queryResult.empty()) {
            for (int index = 0; index < 6; ++index) data.trend[index].label = string(queryResult[0][index]);
            anchorYearMonth = string(queryResult[0]["AnchorYearMonth"]);
        }
        rentalBucketExpr = "5 - PERIOD_DIFF(" + anchorYearMonth + ", EXTRACT(YEAR_MONTH FROM rt.EndTime))";
        repairBucketExpr = "5 - PERIOD_DIFF(" + anchorYearMonth + ", EXTRACT(YEAR_MONTH FROM rep.DateFixed))";
    } else if (periodIndex == 1) {
        static const char* hourLabels[6] = { "00-04", "04-08", "08-12", "12-16", "16-20", "20-24" };
        for (int index = 0; index < 6; ++index) data.trend[index].label = hourLabels[index];
        rentalBucketExpr = "LEAST(5, HOUR(rt.EndTime) DIV 4)";
        repairBucketExpr = "LEAST(5, HOUR(rep.DateFixed) DIV 4)";
    } else if (periodIndex == 2) {
        string daySql = "SELECT ";
        for (int index = 0; index < 7; ++index) {
            if (index > 0) daySql += ", ";
            daySql += "DATE_FORMAT(DATE_SUB(CURDATE(), INTERVAL " + to_string(6 - index) + " DAY), '%d/%m')";
        }
        queryResult = db.store(daySql + ";");
        if (!queryResult.empty()) {
            for (int index = 0; index < 7; ++index) data.trend[index].label = string(queryResult[0][index]);
        }
        rentalBucketExpr = "6 - DATEDIFF(CURDATE(), DATE(rt.EndTime))";
        repairBucketExpr = "6 - DATEDIFF(CURDATE(), DATE(rep.DateFixed))";
    } else {
        static const char* weekLabels[5] = { "Wk 1", "Wk 2", "Wk 3", "Wk 4", "Wk 5" };
        for (int index = 0; index < 5; ++index) data.trend[index].label = weekLabels[index];
        rentalBucketExpr = "4 - (DATEDIFF(CURDATE(), DATE(rt.EndTime)) DIV 7)";
        repairBucketExpr = "4 - (DATEDIFF(CURDATE(), DATE(rep.DateFixed)) DIV 7)";
    }

    queryResult = db.store(
        "SELECT BucketIndex, SUM(Rev) AS Revenue, SUM(Cost) AS RepairCost FROM ("
        "SELECT " + rentalBucketExpr + " AS BucketIndex, "
        + billedAmountSql("BillableMinutes", "EffectiveRate", "PayBasisPoints") + " AS Rev, 0.00 AS Cost "
        "FROM (SELECT r.EndTime, " + rentalPricingCore + ") rt "
        "UNION ALL "
        "SELECT " + repairBucketExpr + " AS BucketIndex, 0.00 AS Rev, COALESCE(rep.RepairCost, 0.00) AS Cost "
        "FROM REPAIR rep WHERE " + repairFixedCondition +
        ") trendData "
        "WHERE BucketIndex >= 0 AND BucketIndex < " + to_string(data.trendCount) + " "
        "GROUP BY BucketIndex ORDER BY BucketIndex ASC;");
    for (size_t index = 0; index < queryResult.size(); ++index) {
        int bucket = rowInt(queryResult[index], "BucketIndex");
        if (bucket >= 0 && bucket < data.trendCount) {
            data.trend[bucket].revenue = static_cast<double>(queryResult[index]["Revenue"]);
            data.trend[bucket].repairCost = static_cast<double>(queryResult[index]["RepairCost"]);
        }
    }
    transaction.commit();

    data.netProfit = data.grossRevenue - data.repairCosts;
    return data;
}
