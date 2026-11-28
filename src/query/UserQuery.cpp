#include "query/Query.h"

mysqlpp::StoreQueryResult Query::authenticate(Database& db, const std::string& username, const std::string& password) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT UserID, Name, Username, Role, "
          << "       DATE_FORMAT(DeletionDate, '%Y-%m-%d %H:%i') AS DeletionDate, "
          << "       DeletionReason "
          << "FROM USER "
          << "WHERE Username = " << mysqlpp::quote << username
          << "  AND Password = " << mysqlpp::quote << password << ";";
    return query.store();
}

mysqlpp::StoreQueryResult Query::getAllUsers(Database& db) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT u.UserID AS 'User ID', "
          << "       CASE u.Role "
          << "           WHEN 'S' THEN 'Student' "
          << "           WHEN 'N' THEN 'Non-Student' "
          << "           WHEN 'E' THEN 'Staff' "
          << "           WHEN 'A' THEN 'Admin' "
          << "           ELSE u.Role "
          << "       END AS 'Role', "
          << "       u.Username AS 'Username', "
          << "       u.Name AS 'Full Name', "
          << "       u.Email AS 'Email Address' "
          << "FROM USER u "
          << "WHERE u.DeletionDate IS NULL "
          << "ORDER BY u.UserID ASC;";
    return query.store();
}

mysqlpp::StoreQueryResult Query::getUserDetails(Database& db, int userID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT UserID, Name, Email, Username, PhoneNumber, Role, "
          << "       DeletionReason, DATE_FORMAT(DeletionDate, '%Y-%m-%d %H:%i') AS DeletionDate "
          << "FROM USER WHERE UserID = " << userID << ";";
    return query.store();
}

static bool userFieldExists(Database& db, const std::string& column, const std::string& value, int excludeUserID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT UserID FROM USER WHERE " << column << " = " << mysqlpp::quote << value;
    if (excludeUserID > 0) {
        query << " AND UserID != " << excludeUserID;
    }
    query << ";";
    mysqlpp::StoreQueryResult result = query.store();
    return (result && !result.empty());
}

bool Query::usernameExists(Database& db, const std::string& username, int excludeUserID) {
    return userFieldExists(db, "Username", username, excludeUserID);
}

bool Query::emailExists(Database& db, const std::string& email, int excludeUserID) {
    return userFieldExists(db, "Email", email, excludeUserID);
}

int Query::createUser(Database& db, const std::string& name, const std::string& email, const std::string& username, const std::string& phone, const std::string& password, char role) {
    mysqlpp::Query query = db.getConnection().query();
    query << "INSERT INTO USER (Name, Email, Username, PhoneNumber, Password, Role) VALUES ("
          << mysqlpp::quote << name << ", "
          << mysqlpp::quote << email << ", "
          << mysqlpp::quote << username << ", "
          << mysqlpp::quote << phone << ", "
          << mysqlpp::quote << password << ", "
          << mysqlpp::quote << std::string(1, role) << ");";
    query.execute();
    return static_cast<int>(query.insert_id());
}

void Query::updateUserField(Database& db, int userID, const std::string& column, const std::string& value) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE USER SET " << column << " = " << mysqlpp::quote << value
          << " WHERE UserID = " << userID << ";";
    query.execute();
}

bool Query::verifyPassword(Database& db, int userID, const std::string& password) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT UserID FROM USER WHERE UserID = " << userID
          << " AND Password = " << mysqlpp::quote << password << ";";
    mysqlpp::StoreQueryResult result = query.store();
    return (result && !result.empty());
}

void Query::checkUserDependencies(Database& db, int userID, int& activeRentals, int& activeRepairs) {
    activeRentals = 0;
    activeRepairs = 0;
    try {
        mysqlpp::Query query = db.getConnection().query();
        query << "SELECT "
              << "  (SELECT COUNT(*) FROM RENTAL WHERE UserID = " << userID << " AND EndTime IS NULL) AS activeRentals, "
              << "  (SELECT COUNT(*) FROM REPAIR WHERE UserID = " << userID << " AND DateFixed IS NULL) AS activeRepairs;";
        mysqlpp::StoreQueryResult result = query.store();
        if (result && !result.empty()) {
            activeRentals = static_cast<int>(result[0]["activeRentals"]);
            activeRepairs = static_cast<int>(result[0]["activeRepairs"]);
        }
    } catch (const mysqlpp::Exception&) {}
}

void Query::deleteUser(Database& db, int userID, const std::string& reason) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE USER SET DeletionReason = " << mysqlpp::quote << reason << ", "
          << "  DeletionDate = NOW() "
          << "WHERE UserID = " << userID << ";";
    query.execute();
}

mysqlpp::StoreQueryResult Query::getDeletedUsers(Database& db) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT u.UserID AS 'User ID', "
          << "       CASE u.Role "
          << "           WHEN 'S' THEN 'Student' "
          << "           WHEN 'N' THEN 'Non-Student' "
          << "           WHEN 'E' THEN 'Staff' "
          << "           WHEN 'A' THEN 'Admin' "
          << "           ELSE u.Role "
          << "       END AS 'Role', "
          << "       u.Username AS 'Username', "
          << "       u.Name AS 'Full Name', "
          << "       COALESCE(DATE_FORMAT(u.DeletionDate, '%Y-%m-%d %H:%i'), 'N/A') AS 'Deletion Date', "
          << "       COALESCE(u.DeletionReason, 'N/A') AS 'Deletion Reason' "
          << "FROM USER u "
          << "WHERE u.DeletionDate IS NOT NULL "
          << "ORDER BY u.DeletionDate DESC, u.UserID DESC;";
    return query.store();
}

UserRoleCounts Query::getUserRoleCounts(Database& db) {
    UserRoleCounts counts;
    try {
        mysqlpp::Query query = db.getConnection().query();
        query << "SELECT Role, COUNT(*) AS Count FROM USER WHERE DeletionDate IS NULL GROUP BY Role;";
        mysqlpp::StoreQueryResult result = query.store();
        if (result) {
            for (size_t i = 0; i < result.size(); ++i) {
                char role = result[i]["Role"].at(0);
                int count = static_cast<int>(result[i]["Count"]);
                counts.totalUsers += count;
                if (role == 'S') counts.studentCount = count;
                else if (role == 'N') counts.nonStudentCount = count;
                else if (role == 'E') counts.staffCount = count;
                else if (role == 'A') counts.adminCount = count;
            }
        }
    } catch (const mysqlpp::Exception&) {}
    return counts;
}
