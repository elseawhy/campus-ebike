#include "query/Query.h"

mysqlpp::StoreQueryResult Query::authenticate(Database& db, const std::string& username, const std::string& password) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT UserID, Name, Username, Role "
          << "FROM USER "
          << "WHERE Username = " << mysqlpp::quote << username
          << "  AND Password = " << mysqlpp::quote << password
          << "  AND DeletionDate IS NULL;";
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

bool Query::usernameExists(Database& db, const std::string& username, int excludeUserID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT UserID FROM USER WHERE Username = " << mysqlpp::quote << username;
    if (excludeUserID > 0) {
        query << " AND UserID != " << excludeUserID;
    }
    query << ";";
    mysqlpp::StoreQueryResult res = query.store();
    return (res && !res.empty());
}

bool Query::emailExists(Database& db, const std::string& email, int excludeUserID) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT UserID FROM USER WHERE Email = " << mysqlpp::quote << email;
    if (excludeUserID > 0) {
        query << " AND UserID != " << excludeUserID;
    }
    query << ";";
    mysqlpp::StoreQueryResult res = query.store();
    return (res && !res.empty());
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

void Query::updateUserRole(Database& db, int userID, char newRole) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE USER SET Role = " << mysqlpp::quote << std::string(1, newRole)
          << " WHERE UserID = " << userID << ";";
    query.execute();
}

void Query::updateUserName(Database& db, int userID, const std::string& name) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE USER SET Name = " << mysqlpp::quote << name
          << " WHERE UserID = " << userID << ";";
    query.execute();
}

void Query::updateUserUsername(Database& db, int userID, const std::string& username) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE USER SET Username = " << mysqlpp::quote << username
          << " WHERE UserID = " << userID << ";";
    query.execute();
}

void Query::updateUserEmail(Database& db, int userID, const std::string& email) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE USER SET Email = " << mysqlpp::quote << email
          << " WHERE UserID = " << userID << ";";
    query.execute();
}

void Query::updateUserPhone(Database& db, int userID, const std::string& phone) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE USER SET PhoneNumber = " << mysqlpp::quote << phone
          << " WHERE UserID = " << userID << ";";
    query.execute();
}

void Query::updateUserPassword(Database& db, int userID, const std::string& newPassword) {
    mysqlpp::Query query = db.getConnection().query();
    query << "UPDATE USER SET Password = " << mysqlpp::quote << newPassword
          << " WHERE UserID = " << userID << ";";
    query.execute();
}

bool Query::verifyPassword(Database& db, int userID, const std::string& password) {
    mysqlpp::Query query = db.getConnection().query();
    query << "SELECT UserID FROM USER WHERE UserID = " << userID
          << " AND Password = " << mysqlpp::quote << password << ";";
    mysqlpp::StoreQueryResult res = query.store();
    return (res && !res.empty());
}

void Query::checkUserDependencies(Database& db, int userID, int& activeRentals, int& activeRepairs) {
    activeRentals = 0;
    activeRepairs = 0;
    try {
        mysqlpp::Query query = db.getConnection().query();
        query << "SELECT COUNT(*) AS total FROM RENTAL WHERE UserID = " << userID << " AND EndTime IS NULL;";
        mysqlpp::StoreQueryResult rentRes = query.store();
        if (rentRes && !rentRes.empty()) {
            activeRentals = static_cast<int>(rentRes[0]["total"]);
        }

        query.reset();
        query << "SELECT COUNT(*) AS total FROM REPAIR WHERE UserID = " << userID << " AND DateFixed IS NULL;";
        mysqlpp::StoreQueryResult repRes = query.store();
        if (repRes && !repRes.empty()) {
            activeRepairs = static_cast<int>(repRes[0]["total"]);
        }
    } catch (...) {}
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

int Query::countTotalUsers(Database& db) {
    try {
        mysqlpp::Query query = db.getConnection().query();
        query << "SELECT COUNT(*) AS total FROM USER WHERE DeletionDate IS NULL;";
        mysqlpp::StoreQueryResult res = query.store();
        if (res && !res.empty()) {
            return static_cast<int>(res[0]["total"]);
        }
    } catch (...) {}
    return 0;
}
