#include "query/Query.h"

static std::string saltedHash(const std::string& param) {
    return "(SELECT CONCAT(salt, ':', SHA2(CONCAT(salt, " + param + "), 256)) FROM (SELECT LOWER(HEX(RANDOM_BYTES(16))) AS salt) t)";
}
static const char* passwordMatch =
    "Password = CONCAT(SUBSTRING_INDEX(Password, ':', 1), ':', SHA2(CONCAT(SUBSTRING_INDEX(Password, ':', 1), %1q), 256))";
static const char* roleCaseSql =
    "CASE u.Role WHEN 'S' THEN 'Student' WHEN 'N' THEN 'Non-Student' WHEN 'E' THEN 'Staff' WHEN 'A' THEN 'Admin' ELSE u.Role END";

// Look up user credentials and any soft-deletion ban metadata for login validation
mysqlpp::StoreQueryResult Query::authenticate(Database& db, const std::string& username, const std::string& password) {
    mysqlpp::Query query = db.getConnection().query(std::string(R"(
        SELECT UserID, Name, Role,
               DATE_FORMAT(DeletionDate, '%%Y-%%m-%%d %%H:%%i') AS DeletionDate,
               DeletionReason
        FROM USER
        WHERE Username = %0q AND )") + passwordMatch + ";");
    query.parse();
    return query.store(username, password);
}

// List all active (non-deleted) users with human-readable role labels
mysqlpp::StoreQueryResult Query::getAllUsers(Database& db) {
    return db.getConnection().query(
        std::string("SELECT u.UserID AS 'User ID', ") + roleCaseSql + " AS 'Role', "
        "u.Username AS 'Username', u.Name AS 'Full Name', u.Email AS 'Email Address' "
        "FROM USER u WHERE u.DeletionDate IS NULL ORDER BY u.UserID ASC;"
    ).store();
}

// Fetch profile details (and optionally active rental/repair counts) for a single user
mysqlpp::StoreQueryResult Query::getUserDetails(Database& db, int userID, bool includeDependencies) {
    std::string sql = "SELECT u.UserID, u.Name, u.Email, u.Username, u.PhoneNumber, u.Role";
    if (includeDependencies) {
        sql += ", (SELECT COUNT(*) FROM RENTAL WHERE UserID = u.UserID AND EndTime IS NULL) AS ActiveRentals"
               ", (SELECT COUNT(*) FROM REPAIR WHERE UserID = u.UserID AND DateFixed IS NULL) AS ActiveRepairs";
    }
    return db.getConnection().query(sql + " FROM USER u WHERE u.UserID = " + std::to_string(userID) + ";").store();
}

// Shared uniqueness check across tables (optionally excluding one primary key)
bool Query::recordExists(Database& db,
                         const std::string& table,
                         const std::string& column,
                         const std::string& value,
                         const std::string& idColumn,
                         int excludeID) {
    std::string sql = "SELECT 1 FROM " + table + " WHERE " + column + " = %0q";
    if (excludeID > 0 && !idColumn.empty()) {
        sql += " AND " + idColumn + " != " + std::to_string(excludeID);
    }
    mysqlpp::Query query = db.getConnection().query(sql + " LIMIT 1;");
    query.parse();
    return !query.store(value).empty();
}

// Check whether a username is already registered
bool Query::usernameExists(Database& db, const std::string& username, int excludeUserID) {
    return recordExists(db, "USER", "Username", username, "UserID", excludeUserID);
}

// Check whether an email address is already registered
bool Query::emailExists(Database& db, const std::string& email, int excludeUserID) {
    return recordExists(db, "USER", "Email", email, "UserID", excludeUserID);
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

// Soft-delete or ban a user by recording a deletion reason and timestamp
void Query::deleteUser(Database& db, int userID, const std::string& reason) {
    mysqlpp::Query query = db.getConnection().query(
        "UPDATE USER SET DeletionReason = %0q, DeletionDate = NOW() WHERE UserID = %1 AND DeletionDate IS NULL;");
    query.parse();
    query.execute(reason, userID);
}

// List all soft-deleted/banned users ordered most recent first
mysqlpp::StoreQueryResult Query::getDeletedUsers(Database& db) {
    return db.getConnection().query(
        std::string("SELECT u.UserID AS 'User ID', ") + roleCaseSql + " AS 'Role', "
        "u.Username AS 'Username', u.Name AS 'Full Name', "
        "COALESCE(DATE_FORMAT(u.DeletionDate, '%Y-%m-%d %H:%i'), 'N/A') AS 'Deletion Date', "
        "COALESCE(u.DeletionReason, 'N/A') AS 'Deletion Reason', "
        "u.Email, u.PhoneNumber "
        "FROM USER u WHERE u.DeletionDate IS NOT NULL "
        "ORDER BY u.DeletionDate DESC, u.UserID DESC;"
    ).store();
}

// Count active users grouped by role code for headers and analytics
UserRoleCounts Query::getUserRoleCounts(Database& db) {
    UserRoleCounts counts;
    try {
        mysqlpp::StoreQueryResult result = db.getConnection().query(
            "SELECT Role, COUNT(*) AS Count FROM USER WHERE DeletionDate IS NULL GROUP BY Role;"
        ).store();
        for (size_t i = 0; i < result.size(); ++i) {
            char role = result[i]["Role"].at(0);
            int count = static_cast<int>(result[i]["Count"]);
            counts.totalUsers += count;
            if (role == 'S') counts.studentCount = count;
            else if (role == 'N') counts.nonStudentCount = count;
            else if (role == 'E') counts.staffCount = count;
            else if (role == 'A') counts.adminCount = count;
        }
    } catch (const mysqlpp::Exception&) {}
    return counts;
}
