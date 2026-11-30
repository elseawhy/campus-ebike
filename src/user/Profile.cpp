#include "user/UserManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

void UserManagement::editUserField(Database& db,
                                   int userID,
                                   const string& headerTitle,
                                   const string& displayLabel,
                                   const string& promptLabel,
                                   const string& column,
                                   const string& currentValue,
                                   string& statusMessage,
                                   string* updatedValue) {
    Util::printHeader(headerTitle, 55, '-');
    cout << "Current " << displayLabel << ": " << currentValue << "\n\n";
    string newValue = Util::readLine("Enter new " + promptLabel + " (or press Enter to cancel): ");
    if (newValue.empty() || newValue == currentValue) {
        statusMessage = "No changes made.";
        return;
    }

    try {
        if (column == "Username" && Query::usernameExists(db, newValue, userID)) {
            Util::clearScreen();
            cout << "[ERROR] The username '" << newValue << "' is already taken.\n\n";
            Util::pause();
            return;
        }
        if (column == "Email" && Query::emailExists(db, newValue, userID)) {
            Util::clearScreen();
            cout << "[ERROR] The email '" << newValue << "' is already in use by another account.\n\n";
            Util::pause();
            return;
        }
        Query::updateUserField(db, userID, column, newValue);
        if (updatedValue != nullptr) {
            *updatedValue = newValue;
        }
        statusMessage = "[SUCCESS] " + displayLabel + " updated successfully!";
    } catch (const mysqlpp::Exception& exception) {
        Util::clearScreen();
        cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
        Util::pause();
    }
}

bool UserManagement::promptConfirmedPassword(const string& prompt,
                                             const string& cancelStatus,
                                             string& outPassword,
                                             string& statusMessage,
                                             const string& disallowSameAs,
                                             bool retryUntilValid) {
    while (true) {
        outPassword = Util::readPassword(prompt);
        if (outPassword == "0" || (!retryUntilValid && outPassword.empty())) {
            statusMessage = cancelStatus;
            return false;
        }
        if (outPassword.empty()) {
            cout << "[ERROR] Password cannot be empty. Please try again.\n";
            continue;
        }
        if (!disallowSameAs.empty() && outPassword == disallowSameAs) {
            statusMessage = "New password cannot be the same as current password. No changes made.";
            return false;
        }
        string confirmPassword = Util::readPassword(
            retryUntilValid ? "Confirm Password (or 0 to cancel): " : "Confirm New Password: ");
        if (retryUntilValid && confirmPassword == "0") {
            statusMessage = cancelStatus;
            return false;
        }
        if (outPassword != confirmPassword) {
            if (retryUntilValid) {
                cout << "[ERROR] Passwords do not match. Please re-enter your password.\n";
                continue;
            }
            Util::clearScreen();
            cout << "[ERROR] Passwords do not match. Operation cancelled.\n\n";
            Util::pause();
            return false;
        }
        return true;
    }
}

void UserManagement::manageProfile(Database& db, int userID, string& currentUserName) {
    string statusMessage;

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

        if (userResult.empty()) {
            Util::clearScreen();
            cout << "[ERROR] Could not load profile details.\n\n";
            Util::pause();
            return;
        }

        string name = string(userResult[0]["Name"]);
        string username = string(userResult[0]["Username"]);
        string email = string(userResult[0]["Email"]);
        string phone = string(userResult[0]["PhoneNumber"]);
        char role = userResult[0]["Role"].at(0);
        bool isStudent = (role == 'S');

        string info = "  User ID:        " + string(userResult[0]["UserID"]) + "\n"
                    + "  Role:           " + getRoleDisplayName(role) + " (" + role + ")\n";
        if (!statusMessage.empty()) {
            info += "  Status:         " + statusMessage + "\n";
        }

        const string options[] = {
            "Full Name:      " + name,
            "Username:       " + username,
            "Email Address:  " + email + (isStudent ? " (Read Only)" : ""),
            "Phone Number:   " + phone,
            "Password:       ********",
            "Return to Main Menu"
        };

        statusMessage.clear();

        switch (Util::selectMenu("My Profile", options, 76, info)) {
            case 1:
                editUserField(db, userID, "Change Name", "Name", "full name", "Name", name, statusMessage, &currentUserName);
                break;
            case 2:
                editUserField(db, userID, "Change Username", "Username", "username", "Username", username, statusMessage);
                break;
            case 3:
                if (isStudent) {
                    statusMessage = "[ERROR] Institutional email addresses cannot be modified.";
                } else {
                    editUserField(db, userID, "Change Email", "Email", "email address", "Email", email, statusMessage);
                }
                break;
            case 4:
                editUserField(db, userID, "Change Phone Number", "Phone Number", "phone number", "PhoneNumber", phone, statusMessage);
                break;
            case 5: {
                Util::printHeader("Change Password", 55, '-');
                string currentPassword = Util::readPassword("Enter Current Password (or 0 to cancel): ");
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
                    string newPassword;
                    if (promptConfirmedPassword("Enter New Password (or 0 to cancel): ",
                                                "Password change cancelled.",
                                                newPassword, statusMessage, currentPassword)) {
                        Query::updateUserField(db, userID, "Password", newPassword);
                        statusMessage = "[SUCCESS] Password changed successfully!";
                    }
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
