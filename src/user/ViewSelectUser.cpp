#include "user/UserManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>
#include <limits>

using namespace std;

void UserManagement::viewSelectUser() {
    size_t currentPage = 0;
    bool running = true;

    Util::clearScreen();
    while (running) {
        mysqlpp::StoreQueryResult result;

        try {
            result = Query::getAllUsers(db);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query users: " << exception.what() << "\n\n";
            Util::pause();
            break;
        }

        if (!result || result.empty()) {
            Util::printDivider(60, '-');
            cout << "No users registered in the system.\n";
            Util::printDivider(60, '-');
            Util::pause();
            break;
        }

        size_t totalUsers = result.size();
        size_t totalPages = (totalUsers + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;
        if (currentPage >= totalPages) currentPage = totalPages - 1;

        size_t startIndex = currentPage * Util::PAGE_SIZE;
        size_t endIndex = (startIndex + Util::PAGE_SIZE < totalUsers) ? (startIndex + Util::PAGE_SIZE) : totalUsers;

        // Dynamic column width calculation for current page
        size_t colId = string("User ID").length();
        size_t colRole = string("Role").length();
        size_t colUser = string("Username").length();
        size_t colName = string("Full Name").length();
        size_t colEmail = string("Email Address").length();

        for (size_t i = startIndex; i < endIndex; ++i) {
            if (result[i]["UserID"].length() > colId) colId = result[i]["UserID"].length();
            if (getRoleDisplayName(result[i]["Role"].c_str()[0]).length() > colRole)
                colRole = getRoleDisplayName(result[i]["Role"].c_str()[0]).length();
            if (result[i]["Username"].length() > colUser) colUser = result[i]["Username"].length();
            if (result[i]["Name"].length() > colName) colName = result[i]["Name"].length();
            if (result[i]["Email"].length() > colEmail) colEmail = result[i]["Email"].length();
        }

        size_t padId    = colId + 2;
        size_t padRole  = colRole + 2;
        size_t padUser  = colUser + 2;
        size_t padName  = colName + 2;
        size_t padEmail = colEmail;

        size_t tableWidth = padId + padRole + padUser + padName + padEmail;
        size_t minNavWidth = 66; // "[1] Previous Page | [2] Next Page | [3] Select User | [4] Go Back"
        int totalWidth = static_cast<int>(tableWidth > minNavWidth ? tableWidth : minNavWidth);

        Util::printHeader("ALL USERS (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")", totalWidth, '=');
        cout << left << setw(padId)    << "User ID"
             << setw(padRole)  << "Role"
             << setw(padUser)  << "Username"
             << setw(padName)  << "Full Name"
             << setw(padEmail) << "Email Address" << "\n";
        Util::printDivider(totalWidth, '-');

        for (size_t i = startIndex; i < endIndex; ++i) {
            cout << left << setw(padId)    << result[i]["UserID"]
                 << setw(padRole)  << getRoleDisplayName(result[i]["Role"].c_str()[0])
                 << setw(padUser)  << result[i]["Username"]
                 << setw(padName)  << result[i]["Name"]
                 << setw(padEmail) << result[i]["Email"] << "\n";
        }
        Util::printDivider(totalWidth, '-');
        cout << "[1] Previous Page | [2] Next Page | [3] Select User | [4] Go Back\n";
        Util::printDivider(totalWidth, '=');

        switch (Util::getChoice()) {
            case 1:
                Util::clearScreen();
                if (currentPage > 0) {
                    currentPage--;
                } else {
                    cout << "Notice: You are already on the first page.\n\n";
                }
                break;
            case 2:
                Util::clearScreen();
                if (currentPage + 1 < totalPages) {
                    currentPage++;
                } else {
                    cout << "Notice: You are already on the last page.\n\n";
                }
                break;
            case 3: {
                int selectedID = Util::getChoice("Enter User ID to select (or 0 to cancel): ");
                if (selectedID <= 0) {
                    Util::clearScreen();
                    break;
                }

                Util::clearScreen();
                bool userSelected = true;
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

                    Util::printHeader("Selected User Details (ID #" + to_string(selectedID) + ")", 65, '=');
                    cout << "  User ID:        " << userResult[0]["UserID"] << "\n";
                    cout << "  Role:           " << getRoleDisplayName(userResult[0]["Role"].c_str()[0])
                         << " (" << userResult[0]["Role"] << ")\n";
                    cout << "  Username:       " << userResult[0]["Username"] << "\n";
                    cout << "  Full Name:      " << userResult[0]["Name"] << "\n";
                    cout << "  Email Address:  " << userResult[0]["Email"] << "\n";
                    cout << "  Phone Number:   " << userResult[0]["PhoneNumber"] << "\n";
                    cout << "  Active Rentals: " << activeRentals << " bike(s)\n";
                    cout << "  Open Repairs:   " << activeRepairs << " repair job(s)\n";
                    Util::printDivider(65, '-');
                    cout << "1. Update User Role\n";
                    cout << "2. Change Name\n";
                    cout << "3. Change Username\n";
                    cout << "4. Change Email\n";
                    cout << "5. Change Phone Number\n";
                    cout << "6. Reset Password\n";
                    cout << "7. Delete User\n";
                    cout << "8. Return to User List\n";
                    Util::printDivider(65, '=');

                    int userChoice = Util::getChoice();
                    if (userChoice == 1) {
                        // Update User Role
                        Util::clearScreen();
                        Util::printHeader("Update Role for " + string(userResult[0]["Username"].c_str()), 55, '-');
                        cout << "Current Role: " << getRoleDisplayName(userResult[0]["Role"].c_str()[0]) << "\n\n";
                        cout << "Select new role:\n";
                        cout << "  [1] Student (S)\n";
                        cout << "  [2] Non-Student / Public (N)\n";
                        cout << "  [3] Staff (E)\n";
                        cout << "  [4] Admin (A)\n";
                        cout << "  [5] Cancel\n";
                        int roleChoice = Util::getChoice("Choice: ");

                        char newRole = '\0';
                        if (roleChoice == 1) newRole = 'S';
                        else if (roleChoice == 2) newRole = 'N';
                        else if (roleChoice == 3) newRole = 'E';
                        else if (roleChoice == 4) newRole = 'A';

                        if (newRole != '\0') {
                            if (selectedID == currentUserID && newRole != 'A') {
                                Util::clearScreen();
                                cout << "[ERROR] You cannot change your own Administrator role.\n\n";
                                Util::pause();
                            } else {
                                try {
                                    Query::updateUserRole(db, selectedID, newRole);
                                    Util::clearScreen();
                                    cout << "[SUCCESS] User role updated to "
                                         << getRoleDisplayName(newRole) << "!\n\n";
                                } catch (const mysqlpp::Exception& exception) {
                                    cerr << "[ERROR] Role update failed: " << exception.what() << "\n\n";
                                    Util::pause();
                                }
                            }
                        } else {
                            Util::clearScreen();
                        }
                    } else if (userChoice == 2) {
                        // Change Name
                        Util::clearScreen();
                        Util::printHeader("Change Name (ID #" + to_string(selectedID) + ")", 55, '-');
                        string currentName = userResult[0]["Name"].c_str();
                        cout << "Current Name: " << currentName << "\n\n";
                        string newName = Util::readLine("Enter new full name (or press Enter to cancel): ");
                        if (newName.empty() || newName == currentName) {
                            Util::clearScreen();
                            cout << "No changes made.\n\n";
                        } else {
                            try {
                                Query::updateUserName(db, selectedID, newName);
                                Util::clearScreen();
                                cout << "[SUCCESS] Name updated successfully!\n\n";
                            } catch (const mysqlpp::Exception& exception) {
                                cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                                Util::pause();
                            }
                        }
                    } else if (userChoice == 3) {
                        // Change Username
                        Util::clearScreen();
                        Util::printHeader("Change Username (ID #" + to_string(selectedID) + ")", 55, '-');
                        string currentUsername = userResult[0]["Username"].c_str();
                        cout << "Current Username: " << currentUsername << "\n\n";
                        string newUsername = Util::readLine("Enter new username (or press Enter to cancel): ");
                        if (newUsername.empty() || newUsername == currentUsername) {
                            Util::clearScreen();
                            cout << "No changes made.\n\n";
                        } else {
                            if (Query::usernameExists(db, newUsername, selectedID)) {
                                Util::clearScreen();
                                cout << "[ERROR] The username '" << newUsername << "' is already taken.\n\n";
                                Util::pause();
                            } else {
                                try {
                                    Query::updateUserUsername(db, selectedID, newUsername);
                                    Util::clearScreen();
                                    cout << "[SUCCESS] Username updated successfully!\n\n";
                                } catch (const mysqlpp::Exception& exception) {
                                    cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                                    Util::pause();
                                }
                            }
                        }
                    } else if (userChoice == 4) {
                        // Change Email
                        Util::clearScreen();
                        Util::printHeader("Change Email (ID #" + to_string(selectedID) + ")", 55, '-');
                        string currentEmail = userResult[0]["Email"].c_str();
                        cout << "Current Email: " << currentEmail << "\n\n";
                        string newEmail = Util::readLine("Enter new email address (or press Enter to cancel): ");
                        if (newEmail.empty() || newEmail == currentEmail) {
                            Util::clearScreen();
                            cout << "No changes made.\n\n";
                        } else {
                            if (Query::emailExists(db, newEmail, selectedID)) {
                                Util::clearScreen();
                                cout << "[ERROR] The email '" << newEmail << "' is already in use by another user.\n\n";
                                Util::pause();
                            } else {
                                try {
                                    Query::updateUserEmail(db, selectedID, newEmail);
                                    Util::clearScreen();
                                    cout << "[SUCCESS] Email updated successfully!\n\n";
                                } catch (const mysqlpp::Exception& exception) {
                                    cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                                    Util::pause();
                                }
                            }
                        }
                    } else if (userChoice == 5) {
                        // Change Phone Number
                        Util::clearScreen();
                        Util::printHeader("Change Phone Number (ID #" + to_string(selectedID) + ")", 55, '-');
                        string currentPhone = userResult[0]["PhoneNumber"].c_str();
                        cout << "Current Phone Number: " << currentPhone << "\n\n";
                        string newPhone = Util::readLine("Enter new phone number (or press Enter to cancel): ");
                        if (newPhone.empty() || newPhone == currentPhone) {
                            Util::clearScreen();
                            cout << "No changes made.\n\n";
                        } else {
                            try {
                                Query::updateUserPhone(db, selectedID, newPhone);
                                Util::clearScreen();
                                cout << "[SUCCESS] Phone number updated successfully!\n\n";
                            } catch (const mysqlpp::Exception& exception) {
                                cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                                Util::pause();
                            }
                        }
                    } else if (userChoice == 6) {
                        // Reset Password
                        Util::clearScreen();
                        Util::printHeader("Reset Password for " + string(userResult[0]["Username"].c_str()), 55, '-');
                        string newPassword = Util::readLine("Enter new password (or 0 to cancel): ");
                        if (newPassword.empty() || newPassword == "0") {
                            Util::clearScreen();
                            cout << "Password reset cancelled.\n\n";
                        } else {
                            string confirmPassword = Util::readLine("Confirm new password: ");
                            if (newPassword != confirmPassword) {
                                Util::clearScreen();
                                cout << "[ERROR] Passwords do not match. Reset cancelled.\n\n";
                                Util::pause();
                            } else {
                                try {
                                    Query::updateUserPassword(db, selectedID, newPassword);
                                    Util::clearScreen();
                                    cout << "[SUCCESS] Password for user '"
                                         << userResult[0]["Username"] << "' has been reset.\n\n";
                                } catch (const mysqlpp::Exception& exception) {
                                    cerr << "[ERROR] Password reset failed: " << exception.what() << "\n\n";
                                    Util::pause();
                                }
                            }
                        }
                    } else if (userChoice == 7) {
                        // Delete User
                        Util::clearScreen();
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
                            cout << "WARNING: Deleting a user account is permanent.\n";
                            cout << "Are you sure you want to delete user '"
                                 << userResult[0]["Name"] << "' (" << userResult[0]["Username"] << ")? (y/n): ";
                            char confirm;
                            cin >> confirm;
                            cin.ignore(numeric_limits<streamsize>::max(), '\n');
                            if (confirm == 'y' || confirm == 'Y') {
                                try {
                                    Query::deleteUser(db, selectedID);
                                    Util::clearScreen();
                                    cout << "[SUCCESS] User #" << selectedID << " successfully deleted.\n\n";
                                    Util::pause();
                                    userSelected = false; // User deleted, exit back to user table
                                } catch (const mysqlpp::Exception& exception) {
                                    cerr << "[ERROR] Delete failed: " << exception.what() << "\n\n";
                                    Util::pause();
                                }
                            } else {
                                Util::clearScreen();
                                cout << "Deletion cancelled.\n\n";
                            }
                        }
                    } else if (userChoice == 8) {
                        Util::clearScreen();
                        userSelected = false;
                    } else {
                        Util::invalidChoice();
                    }
                }
                Util::clearScreen();
                break;
            }
            case 4:
                Util::clearScreen();
                running = false;
                break;
            default:
                Util::invalidChoice();
        }
    }
}
