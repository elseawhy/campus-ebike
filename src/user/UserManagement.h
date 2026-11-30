#ifndef USER_MANAGEMENT_H
#define USER_MANAGEMENT_H

#include "Database.h"
#include <string>

class UserManagement {
public:
    UserManagement(Database& db, int userID);

    // Admin-only User Management subsystem menu
    void menu();

    // Self-service profile management for any logged-in user
    static void manageProfile(Database& db, int userID, std::string& currentUserName);

    // Self-service account registration from auth menu
    static void registerAccount(Database& db);

    // Helper for role names
    static std::string getRoleDisplayName(char role);

private:
    Database& db;
    int currentUserID;

    void viewSelectUser();
    void addUser();
    void viewDeletedUser();

    // Shared helpers for account creation and profile/admin editing
    static void collectAndCreateUser(Database& db, char roleChar, const std::string& headerTitle);
    static void editUserField(Database& db,
                              int userID,
                              const std::string& headerTitle,
                              const std::string& displayLabel,
                              const std::string& promptLabel,
                              const std::string& column,
                              const std::string& currentValue,
                              std::string& statusMessage,
                              std::string* updatedValue = nullptr);
    static bool promptConfirmedPassword(const std::string& prompt,
                                        const std::string& cancelStatus,
                                        std::string& outPassword,
                                        std::string& statusMessage,
                                        const std::string& disallowSameAs = "",
                                        bool retryUntilValid = false);
};

#endif // USER_MANAGEMENT_H
