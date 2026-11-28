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
        UserRoleCounts counts = Query::getUserRoleCounts(db);

        string info = "  Total Users: " + to_string(counts.totalUsers)
                    + " | Admin: " + to_string(counts.adminCount)
                    + " | Staff: " + to_string(counts.staffCount)
                    + " | Student: " + to_string(counts.studentCount)
                    + " | Non-Student: " + to_string(counts.nonStudentCount) + "\n";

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
