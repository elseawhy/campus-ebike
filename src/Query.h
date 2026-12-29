#ifndef QUERY_H
#define QUERY_H

#include "Database.h"

class Query {
public:
    inline static const char *saltedHashSql =
        "(SELECT CONCAT(salt, ':', SHA2(CONCAT(salt, %0q), 256)) FROM (SELECT LOWER(SUBSTRING(SHA2(CONCAT(UUID(), RAND(), CONNECTION_ID()), 256), 1, 32)) AS salt) t)",
        *effectiveRateSql =
        R"(COALESCE(rh_snap.HourlyRate,
        (SELECT rh.HourlyRate FROM RATE_HISTORY rh WHERE rh.ModelID = b.ModelID AND rh.StartDate <= r.StartTime ORDER BY rh.StartDate DESC, rh.RateID DESC LIMIT 1),
        (SELECT rh.HourlyRate FROM RATE_HISTORY rh WHERE rh.ModelID = b.ModelID AND rh.EndDate IS NULL ORDER BY rh.StartDate DESC, rh.RateID DESC LIMIT 1), 0.00))",
        *payBasisPointsSql = "(10000 - ROUND(COALESCE(dh.DiscountPercent, 0.00) * 100))",
        *billedAmountSql = "((BillableMinutes * ROUND(HourlyRate * 100) * PayBasisPoints + 300000) DIV 600000) / 100",
        *rentalPricingJoinSql =
        R"(FROM RENTAL r JOIN USER u ON r.UserID = u.UserID JOIN BIKE b ON r.BikeID = b.BikeID JOIN MODEL m ON b.ModelID = m.ModelID
        LEFT JOIN RATE_HISTORY rh_snap ON r.RateID = rh_snap.RateID LEFT JOIN DISCOUNT_HISTORY dh ON r.DiscountID = dh.DiscountID )";

    // Generic helpers
    static bool recordExists(const char* column, const std::string& value, int excludeID) {
        return !Database::query(column[0] == 'M' ? "SELECT 1 FROM MODEL WHERE ModelName = %0q AND (%1 <= 0 OR ModelID != %1) LIMIT 1;" : (column[0] == 'L' ? "SELECT 1 FROM LOCATION WHERE LocationName = %0q AND (%1 <= 0 OR LocationID != %1) LIMIT 1;" : (std::string("SELECT 1 FROM USER WHERE ") + column + " = %0q AND (%1 <= 0 OR UserID != %1) LIMIT 1;")), value, excludeID).empty();
    }
    static bool updateField(int id, const char* column, const mysqlpp::SQLTypeAdapter& value) {
        return Database::execute(column[0] == 'M' ? "UPDATE MODEL SET ModelName = %0q WHERE ModelID = %1;" : (column[0] == 'L' ? "UPDATE LOCATION SET LocationName = %0q WHERE LocationID = %1;" : (column[0] == 'R' ? "UPDATE REPAIR SET RepairCost = %0q WHERE RepairID = %1 AND DateFixed IS NULL;" : (std::string("UPDATE USER SET ") + column + " = %0q WHERE UserID = %1 AND DeletionDate IS NULL;"))), value, id).rows() > 0;
    }
    static int checkLocationCapacity(int locationID, int slotsOrCapacity = 1) {
        mysqlpp::StoreQueryResult result = Database::query("SELECT Capacity FROM LOCATION WHERE LocationID = %0 FOR UPDATE;", locationID);
        if (result.empty()) return -2;
        int parked = Database::query("SELECT COUNT(*) FROM BIKE WHERE LocationID = %0 AND State NOT IN ('I', 'S', 'X') FOR UPDATE;", locationID)[0][0];
        return ((slotsOrCapacity < 0 ? -slotsOrCapacity : static_cast<int>(result[0]["Capacity"]) - slotsOrCapacity) >= parked) ? 1 : -1;
    }

    // User queries
    static bool canModifyPrivilegedRole(int userID, char targetRole = '\0') {
        mysqlpp::StoreQueryResult userRow = Database::query("SELECT Role FROM USER WHERE UserID = %0 AND DeletionDate IS NULL FOR UPDATE;", userID < 0 ? -userID : userID);
        if (userRow.empty()) return false;
        char currentRole = userRow[0]["Role"].at(0);
        return !(targetRole != '\0' && currentRole == 'S')
            && (userID > 0 || (currentRole != 'E' && currentRole != 'A'))
            && !(currentRole == 'A' && targetRole != 'A' &&
                 Database::query("SELECT UserID FROM USER WHERE Role = 'A' AND DeletionDate IS NULL AND UserID != %0 LIMIT 1 FOR UPDATE;", userID).empty());
    }
    static bool deactivateUserInTx(int userID, const std::string& reason) {
        return canModifyPrivilegedRole(userID) &&
            Database::execute(R"(UPDATE USER SET DeletionReason = %0q, DeletionDate = NOW() WHERE UserID = %1 AND DeletionDate IS NULL
                       AND NOT EXISTS (SELECT 1 FROM RENTAL WHERE UserID = %1 AND EndTime IS NULL)
                       AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE UserID = %1 AND DateFixed IS NULL);)", reason, userID < 0 ? -userID : userID).rows() > 0;
    }
    static mysqlpp::StoreQueryResult getUserAuth(const mysqlpp::SQLTypeAdapter& user, const std::string& password) {
        std::string sql = R"(SELECT UserID, Name, Role, DATE_FORMAT(DeletionDate, '%%Y-%%m-%%d %%H:%%i') AS DeletionDate,
                          COALESCE(DeletionReason, 'No reason provided') AS DeletionReason FROM USER WHERE )";
        if (password.empty()) return Database::query(sql + "UserID = %0;", user);
        return Database::query(sql + (user.quote_q() ? "Username = %0q" : "UserID = %0 AND DeletionDate IS NULL")
                  + " AND Password = CONCAT(SUBSTRING_INDEX(Password, ':', 1), ':', SHA2(CONCAT(SUBSTRING_INDEX(Password, ':', 1), %1q), 256));", user, password);
    }
    static bool createUser(const std::string& name, const std::string& email, const std::string& username,
                           const std::string& phone, const std::string& password, char role) {
        return Database::execute(std::string("INSERT INTO USER (Name, Email, Username, PhoneNumber, Password, Role) VALUES (%1q, %2q, %3q, %4q, ") + saltedHashSql + ", %5q);",
                          password, name, email, username, phone, role).rows() > 0;
    }

    // Model & pricing queries
    static mysqlpp::StoreQueryResult getModelsWithRates() {
        return Database::query(R"(SELECT m.ModelID AS 'Model ID', m.ModelName AS 'Model Name', CONCAT('RM ', FORMAT(COALESCE(r.HourlyRate, 0.00), 2)) AS 'Rate (RM/hr)',
                  COALESCE(DATE_FORMAT(r.StartDate, '%Y-%m-%d'), 'N/A') AS 'Effective Date', (SELECT COUNT(*) FROM BIKE WHERE ModelID = m.ModelID) AS TotalBikes,
                  COALESCE(r.HourlyRate, 0.00) AS HourlyRate, r.StartDate AS StartDate
                  FROM MODEL m LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL ORDER BY m.ModelID ASC;)");
    }
    static double getActiveDiscount() {
        return Database::query("SELECT COALESCE((SELECT DiscountPercent FROM DISCOUNT_HISTORY WHERE EndDate IS NULL ORDER BY StartDate DESC, DiscountID DESC LIMIT 1), %0);", Database::currentUserID > 0 ? 0.0 : -1.0)[0][0];
    }
    static bool updatePricingHistory(int modelID, double newValue) {
        if (modelID > 0 && Database::query("SELECT ModelID FROM MODEL WHERE ModelID = %0 FOR UPDATE;", modelID).empty()) return false;
        if (modelID <= 0) Database::query("SELECT DiscountID FROM DISCOUNT_HISTORY WHERE EndDate IS NULL FOR UPDATE;");
        std::string changeTime(Database::query("SELECT NOW();")[0][0]);
        Database::execute(modelID > 0 ? "UPDATE RATE_HISTORY SET EndDate = %0q WHERE ModelID = %1 AND EndDate IS NULL;"
                               : "UPDATE DISCOUNT_HISTORY SET EndDate = %0q WHERE EndDate IS NULL;", changeTime, modelID);
        Database::execute(modelID > 0 ? "INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) VALUES (%2, %0, %1q, NULL);"
                               : "INSERT INTO DISCOUNT_HISTORY (DiscountPercent, StartDate, EndDate) VALUES (%0, %1q, NULL);", newValue, changeTime, modelID);
        return true;
    }

    // Shared fleet, repair & rental queries
    static mysqlpp::StoreQueryResult getBikeDashboardStats() {
        return Database::query(R"(SELECT b.*, l.*, u.*,
                  COALESCE((SELECT BikeID FROM RENTAL WHERE UserID = %0 AND EndTime IS NULL ORDER BY StartTime DESC, RentalID DESC LIMIT 1), 0) AS ActiveRentalBikeID,
                  COALESCE(rep.BikeID, 0) AS ActiveRepairBikeID, COALESCE(rep.ModelName, '') AS ActiveRepairModel
                  FROM (SELECT COUNT(State NOT IN ('S','X') OR NULL) TotalBikes, COUNT(State='A' OR NULL) AvailableCount, COUNT(State='I' OR NULL) InUseCount,
                  COUNT(State='L' OR NULL) LowBatteryCount, COUNT(State='C' OR NULL) ChargingCount, COUNT(State='D' OR NULL) DamagedCount,
                  COUNT(State='R' OR NULL) RepairCount, COUNT(State='S' OR NULL) StolenCount, COUNT(State='X' OR NULL) DisposedCount FROM BIKE) b
                  CROSS JOIN (SELECT COUNT(*) TotalLocations, COALESCE(SUM(Capacity), 0) TotalCapacity FROM LOCATION) l
                  CROSS JOIN (SELECT COUNT(*) ActiveUsers, COUNT(Role='S' OR NULL) StudentCount, COUNT(Role='N' OR NULL) NonStudentCount,
                  COUNT(Role='E' OR NULL) StaffCount, COUNT(Role='A' OR NULL) AdminCount FROM USER WHERE DeletionDate IS NULL) u
                  LEFT JOIN (SELECT r.BikeID, m.ModelName FROM REPAIR r JOIN BIKE bk ON r.BikeID = bk.BikeID JOIN MODEL m ON bk.ModelID = m.ModelID
                  WHERE r.UserID = %0 AND r.DateFixed IS NULL ORDER BY r.DateReported DESC, r.RepairID DESC LIMIT 1) rep ON 1 = 1;)", Database::currentUserID);
    }
    static mysqlpp::StoreQueryResult getActiveRepair(int bikeID) {
        return Database::query(std::string(R"(SELECT r.RepairID, r.UserID, r.BikeID, u.Name AS StaffName, u.Username AS StaffUsername,
                              m.ModelName, l.LocationName, b.State, r.DateReported, r.Description, r.RepairCost
                              FROM REPAIR r JOIN USER u ON r.UserID = u.UserID JOIN BIKE b ON r.BikeID = b.BikeID
                              JOIN MODEL m ON b.ModelID = m.ModelID JOIN LOCATION l ON b.LocationID = l.LocationID WHERE )")
                  + (bikeID > 0 ? "r.BikeID = %0" : "r.UserID = %0") + " AND r.DateFixed IS NULL ORDER BY r.DateReported DESC, r.RepairID DESC LIMIT 1;",
                  bikeID > 0 ? bikeID : Database::currentUserID);
    }
    static bool finishRepair(int repairID, int bikeID) {
        if (repairID != 0 && Database::execute(repairID > 0
                ? "UPDATE REPAIR SET DateFixed = NOW() WHERE RepairID = %0 AND BikeID = %1 AND DateFixed IS NULL AND RepairCost IS NOT NULL;"
                : "DELETE FROM REPAIR WHERE RepairID = -(%0) AND BikeID = %1 AND DateFixed IS NULL;", repairID, bikeID).rows() == 0) return false;
        return Database::execute(repairID > 0 ? "UPDATE BIKE SET State = 'A' WHERE BikeID = %0 AND State IN ('R', 'D');"
                : (repairID < 0 ? "UPDATE BIKE SET State = 'D' WHERE BikeID = %0 AND State = 'R';"
                                : "UPDATE BIKE SET State = 'D' WHERE BikeID = %0 AND State = 'R' AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %0 AND DateFixed IS NULL);"),
                bikeID).rows() > 0 || repairID < 0;
    }
    static mysqlpp::StoreQueryResult getRentalDetails(int rentalID) {
        return Database::query(std::string(R"(SELECT r.RentalID, r.UserID AS RawUserID, u.Name AS RiderName, u.Username AS Rider, u.Role AS RiderRole,
                              r.BikeID AS RawBikeID, m.ModelName AS RawModelName, l.LocationName AS CurrentLocation, r.DiscountID, COALESCE(dh.DiscountPercent, 0.00) AS DiscountPercent,
                              r.IsStolen, r.StartTime, r.EndTime,
                              GREATEST(0, TIMESTAMPDIFF(SECOND, r.StartTime, COALESCE(r.EndTime, NOW()))) AS ElapsedSeconds, )") + effectiveRateSql
                  + " AS HourlyRate, (SELECT COUNT(*) FROM REPAIR WHERE UserID = r.UserID AND DateFixed IS NULL) AS RiderOpenRepairs "
                  + rentalPricingJoinSql + "JOIN LOCATION l ON b.LocationID = l.LocationID WHERE "
                  + (rentalID > 0 ? "r.RentalID = %0;" : "r.UserID = %0 AND r.EndTime IS NULL ORDER BY r.StartTime DESC, r.RentalID DESC LIMIT 1;"),
                  rentalID > 0 ? rentalID : Database::currentUserID);
    }
};

#endif // QUERY_H
