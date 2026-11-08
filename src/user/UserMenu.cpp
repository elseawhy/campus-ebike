#include "user/UserManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

UserManagement::UserManagement(Database& db, int userID, char role)
    : db(db), currentUserID(userID), currentRole(role) {}

string UserManagement::getRoleDisplayName(char role) {
    switch (role) {
        case 'S': return "Student";
        case 'N': return "Non-Student";
        case 'E': return "Staff";
        case 'A': return "Admin";
        default: return "Unknown";
    }
}

void UserManagement::menu() {
    Util::clearScreen();
    while (true) {
        mysqlpp::StoreQueryResult users;
        int totalUsers = 0, adminCount = 0, staffCount = 0, studentCount = 0, nonStudentCount = 0;
        try {
            users = Query::getAllUsers(db);
            totalUsers = static_cast<int>(users.size());
            for (size_t i = 0; i < users.size(); ++i) {
                char roleChar = users[i]["Role"].c_str()[0];
                if (roleChar == 'A') adminCount++;
                else if (roleChar == 'E') staffCount++;
                else if (roleChar == 'S') studentCount++;
                else if (roleChar == 'N') nonStudentCount++;
            }
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to fetch users: " << exception.what() << "\n\n";
        }

        Util::printHeader("User Management", 68, '=');
        cout << "  Total Users: " << totalUsers
             << " | Admin: " << adminCount
             << " | Staff: " << staffCount
             << " | Student: " << studentCount
             << " | Non-Student: " << nonStudentCount << "\n";
        Util::printDivider(68, '-');
        cout << "1. View & Select User\n";
        cout << "2. Add User\n";
        cout << "3. Return to Main Menu\n";
        Util::printDivider(68, '=');

        switch (Util::getChoice()) {
            case 1:
                viewSelectUser();
                Util::clearScreen();
                break;
            case 2:
                addUser();
                Util::clearScreen();
                break;
            case 3:
                Util::clearScreen();
                return;
            default:
                Util::invalidChoice();
        }
    }
}
