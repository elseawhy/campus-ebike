#ifndef USER_MANAGEMENT_H
#define USER_MANAGEMENT_H

#include "Database.h"
#include <string>

class UserManagement {
public:
    static void menu(Database& db, int currentUserID);
    static void manageProfile(Database& db, int userID, std::string& currentUserName);
    static void addUser(Database& db, int currentUserID = 0);
    static std::string getRoleDisplayName(char role);

private:
    UserManagement() = delete;
};

#endif // USER_MANAGEMENT_H
