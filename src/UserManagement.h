#ifndef USER_MANAGEMENT_H
#define USER_MANAGEMENT_H

#include "Database.h"

class UserManagement {
public:
    static void menu(Database& db, int currentUserID);
    static bool editUser(Database& db, int targetUserID, int adminViewerID = 0);
    static bool addUser(Database& db, int adminUserID = 0);
    static std::string getRoleDisplayName(char role) {
        switch (role) {
            case 'S': return "Student";  case 'N': return "Non-Student";
            case 'E': return "Staff";    case 'A': return "Admin";
            default:  return "Unknown";
        }
    }
};

#endif // USER_MANAGEMENT_H
