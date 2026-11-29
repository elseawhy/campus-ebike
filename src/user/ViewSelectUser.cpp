#include "user/UserManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

void UserManagement::viewSelectUser() {
    while (true) {
        mysqlpp::StoreQueryResult result;
        try {
            result = Query::getAllUsers(db);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query users: " << exception.what() << "\n\n";
            Util::pause();
            break;
        }

        if (result.empty()) {
            cout << "No users registered in the system.\n\n";
            Util::pause();
            break;
        }

        int selectedID = Util::paginate(result, "ALL USERS", "Select User");
        if (selectedID <= 0) {
            break;
        }

        bool userSelected = true;
        string statusMessage;
        while (userSelected) {
            mysqlpp::StoreQueryResult userResult;
            try {
                userResult = Query::getUserDetails(db, selectedID, true);
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                Util::pause();
                break;
            }

            if (userResult.empty()) {
                cout << "[ERROR] User ID #" << selectedID << " does not exist.\n\n";
                Util::pause();
                break;
            }

            char currentRole = userResult[0]["Role"].at(0);
            string currentUsername = string(userResult[0]["Username"]);
            string currentName = string(userResult[0]["Name"]);
            string currentEmail = string(userResult[0]["Email"]);
            string currentPhone = string(userResult[0]["PhoneNumber"]);
            int activeRentals = static_cast<int>(userResult[0]["ActiveRentals"]);
            int activeRepairs = static_cast<int>(userResult[0]["ActiveRepairs"]);

            string info = "  User ID:        " + string(userResult[0]["UserID"]) + "\n"
                        + "  Active Rentals: " + to_string(activeRentals) + " bike(s)\n"
                        + "  Open Repairs:   " + to_string(activeRepairs) + " repair job(s)\n";
            if (!statusMessage.empty()) {
                info += "  " + statusMessage + "\n";
            }

            const string options[] = {
                "Role:           " + getRoleDisplayName(currentRole) + " (" + currentRole + ")",
                "Full Name:      " + currentName,
                "Username:       " + currentUsername,
                "Email Address:  " + currentEmail,
                "Phone Number:   " + currentPhone,
                "Reset Password: ********",
                "Delete User Account",
                "Return to User List"
            };

            statusMessage.clear();

            switch (Util::selectMenu("Selected User (ID #" + to_string(selectedID) + ")", options, 68, info)) {
                case 1: {
                    const string roleOptions[] = {
                        "Student (S)", "Non-Student (N)", "Staff (E)", "Admin (A)", "Cancel"
                    };
                    int roleChoice = Util::selectMenu("Update Role (ID #" + to_string(selectedID) + ")", roleOptions, 60,
                        "  User: " + currentUsername + " | Current Role: " + getRoleDisplayName(currentRole) + " (" + currentRole + ")\n");
                    char newRole = (roleChoice >= 1 && roleChoice <= 4) ? "SNEA"[roleChoice - 1] : '\0';

                    if (newRole == '\0' || newRole == currentRole) {
                        statusMessage = "No changes made.";
                    } else if (selectedID == currentUserID && newRole != 'A') {
                        cout << "[ERROR] You cannot change your own Administrator role.\n\n";
                        Util::pause();
                    } else {
                        try {
                            Query::updateUserField(db, selectedID, "Role", string(1, newRole));
                            statusMessage = "[SUCCESS] User role updated to " + getRoleDisplayName(newRole) + "!";
                        } catch (const mysqlpp::Exception& exception) {
                            Util::clearScreen();
                            cerr << "[ERROR] Role update failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    }
                    break;
                }
                case 2:
                    editUserField(db, selectedID, "Change Name (ID #" + to_string(selectedID) + ")",
                        "Name", "full name", "Name", currentName, statusMessage);
                    break;
                case 3:
                    editUserField(db, selectedID, "Change Username (ID #" + to_string(selectedID) + ")",
                        "Username", "username", "Username", currentUsername, statusMessage);
                    break;
                case 4:
                    editUserField(db, selectedID, "Change Email (ID #" + to_string(selectedID) + ")",
                        "Email", "email address", "Email", currentEmail, statusMessage);
                    break;
                case 5:
                    editUserField(db, selectedID, "Change Phone Number (ID #" + to_string(selectedID) + ")",
                        "Phone Number", "phone number", "PhoneNumber", currentPhone, statusMessage);
                    break;
                case 6: {
                    Util::printHeader("Reset Password for " + currentUsername, 55, '-');
                    string newPassword;
                    if (promptConfirmedPassword("Enter new password (or 0 to cancel): ",
                                                "Password reset cancelled.",
                                                newPassword, statusMessage)) {
                        try {
                            Query::updateUserField(db, selectedID, "Password", newPassword);
                            statusMessage = "[SUCCESS] Password for '" + currentUsername + "' has been reset.";
                        } catch (const mysqlpp::Exception& exception) {
                            Util::clearScreen();
                            cerr << "[ERROR] Password reset failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    }
                    break;
                }
                case 7: {
                    Util::printHeader("Delete User Account (ID #" + to_string(selectedID) + ")", 60, '-');
                    if (selectedID == currentUserID) {
                        cout << "[ERROR] You cannot delete your own Administrator account.\n\n";
                        Util::pause();
                    } else if (activeRentals > 0) {
                        cout << "[ERROR] Cannot delete user: Account has " << activeRentals
                             << " active rental(s). Active rentals must be returned first.\n\n";
                        Util::pause();
                    } else if (activeRepairs > 0) {
                        cout << "[ERROR] Cannot delete user: Staff member is currently assigned to " << activeRepairs
                             << " open repair job(s). Please reassign or complete repairs first.\n\n";
                        Util::pause();
                    } else {
                        cout << "WARNING: Deleting a user account will deactivate their access.\n\n";
                        string reason = Util::readLine("Enter reason for deletion (or 0 to cancel): ");
                        if (reason.empty() || reason == "0" ||
                            !Util::confirm("Are you sure you want to delete user '" + currentName + "' (" + currentUsername + ")? (y/n): ")) {
                            statusMessage = "Deletion cancelled.";
                        } else {
                            try {
                                Query::deleteUser(db, selectedID, reason);
                                Util::clearScreen();
                                cout << "[SUCCESS] User #" << selectedID << " successfully deleted.\n\n";
                                Util::pause();
                                userSelected = false;
                            } catch (const mysqlpp::Exception& exception) {
                                Util::clearScreen();
                                cerr << "[ERROR] Delete failed: " << exception.what() << "\n\n";
                                Util::pause();
                            }
                        }
                    }
                    break;
                }
                case 8:
                    userSelected = false;
                    break;
            }
        }
    }
}

void UserManagement::viewDeletedUser() {
    while (true) {
        mysqlpp::StoreQueryResult result;
        try {
            result = Query::getDeletedUsers(db);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query deleted users: " << exception.what() << "\n\n";
            Util::pause();
            return;
        }

        if (result.empty()) {
            Util::clearScreen();
            cout << "No deleted users found in the system.\n\n";
            Util::pause();
            return;
        }

        int rowIndex = -1;
        int selectedID = Util::paginate(result, "DELETED USERS", "Select User", 6, &rowIndex);
        if (selectedID <= 0 || rowIndex < 0) {
            break;
        }

        const mysqlpp::Row& row = result[rowIndex];
        Util::clearScreen();
        Util::printHeader("Deleted User #" + to_string(selectedID), 55, '=');
        cout << "Full Name:        " << row["Full Name"] << "\n"
             << "Username:         " << row["Username"] << "\n"
             << "Email Address:    " << row["Email"] << "\n"
             << "Phone Number:     " << row["PhoneNumber"] << "\n"
             << "Role:             " << row["Role"] << "\n"
             << "Deletion Date:    " << row["Deletion Date"] << "\n"
             << "Deletion Reason:  " << row["Deletion Reason"] << "\n";
        Util::printDivider(55, '=');
        Util::pause();
    }
}
