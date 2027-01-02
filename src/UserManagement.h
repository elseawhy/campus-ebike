#ifndef USER_MANAGEMENT_H
#define USER_MANAGEMENT_H

#include "Database.h"

class UserManagement {
public:
    static void menu();
    static bool editUser(int targetUserID = 0);
    static bool addUser();

    static std::string getRoleDisplayName(char role) {
        static constexpr const char *codes = "SNEA", *names[] = { "Student", "Non-Student", "Staff", "Admin" };
        for (int index = 0; codes[index]; ++index)
            if (codes[index] == role) return names[index];
        return "Unknown";
    }
};

#endif // USER_MANAGEMENT_H
