#ifndef USER_MANAGEMENT_H
#define USER_MANAGEMENT_H

#include "Database.h"
#include <string>

class UserManagement {
public:
    static void menu(Database& db, int currentUserID);
    static bool editUser(Database& db, int targetUserID, int adminViewerID = 0);
    static bool addUser(Database& db, bool isAdminAdd = false, int adminUserID = 0);
    static std::string getRoleDisplayName(char role);

private:
    UserManagement() = delete;
};

#endif // USER_MANAGEMENT_H
