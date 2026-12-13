#ifndef USER_MANAGEMENT_H
#define USER_MANAGEMENT_H

#include "Database.h"
#include <string>

class UserManagement {
public:
    static void menu(Database& db, int currentUserID, std::string* sessionUserName = nullptr);
    static bool editUser(Database& db, int targetUserID, int adminViewerID = 0, std::string* sessionUserName = nullptr);
    static bool addUser(Database& db, bool isAdminAdd = false);
    static std::string getRoleDisplayName(char role);

private:
    UserManagement() = delete;
};

#endif // USER_MANAGEMENT_H
