#ifndef USER_MANAGEMENT_H
#define USER_MANAGEMENT_H

#include "Database.h"
#include <string>

using namespace std;

class UserManagement {
public:
    UserManagement(Database& db, int userID);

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

    void viewSelectUser();
    void addUser();
    void viewDeletedUser();

    // Shared helper for account creation workflow
    static bool collectAndCreateUser(Database& db, char roleChar, const string& headerTitle);
    static bool editUserField(Database& db,
                              int userID,
                              const string& headerTitle,
                              const string& displayLabel,
                              const string& promptLabel,
                              const string& column,
                              const string& currentValue,
                              string& statusMessage,
                              string* updatedValue = nullptr);
};

#endif // USER_MANAGEMENT_H
