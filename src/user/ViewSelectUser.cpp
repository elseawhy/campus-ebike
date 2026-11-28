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

        if (!result || result.empty()) {
            cout << "No users registered in the system.\n\n";
            Util::pause();
            break;
        }

        int selectedID = Util::paginate(result, "ALL USERS", "Select User");
        if (selectedID <= 0) {
            break;
        }
        bool userSelected = true;
        string statusMessage = "";
        while (userSelected) {
            mysqlpp::StoreQueryResult userResult;
            try {
                userResult = Query::getUserDetails(db, selectedID);
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                Util::pause();
                break;
            }

            if (!userResult || userResult.empty()) {
                cout << "[ERROR] User ID #" << selectedID << " does not exist.\n\n";
                Util::pause();
                break;
            }

            int activeRentals = 0;
            int activeRepairs = 0;
            Query::checkUserDependencies(db, selectedID, activeRentals, activeRepairs);

            char roleChar = userResult[0]["Role"].at(0);
            string username = string(userResult[0]["Username"]);
            string fullName = string(userResult[0]["Name"]);

            string info = "  User ID:        " + string(userResult[0]["UserID"]) + "\n"
                        + "  Role:           " + getRoleDisplayName(roleChar) + " (" + roleChar + ")\n"
                        + "  Full Name:      " + fullName + "\n"
                        + "  Username:       " + username + "\n"
                        + "  Email Address:  " + string(userResult[0]["Email"]) + "\n"
                        + "  Phone Number:   " + string(userResult[0]["PhoneNumber"]) + "\n"
                        + "  Active Rentals: " + to_string(activeRentals) + " bike(s)\n"
                        + "  Open Repairs:   " + to_string(activeRepairs) + " repair job(s)\n";
            if (!statusMessage.empty()) {
                info += "  " + statusMessage + "\n";
            }

            const string options[] = {
                "Update User Details",
                "Delete User",
                "Return to User List"
            };

            statusMessage = "";

            switch (Util::selectMenu("Selected User Details (ID #" + to_string(selectedID) + ")", options, 68, info)) {
                case 1: {
                    // Edit user columns directly from top
                    bool editingUser = true;
                    bool needsReload = false;
                    string editStatus = "";
                    mysqlpp::StoreQueryResult editResult = userResult;
                    while (editingUser) {
                        if (needsReload) {
                            try {
                                editResult = Query::getUserDetails(db, selectedID);
                            } catch (const mysqlpp::Exception& exception) {
                                cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                                Util::pause();
                                break;
                            }

                            if (!editResult || editResult.empty()) {
                                cout << "[ERROR] User ID #" << selectedID << " does not exist.\n\n";
                                Util::pause();
                                userSelected = false;
                                break;
                            }
                        }
                        needsReload = true;

                        char currentRole = editResult[0]["Role"].at(0);
                        string currentUsername = string(editResult[0]["Username"]);
                        string currentName = string(editResult[0]["Name"]);
                        string currentEmail = string(editResult[0]["Email"]);
                        string currentPhone = string(editResult[0]["PhoneNumber"]);

                        string editInfo = "  User ID:        " + string(editResult[0]["UserID"]) + "\n"
                                        + "  Active Rentals: " + to_string(activeRentals) + " bike(s)\n"
                                        + "  Open Repairs:   " + to_string(activeRepairs) + " repair job(s)\n";
                        if (!editStatus.empty()) {
                            editInfo += "  " + editStatus + "\n";
                        }

                        const string editOptions[] = {
                            "Role:           " + getRoleDisplayName(currentRole) + " (" + currentRole + ")",
                            "Full Name:      " + currentName,
                            "Username:       " + currentUsername,
                            "Email Address:  " + currentEmail,
                            "Phone Number:   " + currentPhone,
                            "Reset Password: ********",
                            "Done / Go Back"
                        };

                        editStatus = "";

                        switch (Util::selectMenu("Update User Details (ID #" + to_string(selectedID) + ")", editOptions, 68, editInfo)) {
                            case 1: {
                                const string roleOptions[] = {
                                    "Student (S)",
                                    "Non-Student (N)",
                                    "Staff (E)",
                                    "Admin (A)",
                                    "Cancel"
                                };
                                int roleChoice = Util::selectMenu("Update Role (ID #" + to_string(selectedID) + ")", roleOptions, 60,
                                    "  User: " + currentUsername + " | Current Role: " + getRoleDisplayName(currentRole) + " (" + currentRole + ")\n");
                                char newRole = (roleChoice >= 1 && roleChoice <= 4) ? "SNEA"[roleChoice - 1] : '\0';

                                if (newRole != '\0' && newRole != currentRole) {
                                    if (selectedID == currentUserID && newRole != 'A') {
                                        cout << "[ERROR] You cannot change your own Administrator role.\n\n";
                                        Util::pause();
                                    } else {
                                        try {
                                            Query::updateUserField(db, selectedID, "Role", string(1, newRole));
                                            editStatus = "[SUCCESS] User role updated to " + getRoleDisplayName(newRole) + "!";
                                        } catch (const mysqlpp::Exception& exception) {
                                            Util::clearScreen();
                                            cerr << "[ERROR] Role update failed: " << exception.what() << "\n\n";
                                            Util::pause();
                                        }
                                    }
                                } else {
                                    editStatus = "No changes made.";
                                }
                                break;
                            }
                            case 2:
                                editUserField(db, selectedID, "Change Name (ID #" + to_string(selectedID) + ")",
                                    "Name", "full name", "Name", currentName, editStatus);
                                break;
                            case 3:
                                editUserField(db, selectedID, "Change Username (ID #" + to_string(selectedID) + ")",
                                    "Username", "username", "Username", currentUsername, editStatus);
                                break;
                            case 4:
                                editUserField(db, selectedID, "Change Email (ID #" + to_string(selectedID) + ")",
                                    "Email", "email address", "Email", currentEmail, editStatus);
                                break;
                            case 5:
                                editUserField(db, selectedID, "Change Phone Number (ID #" + to_string(selectedID) + ")",
                                    "Phone Number", "phone number", "PhoneNumber", currentPhone, editStatus);
                                break;
                            case 6: {
                                Util::printHeader("Reset Password for " + currentUsername, 55, '-');
                                string newPassword = Util::readLine("Enter new password (or 0 to cancel): ");
                                if (newPassword.empty() || newPassword == "0") {
                                    editStatus = "Password reset cancelled.";
                                } else if (newPassword != Util::readLine("Confirm new password: ")) {
                                    Util::clearScreen();
                                    cout << "[ERROR] Passwords do not match. Reset cancelled.\n\n";
                                    Util::pause();
                                } else {
                                    try {
                                        Query::updateUserField(db, selectedID, "Password", newPassword);
                                        editStatus = "[SUCCESS] Password for '" + currentUsername + "' has been reset.";
                                    } catch (const mysqlpp::Exception& exception) {
                                        Util::clearScreen();
                                        cerr << "[ERROR] Password reset failed: " << exception.what() << "\n\n";
                                        Util::pause();
                                    }
                                }
                                break;
                            }
                            case 7:
                                editingUser = false;
                                break;
                        }
                    }
                    break;
                }
                case 2: {
                    // Delete User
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
                        if (reason.empty() || reason == "0") {
                            statusMessage = "Deletion cancelled.";
                            break;
                        }

                        if (Util::confirm("Are you sure you want to delete user '" + fullName + "' (" + username + ")? (y/n): ")) {
                            try {
                                Query::deleteUser(db, selectedID, reason);
                                Util::clearScreen();
                                cout << "[SUCCESS] User #" << selectedID << " successfully deleted.\n\n";
                                Util::pause();
                                userSelected = false; // User deleted, exit back to user table
                            } catch (const mysqlpp::Exception& exception) {
                                Util::clearScreen();
                                cerr << "[ERROR] Delete failed: " << exception.what() << "\n\n";
                                Util::pause();
                            }
                        } else {
                            statusMessage = "Deletion cancelled.";
                        }
                    }
                    break;
                }
                case 3:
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

        if (!result || result.empty()) {
            Util::clearScreen();
            cout << "No deleted users found in the system.\n\n";
            Util::pause();
            return;
        }

        int selectedID = Util::paginate(result, "DELETED USERS", "Select User", 6);
        if (selectedID <= 0) {
            break;
        }

        try {
            mysqlpp::StoreQueryResult details = Query::getUserDetails(db, selectedID);
            if (details && !details.empty()) {
                Util::clearScreen();
                Util::printHeader("Deleted User #" + to_string(selectedID), 55, '=');
                cout << "Full Name:        " << details[0]["Name"] << "\n";
                cout << "Username:         " << details[0]["Username"] << "\n";
                cout << "Email Address:    " << details[0]["Email"] << "\n";
                cout << "Phone Number:     " << details[0]["PhoneNumber"] << "\n";
                cout << "Role:             " << getRoleDisplayName(details[0]["Role"].at(0)) << "\n";
                cout << "Deletion Date:    " << (details[0]["DeletionDate"].is_null() ? "N/A" : string(details[0]["DeletionDate"])) << "\n";
                cout << "Deletion Reason:  " << (details[0]["DeletionReason"].is_null() ? "N/A" : string(details[0]["DeletionReason"])) << "\n";
                Util::printDivider(55, '=');
                Util::pause();
            }
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
            Util::pause();
        }
    }
}
