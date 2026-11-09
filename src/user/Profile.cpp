#include "user/UserManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

void UserManagement::manageProfile(Database& db, int userID, string& currentUserName) {
    Util::clearScreen();
    while (true) {
        mysqlpp::StoreQueryResult userResult;
        try {
            userResult = Query::getUserDetails(db, userID);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
            Util::pause();
            return;
        }

        if (!userResult || userResult.empty()) {
            cout << "[ERROR] Could not load profile details.\n\n";
            Util::pause();
            return;
        }

        string currentName = userResult[0]["Name"].c_str();
        string currentUsername = userResult[0]["Username"].c_str();
        string currentEmail = userResult[0]["Email"].c_str();
        string currentPhone = userResult[0]["PhoneNumber"].c_str();
        char role = userResult[0]["Role"].c_str()[0];
        bool isStudent = (role == 'S');

        Util::printHeader("My Profile", 55, '=');
        cout << "  User ID:        " << userResult[0]["UserID"] << "\n";
        cout << "  Role:           " << getRoleDisplayName(role)
             << " (" << role << ")\n";
        Util::printDivider(55, '-');
        cout << "  [1] Full Name:      " << currentName << "\n";
        cout << "  [2] Username:       " << currentUsername << "\n";
        cout << "  [3] Email Address:  " << currentEmail;
        if (isStudent) {
            cout << " (Institutional - Read Only)";
        }
        cout << "\n";
        cout << "  [4] Phone Number:   " << currentPhone << "\n";
        cout << "  [5] Password:       ********\n";
        Util::printDivider(55, '-');
        cout << "1. Update Profile\n";
        cout << "2. Return to Main Menu\n";
        Util::printDivider(55, '=');

        switch (Util::getInput()) {
            case 1: {
                int selectedRow = Util::getInput("Enter row number to edit (1-5, or 0 to cancel): ");
                if (selectedRow <= 0) {
                    Util::clearScreen();
                    cout << "No changes made.\n\n";
                    break;
                }
                if (selectedRow == 3 && isStudent) {
                    Util::clearScreen();
                    cout << "[ERROR] Institutional email addresses cannot be modified.\n\n";
                    Util::pause();
                    break;
                }

                switch (selectedRow) {
                    case 1: {
                Util::clearScreen();
                Util::printHeader("Change Name", 55, '-');
                cout << "Current Name: " << currentName << "\n\n";
                string newName = Util::readLine("Enter new full name (or press Enter to cancel): ");
                if (newName.empty() || newName == currentName) {
                    Util::clearScreen();
                    cout << "No changes made.\n\n";
                } else {
                    try {
                        Query::updateUserName(db, userID, newName);
                        currentUserName = newName; // update session display name
                        Util::clearScreen();
                        cout << "[SUCCESS] Name updated successfully!\n\n";
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                        Util::pause();
                    }
                }
                break;
            }
            case 2: {
                Util::clearScreen();
                Util::printHeader("Change Username", 55, '-');
                cout << "Current Username: " << currentUsername << "\n\n";
                string newUsername = Util::readLine("Enter new username (or press Enter to cancel): ");
                if (newUsername.empty() || newUsername == currentUsername) {
                    Util::clearScreen();
                    cout << "No changes made.\n\n";
                } else {
                    if (Query::usernameExists(db, newUsername, userID)) {
                        Util::clearScreen();
                        cout << "[ERROR] The username '" << newUsername << "' is already taken.\n\n";
                        Util::pause();
                    } else {
                        try {
                            Query::updateUserUsername(db, userID, newUsername);
                            Util::clearScreen();
                            cout << "[SUCCESS] Username updated successfully!\n\n";
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    }
                }
                break;
            }
            case 3: {
                Util::clearScreen();
                Util::printHeader("Change Email", 55, '-');
                cout << "Current Email: " << currentEmail << "\n\n";
                string newEmail = Util::readLine("Enter new email address (or press Enter to cancel): ");
                if (newEmail.empty() || newEmail == currentEmail) {
                    Util::clearScreen();
                    cout << "No changes made.\n\n";
                } else {
                    if (Query::emailExists(db, newEmail, userID)) {
                        Util::clearScreen();
                        cout << "[ERROR] The email '" << newEmail << "' is already in use by another account.\n\n";
                        Util::pause();
                    } else {
                        try {
                            Query::updateUserEmail(db, userID, newEmail);
                            Util::clearScreen();
                            cout << "[SUCCESS] Email updated successfully!\n\n";
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    }
                }
                break;
            }
            case 4: {
                Util::clearScreen();
                Util::printHeader("Change Phone Number", 55, '-');
                cout << "Current Phone Number: " << currentPhone << "\n\n";
                string newPhone = Util::readLine("Enter new phone number (or press Enter to cancel): ");
                if (newPhone.empty() || newPhone == currentPhone) {
                    Util::clearScreen();
                    cout << "No changes made.\n\n";
                } else {
                    try {
                        Query::updateUserPhone(db, userID, newPhone);
                        Util::clearScreen();
                        cout << "[SUCCESS] Phone number updated successfully!\n\n";
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                        Util::pause();
                    }
                }
                break;
            }
            case 5: {
                Util::clearScreen();
                Util::printHeader("Change Password", 55, '-');
                string currentPassword = Util::readLine("Enter Current Password (or 0 to cancel): ");
                if (currentPassword.empty() || currentPassword == "0") {
                    Util::clearScreen();
                    cout << "Password change cancelled.\n\n";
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
                    cerr << "[ERROR] Verification query failed: " << exception.what() << "\n\n";
                    Util::pause();
                    break;
                }

                string newPassword = Util::readLine("Enter New Password (or 0 to cancel): ");
                if (newPassword.empty() || newPassword == "0") {
                    Util::clearScreen();
                    cout << "Password change cancelled.\n\n";
                    break;
                }

                if (newPassword == currentPassword) {
                    Util::clearScreen();
                    cout << "New password cannot be the same as current password. No changes made.\n\n";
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
                    Util::clearScreen();
                    cout << "[SUCCESS] Password changed successfully!\n\n";
                } catch (const mysqlpp::Exception& exception) {
                    cerr << "[ERROR] Password change failed: " << exception.what() << "\n\n";
                    Util::pause();
                }
                break;
            }
            default:
                Util::clearScreen();
                cout << "[ERROR] Invalid row number. Please choose between 1 and 5.\n\n";
                Util::pause();
                break;
        }
        break;
    }
    case 2:
        Util::clearScreen();
        return;
    default:
        Util::invalidChoice();
        break;
}
    }
}
