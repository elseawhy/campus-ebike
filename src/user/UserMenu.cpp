#include "user/UserManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

UserManagement::UserManagement(Database& db, int userID)
    : db(db), currentUserID(userID) {}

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
    while (true) {
        mysqlpp::StoreQueryResult users;
        int totalUsers = 0, adminCount = 0, staffCount = 0, studentCount = 0, nonStudentCount = 0;
        try {
            users = Query::getAllUsers(db);
            totalUsers = static_cast<int>(users.size());
            for (size_t i = 0; i < users.size(); ++i) {
                switch (users[i]["Role"].c_str()[0]) {
                    case 'A': adminCount++; break;
                    case 'E': staffCount++; break;
                    case 'S': studentCount++; break;
                    case 'N': nonStudentCount++; break;
                }
            }
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to fetch users: " << exception.what() << "\n\n";
        }

        string info = "  Total Users: " + to_string(totalUsers)
                    + " | Admin: " + to_string(adminCount)
                    + " | Staff: " + to_string(staffCount)
                    + " | Student: " + to_string(studentCount)
                    + " | Non-Student: " + to_string(nonStudentCount) + "\n";

        const string options[] = {
            "View & Select User",
            "Add User",
            "View Deleted User",
            "Return to Main Menu"
        };

        switch (Util::selectMenu("User Management", options, 68, info)) {
            case 1:
                viewSelectUser();
                break;
            case 2:
                addUser();
                break;
            case 3:
                viewDeletedUser();
                break;
            case 4:
                return;
            default:
                break;
        }
    }
}
