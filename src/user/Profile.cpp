#include "user/UserManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

void UserManagement::manageProfile(Database& db, int userID, string& currentUserName) {
    string statusMessage = "";

    while (true) {
        mysqlpp::StoreQueryResult userResult;
        try {
            userResult = Query::getUserDetails(db, userID);
        } catch (const mysqlpp::Exception& exception) {
            Util::clearScreen();
            cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
            Util::pause();
            return;
        }

        if (!userResult || userResult.empty()) {
            Util::clearScreen();
            cout << "[ERROR] Could not load profile details.\n\n";
            Util::pause();
            return;
        }

        string name = userResult[0]["Name"].c_str();
        string username = userResult[0]["Username"].c_str();
        string email = userResult[0]["Email"].c_str();
        string phone = userResult[0]["PhoneNumber"].c_str();
        char role = userResult[0]["Role"].c_str()[0];
        bool isStudent = (role == 'S');

        string info = "  User ID:        " + string(userResult[0]["UserID"].c_str()) + "\n"
                    + "  Role:           " + getRoleDisplayName(role) + " (" + role + ")\n";
        if (!statusMessage.empty()) {
            info += "  Status:         " + statusMessage + "\n";
        }

        string emailOption = "Email Address:  " + email + (isStudent ? " (Read Only)" : "");
        const string options[] = {
            "Full Name:      " + name,
            "Username:       " + username,
            emailOption,
            "Phone Number:   " + phone,
            "Password:       ********",
            "Return to Main Menu"
        };

        int choice = Util::selectMenu("My Profile", options, 76, info);
        statusMessage = "";

        switch (choice) {
            case 1: {
                Util::printHeader("Change Name", 55, '-');
                cout << "Current Name: " << name << "\n\n";
                string newName = Util::readLine("Enter new full name (or press Enter to cancel): ");
                if (newName.empty() || newName == name) {
                    statusMessage = "No changes made.";
                } else {
                    try {
                        Query::updateUserName(db, userID, newName);
                        currentUserName = newName; // update session display name
                        statusMessage = "[SUCCESS] Name updated successfully!";
                    } catch (const mysqlpp::Exception& exception) {
                        Util::clearScreen();
                        cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                        Util::pause();
                    }
                }
                break;
            }
            case 2: {
                Util::printHeader("Change Username", 55, '-');
                cout << "Current Username: " << username << "\n\n";
                string newUsername = Util::readLine("Enter new username (or press Enter to cancel): ");
                if (newUsername.empty() || newUsername == username) {
                    statusMessage = "No changes made.";
                } else if (Query::usernameExists(db, newUsername, userID)) {
                    Util::clearScreen();
                    cout << "[ERROR] The username '" << newUsername << "' is already taken.\n\n";
                    Util::pause();
                } else {
                    try {
                        Query::updateUserUsername(db, userID, newUsername);
                        statusMessage = "[SUCCESS] Username updated successfully!";
                    } catch (const mysqlpp::Exception& exception) {
                        Util::clearScreen();
                        cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                        Util::pause();
                    }
                }
                break;
            }
            case 3: {
                if (isStudent) {
                    statusMessage = "[ERROR] Institutional email addresses cannot be modified.";
                    break;
                }
                Util::printHeader("Change Email", 55, '-');
                cout << "Current Email: " << email << "\n\n";
                string newEmail = Util::readLine("Enter new email address (or press Enter to cancel): ");
                if (newEmail.empty() || newEmail == email) {
                    statusMessage = "No changes made.";
                } else if (Query::emailExists(db, newEmail, userID)) {
                    Util::clearScreen();
                    cout << "[ERROR] The email '" << newEmail << "' is already in use by another account.\n\n";
                    Util::pause();
                } else {
                    try {
                        Query::updateUserEmail(db, userID, newEmail);
                        statusMessage = "[SUCCESS] Email updated successfully!";
                    } catch (const mysqlpp::Exception& exception) {
                        Util::clearScreen();
                        cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                        Util::pause();
                    }
                }
                break;
            }
            case 4: {
                Util::printHeader("Change Phone Number", 55, '-');
                cout << "Current Phone Number: " << phone << "\n\n";
                string newPhone = Util::readLine("Enter new phone number (or press Enter to cancel): ");
                if (newPhone.empty() || newPhone == phone) {
                    statusMessage = "No changes made.";
                } else {
                    try {
                        Query::updateUserPhone(db, userID, newPhone);
                        statusMessage = "[SUCCESS] Phone number updated successfully!";
                    } catch (const mysqlpp::Exception& exception) {
                        Util::clearScreen();
                        cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                        Util::pause();
                    }
                }
                break;
            }
            case 5: {
                Util::printHeader("Change Password", 55, '-');
                string currentPassword = Util::readLine("Enter Current Password (or 0 to cancel): ");
                if (currentPassword.empty() || currentPassword == "0") {
                    statusMessage = "Password change cancelled.";
                    break;
                }

                try {
                    if (!Query::verifyPassword(db, userID, currentPassword)) {
                        Util::clearScreen();
                        cout << "[ERROR] Current password is incorrect.\n\n";
                        Util::pause();
                        break;
                    }
                } catch (const mysqlpp::Exception& exception) {
                    Util::clearScreen();
                    cerr << "[ERROR] Verification query failed: " << exception.what() << "\n\n";
                    Util::pause();
                    break;
                }

                string newPassword = Util::readLine("Enter New Password (or 0 to cancel): ");
                if (newPassword.empty() || newPassword == "0") {
                    statusMessage = "Password change cancelled.";
                    break;
                }

                if (newPassword == currentPassword) {
                    statusMessage = "New password cannot be the same as current password. No changes made.";
                    break;
                }

                string confirmPassword = Util::readLine("Confirm New Password: ");
                if (newPassword != confirmPassword) {
                    Util::clearScreen();
                    cout << "[ERROR] Passwords do not match. Change cancelled.\n\n";
                    Util::pause();
                    break;
                }

                try {
                    Query::updateUserPassword(db, userID, newPassword);
                    statusMessage = "[SUCCESS] Password changed successfully!";
                } catch (const mysqlpp::Exception& exception) {
                    Util::clearScreen();
                    cerr << "[ERROR] Password change failed: " << exception.what() << "\n\n";
                    Util::pause();
                }
                break;
            }
            case 6:
                return;
        }
    }
}
