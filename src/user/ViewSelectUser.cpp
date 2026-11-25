#include "user/UserManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

void UserManagement::viewSelectUser() {
    int currentPage = 0;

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

        int selectedID = Util::paginate(result, currentPage, "ALL USERS", "Select User");
        if (selectedID == 0) {
            break;
        }
        if (selectedID > 0) {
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

                char roleChar = userResult[0]["Role"].c_str()[0];
                string username = userResult[0]["Username"].c_str();
                string fullName = userResult[0]["Name"].c_str();
                string email = userResult[0]["Email"].c_str();
                string phone = userResult[0]["PhoneNumber"].c_str();

                string info = "  User ID:        " + string(userResult[0]["UserID"].c_str()) + "\n"
                            + "  Role:           " + getRoleDisplayName(roleChar) + " (" + roleChar + ")\n"
                            + "  Full Name:      " + fullName + "\n"
                            + "  Username:       " + username + "\n"
                            + "  Email Address:  " + email + "\n"
                            + "  Phone Number:   " + phone + "\n"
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

                int choice = Util::selectMenu("Selected User Details (ID #" + to_string(selectedID) + ")", options, 68, info);
                statusMessage = "";

                switch (choice) {
                    case 1: {
                        // Edit user columns directly from top
                        bool editingUser = true;
                        string editStatus = "";
                        while (editingUser) {
                            mysqlpp::StoreQueryResult editResult;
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

                            char currentRole = editResult[0]["Role"].c_str()[0];
                            string currentUsername = editResult[0]["Username"].c_str();
                            string currentName = editResult[0]["Name"].c_str();
                            string currentEmail = editResult[0]["Email"].c_str();
                            string currentPhone = editResult[0]["PhoneNumber"].c_str();

                            string editInfo = "  User ID:        " + string(editResult[0]["UserID"].c_str()) + "\n"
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

                            int colChoice = Util::selectMenu("Update User Details (ID #" + to_string(selectedID) + ")", editOptions, 68, editInfo);
                            editStatus = "";

                            switch (colChoice) {
                                case 1: {
                                    const string roleOptions[] = {
                                        "Student (S)",
                                        "Non-Student / Public (N)",
                                        "Staff (E)",
                                        "Admin (A)",
                                        "Cancel"
                                    };
                                    string roleInfo = "  User: " + currentUsername + " | Current Role: " + getRoleDisplayName(currentRole) + " (" + currentRole + ")\n";
                                    int roleChoice = Util::selectMenu("Update Role (ID #" + to_string(selectedID) + ")", roleOptions, 60, roleInfo);
                                    char newRole = (roleChoice == 1) ? 'S' : (roleChoice == 2) ? 'N' : (roleChoice == 3) ? 'E' : (roleChoice == 4) ? 'A' : '\0';

                                    if (newRole != '\0' && newRole != currentRole) {
                                        if (selectedID == currentUserID && newRole != 'A') {
                                            cout << "[ERROR] You cannot change your own Administrator role.\n\n";
                                            Util::pause();
                                        } else {
                                            try {
                                                Query::updateUserRole(db, selectedID, newRole);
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
                                case 2: {
                                    Util::printHeader("Change Name (ID #" + to_string(selectedID) + ")", 55, '-');
                                    cout << "Current Name: " << currentName << "\n\n";
                                    string newName = Util::readLine("Enter new full name (or press Enter to cancel): ");
                                    if (newName.empty() || newName == currentName) {
                                        editStatus = "No changes made.";
                                    } else {
                                        try {
                                            Query::updateUserName(db, selectedID, newName);
                                            editStatus = "[SUCCESS] Name updated successfully!";
                                        } catch (const mysqlpp::Exception& exception) {
                                            Util::clearScreen();
                                            cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                                            Util::pause();
                                        }
                                    }
                                    break;
                                }
                                case 3: {
                                    Util::printHeader("Change Username (ID #" + to_string(selectedID) + ")", 55, '-');
                                    cout << "Current Username: " << currentUsername << "\n\n";
                                    string newUsername = Util::readLine("Enter new username (or press Enter to cancel): ");
                                    if (newUsername.empty() || newUsername == currentUsername) {
                                        editStatus = "No changes made.";
                                    } else if (Query::usernameExists(db, newUsername, selectedID)) {
                                        Util::clearScreen();
                                        cout << "[ERROR] The username '" << newUsername << "' is already taken.\n\n";
                                        Util::pause();
                                    } else {
                                        try {
                                            Query::updateUserUsername(db, selectedID, newUsername);
                                            editStatus = "[SUCCESS] Username updated successfully!";
                                        } catch (const mysqlpp::Exception& exception) {
                                            Util::clearScreen();
                                            cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                                            Util::pause();
                                        }
                                    }
                                    break;
                                }
                                case 4: {
                                    Util::printHeader("Change Email (ID #" + to_string(selectedID) + ")", 55, '-');
                                    cout << "Current Email: " << currentEmail << "\n\n";
                                    string newEmail = Util::readLine("Enter new email address (or press Enter to cancel): ");
                                    if (newEmail.empty() || newEmail == currentEmail) {
                                        editStatus = "No changes made.";
                                    } else if (Query::emailExists(db, newEmail, selectedID)) {
                                        Util::clearScreen();
                                        cout << "[ERROR] The email '" << newEmail << "' is already in use by another user.\n\n";
                                        Util::pause();
                                    } else {
                                        try {
                                            Query::updateUserEmail(db, selectedID, newEmail);
                                            editStatus = "[SUCCESS] Email updated successfully!";
                                        } catch (const mysqlpp::Exception& exception) {
                                            Util::clearScreen();
                                            cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                                            Util::pause();
                                        }
                                    }
                                    break;
                                }
                                case 5: {
                                    Util::printHeader("Change Phone Number (ID #" + to_string(selectedID) + ")", 55, '-');
                                    cout << "Current Phone Number: " << currentPhone << "\n\n";
                                    string newPhone = Util::readLine("Enter new phone number (or press Enter to cancel): ");
                                    if (newPhone.empty() || newPhone == currentPhone) {
                                        editStatus = "No changes made.";
                                    } else {
                                        try {
                                            Query::updateUserPhone(db, selectedID, newPhone);
                                            editStatus = "[SUCCESS] Phone number updated successfully!";
                                        } catch (const mysqlpp::Exception& exception) {
                                            Util::clearScreen();
                                            cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                                            Util::pause();
                                        }
                                    }
                                    break;
                                }
                                case 6: {
                                    Util::printHeader("Reset Password for " + currentUsername, 55, '-');
                                    string newPassword = Util::readLine("Enter new password (or 0 to cancel): ");
                                    if (newPassword.empty() || newPassword == "0") {
                                        editStatus = "Password reset cancelled.";
                                    } else {
                                        string confirmPassword = Util::readLine("Confirm new password: ");
                                        if (newPassword != confirmPassword) {
                                            Util::clearScreen();
                                            cout << "[ERROR] Passwords do not match. Reset cancelled.\n\n";
                                            Util::pause();
                                        } else {
                                            try {
                                                Query::updateUserPassword(db, selectedID, newPassword);
                                                editStatus = "[SUCCESS] Password for '" + currentUsername + "' has been reset.";
                                            } catch (const mysqlpp::Exception& exception) {
                                                Util::clearScreen();
                                                cerr << "[ERROR] Password reset failed: " << exception.what() << "\n\n";
                                                Util::pause();
                                            }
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
    }

void UserManagement::viewDeletedUser() {
    int currentPage = 0;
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

        int selectedID = Util::paginate(result, currentPage, "DELETED USERS", "Select User", 6);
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
                cout << "Role:             " << getRoleDisplayName(details[0]["Role"].c_str()[0]) << "\n";
                cout << "Deletion Date:    " << (details[0]["DeletionDate"].is_null() ? "N/A" : details[0]["DeletionDate"].c_str()) << "\n";
                cout << "Deletion Reason:  " << (details[0]["DeletionReason"].is_null() ? "N/A" : details[0]["DeletionReason"].c_str()) << "\n";
                Util::printDivider(55, '=');
                Util::pause();
            }
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
            Util::pause();
        }
    }
}
