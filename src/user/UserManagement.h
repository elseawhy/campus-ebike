#ifndef USER_MANAGEMENT_H
#define USER_MANAGEMENT_H

#include "Database.h"
#include <string>

using namespace std;

class UserManagement {
public:
    UserManagement(Database& db, int userID, char role);

    // Admin-only User Management subsystem menu
    void menu();

    // Self-service profile management for any logged-in user
    static void manageProfile(Database& db, int userID, string& currentUserName);

    // Self-service account registration from auth menu
    static void registerAccount(Database& db);

    // Helper for role names
    static string getRoleDisplayName(char role);

private:
    Database& db;
    int currentUserID;
    char currentRole; // Strictly 'A' for UserManagement instance

    void viewSelectUser();
    void addUser();

    // Shared helper for account creation workflow
    static bool collectAndCreateUser(Database& db, char roleChar, const string& headerTitle);
};

#endif // USER_MANAGEMENT_H
