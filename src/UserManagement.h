#ifndef USER_MANAGEMENT_H
#define USER_MANAGEMENT_H

#include "Database.h"
#include <string>

class UserManagement {
public:
    UserManagement(Database& db, int userID) : db(db), currentUserID(userID) {}

    void menu();
    static void manageProfile(Database& db, int userID, std::string& currentUserName);
    static void registerAccount(Database& db);
    static std::string getRoleDisplayName(char role);

private:
    Database& db;
    int currentUserID;
};

#endif // USER_MANAGEMENT_H
