#include "query/Query.h"

static std::string saltedHash(const std::string& param) {
    return "(SELECT CONCAT(salt, ':', SHA2(CONCAT(salt, " + param + "), 256)) FROM (SELECT LOWER(HEX(RANDOM_BYTES(16))) AS salt) t)";
}
static const char* passwordMatch =
    "Password = CONCAT(SUBSTRING_INDEX(Password, ':', 1), ':', SHA2(CONCAT(SUBSTRING_INDEX(Password, ':', 1), %1q), 256))";

// Look up user credentials and any soft-deletion ban metadata for login validation
mysqlpp::StoreQueryResult Query::authenticate(Database& db, const std::string& username, const std::string& password) {
    mysqlpp::Query query = db.getConnection().query(std::string(R"(
        SELECT UserID, Name, Username, Role,
               DATE_FORMAT(DeletionDate, '%%Y-%%m-%%d %%H:%%i') AS DeletionDate,
               DeletionReason
        FROM USER
        WHERE Username = %0q AND )") + passwordMatch + ";");
    query.parse();
    return query.store(username, password);
}

// List all active (non-deleted) users with human-readable role labels
mysqlpp::StoreQueryResult Query::getAllUsers(Database& db) {
    return db.getConnection().query(R"(
        SELECT u.UserID AS 'User ID',
               CASE u.Role
                   WHEN 'S' THEN 'Student'
                   WHEN 'N' THEN 'Non-Student'
                   WHEN 'E' THEN 'Staff'
                   WHEN 'A' THEN 'Admin'
                   ELSE u.Role
               END AS 'Role',
               u.Username AS 'Username',
               u.Name AS 'Full Name',
               u.Email AS 'Email Address'
        FROM USER u
        WHERE u.DeletionDate IS NULL
        ORDER BY u.UserID ASC;
    )").store();
}

// Fetch profile details for a single active user
mysqlpp::StoreQueryResult Query::getUserDetails(Database& db, int userID) {
    return db.getConnection().query(std::string(R"(
        SELECT UserID, Name, Email, Username, PhoneNumber, Role
        FROM USER
        WHERE UserID = )") + std::to_string(userID) + ";"
    ).store();
}

// Check if a unique user column value is already taken (optionally excluding one user ID)
static bool userFieldExists(Database& db, const std::string& column, const std::string& value, int excludeUserID) {
    std::string sql = "SELECT UserID FROM USER WHERE " + column + " = %0q";
    if (excludeUserID > 0) {
        sql += " AND UserID != " + std::to_string(excludeUserID);
    }
    mysqlpp::Query query = db.getConnection().query(sql + ";");
    query.parse();
    return !query.store(value).empty();
}

// Check whether a username is already registered
bool Query::usernameExists(Database& db, const std::string& username, int excludeUserID) {
    return userFieldExists(db, "Username", username, excludeUserID);
}

// Check whether an email address is already registered
bool Query::emailExists(Database& db, const std::string& email, int excludeUserID) {
    return userFieldExists(db, "Email", email, excludeUserID);
}

// Insert a new user account record with a per-user salted SHA-256 hash
void Query::createUser(Database& db, const std::string& name, const std::string& email, const std::string& username, const std::string& phone, const std::string& password, char role) {
    mysqlpp::Query query = db.getConnection().query(
        "INSERT INTO USER (Name, Email, Username, PhoneNumber, Password, Role) "
        "VALUES (%0q, %1q, %2q, %3q, " + saltedHash("%4q") + ", %5q);");
    query.parse();
    query.execute(name, email, username, phone, password, role);
}

// Update a single profile/password column for the specified user
void Query::updateUserField(Database& db, int userID, const std::string& column, const std::string& value) {
    mysqlpp::Query query = db.getConnection().query(
        "UPDATE USER SET " + column + " = " + (column == "Password" ? saltedHash("%0q") : "%0q") + " WHERE UserID = %1;");
    query.parse();
    query.execute(value, userID);
}

// Verify whether the given password matches the user's stored salted SHA-256 hash
bool Query::verifyPassword(Database& db, int userID, const std::string& password) {
    mysqlpp::Query query = db.getConnection().query(
        std::string("SELECT UserID FROM USER WHERE UserID = %0 AND ") + passwordMatch + ";");
    query.parse();
    return !query.store(userID, password).empty();
}

// Count unfinished rentals and repairs blocking user deletion
void Query::checkUserDependencies(Database& db, int userID, int& activeRentals, int& activeRepairs) {
    activeRentals = 0;
    activeRepairs = 0;
    try {
        mysqlpp::Query query = db.getConnection().query(R"(
            SELECT
                (SELECT COUNT(*) FROM RENTAL WHERE UserID = %0 AND EndTime IS NULL) AS activeRentals,
                (SELECT COUNT(*) FROM REPAIR WHERE UserID = %0 AND DateFixed IS NULL) AS activeRepairs;
        )");
        query.parse();
        mysqlpp::StoreQueryResult result = query.store(userID);
        if (result && !result.empty()) {
            activeRentals = static_cast<int>(result[0]["activeRentals"]);
            activeRepairs = static_cast<int>(result[0]["activeRepairs"]);
        }
    } catch (const mysqlpp::Exception&) {}
}

// Soft-delete or ban a user by recording a deletion reason and timestamp
void Query::deleteUser(Database& db, int userID, const std::string& reason) {
    mysqlpp::Query query = db.getConnection().query(
        "UPDATE USER SET DeletionReason = %0q, DeletionDate = NOW() WHERE UserID = %1;");
    query.parse();
    query.execute(reason, userID);
}

// List all soft-deleted/banned users ordered most recent first
mysqlpp::StoreQueryResult Query::getDeletedUsers(Database& db) {
    return db.getConnection().query(R"(
        SELECT u.UserID AS 'User ID',
               CASE u.Role
                   WHEN 'S' THEN 'Student'
                   WHEN 'N' THEN 'Non-Student'
                   WHEN 'E' THEN 'Staff'
                   WHEN 'A' THEN 'Admin'
                   ELSE u.Role
               END AS 'Role',
               u.Username AS 'Username',
               u.Name AS 'Full Name',
               COALESCE(DATE_FORMAT(u.DeletionDate, '%Y-%m-%d %H:%i'), 'N/A') AS 'Deletion Date',
               COALESCE(u.DeletionReason, 'N/A') AS 'Deletion Reason',
               u.Email,
               u.PhoneNumber
        FROM USER u
        WHERE u.DeletionDate IS NOT NULL
        ORDER BY u.DeletionDate DESC, u.UserID DESC;
    )").store();
}

// Count active users grouped by role code for headers and analytics
UserRoleCounts Query::getUserRoleCounts(Database& db) {
    UserRoleCounts counts;
    try {
        mysqlpp::StoreQueryResult result = db.getConnection().query(
            "SELECT Role, COUNT(*) AS Count FROM USER WHERE DeletionDate IS NULL GROUP BY Role;"
        ).store();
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
