#include "UserManagement.h"
#include "Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

string UserManagement::getRoleDisplayName(char role) {
    switch (role) {
        case 'S': return "Student";
        case 'N': return "Non-Student";
        case 'E': return "Staff";
        case 'A': return "Admin";
        default:  return "Unknown";
    }
}

static char selectRoleMenu(const string& title, const string& headerText, int width = 55) {
    const Util::MenuItem roleItems[] = {
        { "Student (S)", 'S' }, { "Non-Student (N)", 'N' }, { "Staff (E)", 'E' }, { "Admin (A)", 'A' }, { "Cancel", 0 }
    };
    return static_cast<char>(Util::selectMenu(title, roleItems, width, headerText));
}

static bool promptRequiredField(const string& prompt, const string& fieldLabel, string& outValue) {
    while (true) {
        outValue = Util::readLine(prompt);
        if (outValue == "0") return false;
        if (!outValue.empty()) return true;
        cout << "[ERROR] " << fieldLabel << " cannot be empty. Please try again.\n";
    }
}

static bool promptUniqueField(Database& db,
                              const string& prompt,
                              const string& fieldLabel,
                              const char* column,
                              string& outValue) {
    while (promptRequiredField(prompt, fieldLabel, outValue)) {
        bool alreadyUsed = false;
        if (!Util::runQueryResult(alreadyUsed, "Database query error",
                                  Query::recordExists, db, "USER", column, outValue, "", 0)) {
            return false;
        }
        if (!alreadyUsed) return true;
        cout << "[ERROR] " << fieldLabel << " '" << outValue << "' is already in use. Please choose another.\n";
    }
    return false;
}

static bool promptConfirmedPassword(const string& prompt,
                                    const string& cancelStatus,
                                    string& outPassword,
                                    string* statusMessage = nullptr,
                                    const string& disallowSameAs = "",
                                    bool retryUntilValid = false) {
    while (true) {
        outPassword = Util::readPassword(prompt);
        if (outPassword == "0" || (!retryUntilValid && outPassword.empty())) {
            if (statusMessage != nullptr) *statusMessage = cancelStatus;
            return false;
        }
        if (outPassword.empty()) {
            cout << "[ERROR] Password cannot be empty. Please try again.\n";
            continue;
        }
        if (!disallowSameAs.empty() && outPassword == disallowSameAs) {
            if (statusMessage != nullptr) {
                *statusMessage = "New password cannot be the same as current password. No changes made.";
            }
            return false;
        }

        string confirmPassword = Util::readPassword(
            retryUntilValid ? "Confirm Password (or 0 to cancel): " : "Confirm New Password: ");
        if (retryUntilValid && confirmPassword == "0") {
            if (statusMessage != nullptr) *statusMessage = cancelStatus;
            return false;
        }
        if (outPassword == confirmPassword) return true;

        if (!retryUntilValid) {
            Util::showMessage("[ERROR] Passwords do not match. Operation cancelled.");
            return false;
        }
        cout << "[ERROR] Passwords do not match. Please re-enter your password.\n";
    }
}

static bool editUserField(Database& db,
                          int userID,
                          int fieldIndex,
                          const mysqlpp::Row& userRow,
                          string& statusMessage,
                          const string& titleSuffix = "",
                          string* updatedValue = nullptr) {
    struct FieldSpec { const char* label; const char* prompt; const char* column; };
    static const FieldSpec specs[] = {
        { "Name",         "full name",     "Name" },
        { "Username",     "username",      "Username" },
        { "Email",        "email address", "Email" },
        { "Phone Number", "phone number",  "PhoneNumber" }
    };

    const FieldSpec& spec = specs[fieldIndex];
    string currentValue = string(userRow[spec.column]);

    Util::printHeader("Change " + string(spec.label) + titleSuffix, 55, '-');
    cout << "Current " << spec.label << ": " << currentValue << "\n\n";
    string newValue = Util::readLine("Enter new " + string(spec.prompt) + " (or press Enter to cancel): ");
    if (newValue.empty() || newValue == currentValue) {
        statusMessage = "No changes made.";
        return false;
    }

    try {
        if ((fieldIndex == 1 || fieldIndex == 2) &&
            Query::recordExists(db, "USER", spec.column, newValue, "UserID", userID)) {
            Util::showMessage("[ERROR] The " + string(spec.prompt) + " '" + newValue + "' is already in use.");
            return false;
        }
        Query::updateUserField(db, userID, spec.column, newValue);
        if (updatedValue != nullptr) *updatedValue = newValue;
        statusMessage = "[SUCCESS] " + string(spec.label) + " updated successfully!";
        return true;
    } catch (const mysqlpp::Exception& exception) {
        Util::showError("Update failed", exception);
        return false;
    }
}

static bool deleteUserPrompt(Database& db,
                             int currentUserID,
                             int targetUserID,
                             const string& targetName,
                             const string& targetUsername,
                             int activeRentals,
                             int activeRepairs,
                             string* statusMessage = nullptr) {
    if (targetUserID == currentUserID) {
        Util::showMessage("[ERROR] You cannot delete your own Administrator account.");
        return false;
    }
    if (activeRentals > 0) {
        Util::showMessage("[ERROR] Cannot delete user: Account has " + to_string(activeRentals)
                          + " active rental(s). Active rentals must be returned first.");
        return false;
    }
    if (activeRepairs > 0) {
        Util::showMessage("[ERROR] Cannot delete user: Staff member is currently assigned to "
                          + to_string(activeRepairs) + " open repair job(s). Please reassign or complete repairs first.");
        return false;
    }

    Util::printHeader("Delete User Account (ID #" + to_string(targetUserID) + ")", 60, '-');
    cout << "WARNING: Deleting a user account will deactivate their access.\n\n";
    string reason = Util::readLine("Enter reason for deletion (or 0 to cancel): ");
    if (reason.empty() || reason == "0" ||
        !Util::confirm("Are you sure you want to delete user '" + targetName + "' (" + targetUsername + ")? (y/n): ")) {
        if (statusMessage != nullptr) *statusMessage = "Deletion cancelled.";
        return false;
    }
    if (!Util::runQuery("Delete failed", Query::deleteUser, db, targetUserID, reason)) return false;
    Util::showMessage("[SUCCESS] User #" + to_string(targetUserID) + " successfully deleted.");
    return true;
}

static void addUserAccount(Database& db, int currentUserID) {
    bool isSelfRegistration = (currentUserID == 0);
    char roleChar = isSelfRegistration ? 'N' : selectRoleMenu("Add New User Account", "Select Account Role:\n");
    if (roleChar == '\0') return;

    Util::printHeader(isSelfRegistration ? "New Account Registration"
                                         : ("Add New " + UserManagement::getRoleDisplayName(roleChar) + " Account"), 55, '=');

    string name, email, phone, username;
    if (!promptRequiredField("Enter Full Name (or 0 to cancel): ", "Full Name", name) ||
        !promptUniqueField(db, "Enter Email Address (or 0 to cancel): ", "Email address", "Email", email) ||
        !promptRequiredField("Enter Phone Number (or 0 to cancel): ", "Phone number", phone) ||
        !promptUniqueField(db, "Enter Desired Username (or 0 to cancel): ", "Username", "Username", username)) {
        return;
    }

    string password = "student123";
    if (roleChar != 'S' && !promptConfirmedPassword("Enter Password (or 0 to cancel): ", "", password, nullptr, "", true)) {
        return;
    }

    if (!Util::confirm("\nConfirm registration for username '" + username + "' (" + UserManagement::getRoleDisplayName(roleChar) + ")? (y/n): ")) {
        return;
    }

    if (Util::runQuery("Failed to create user", Query::createUser, db, name, email, username, phone, password, roleChar)) {
        Util::showCard("Account Created Successfully!",
            "[SUCCESS] User '" + name + "' registered successfully!\n"
            "Username:     " + username + "\n"
            "Account Type: " + UserManagement::getRoleDisplayName(roleChar) + "\n"
            + (roleChar == 'S' ? ("Default Pass: " + password + "\n") : "")
            + "\nCredentials are now active in the system.\n",
            55);
    }
}

void UserManagement::registerAccount(Database& db) {
    addUserAccount(db, 0);
}

void UserManagement::manageProfile(Database& db, int userID, string& currentUserName) {
    string statusMessage;
    mysqlpp::StoreQueryResult userResult;
    bool needsRefresh = true;

    while (true) {
        if (!Util::ensureLoaded(needsRefresh, userResult, "Query failed", "[ERROR] Could not load profile details.",
                                Query::getUserDetails, db, userID, false)) {
            return;
        }

        const mysqlpp::Row& userRow = userResult[0];
        char role = userRow["Role"].at(0);
        bool isStudent = (role == 'S');

        string info = "  User ID:        " + string(userRow["UserID"]) + "\n"
                    + "  Role:           " + getRoleDisplayName(role) + " (" + role + ")\n"
                    + (statusMessage.empty() ? "" : ("  Status:         " + statusMessage + "\n"));
        statusMessage.clear();

        const string options[] = {
            "Full Name:      " + string(userRow["Name"]),
            "Username:       " + string(userRow["Username"]),
            "Email Address:  " + string(userRow["Email"]) + (isStudent ? " (Read Only)" : ""),
            "Phone Number:   " + string(userRow["PhoneNumber"]),
            "Password:       ********",
            "Return to Main Menu"
        };

        int choice = Util::selectMenu("My Profile", options, 76, info);
        if (choice == 6) return;

        if (choice >= 1 && choice <= 4) {
            if (choice == 3 && isStudent) {
                statusMessage = "[ERROR] Institutional email addresses cannot be modified.";
            } else if (editUserField(db, userID, choice - 1, userRow, statusMessage, "", choice == 1 ? &currentUserName : nullptr)) {
                needsRefresh = true;
            }
        } else if (choice == 5) {
            Util::printHeader("Change Password", 55, '-');
            string currentPassword = Util::readPassword("Enter Current Password (or 0 to cancel): ");
            if (currentPassword.empty() || currentPassword == "0") {
                statusMessage = "Password change cancelled.";
                continue;
            }

            try {
                if (!Query::verifyPassword(db, userID, currentPassword)) {
                    Util::showMessage("[ERROR] Current password is incorrect.");
                    continue;
                }
                string newPassword;
                if (promptConfirmedPassword("Enter New Password (or 0 to cancel): ",
                                            "Password change cancelled.",
                                            newPassword, &statusMessage, currentPassword)) {
                    Query::updateUserField(db, userID, "Password", newPassword);
                    statusMessage = "[SUCCESS] Password changed successfully!";
                }
            } catch (const mysqlpp::Exception& exception) {
                Util::showError("Password change failed", exception);
            }
        }
    }
}

static void manageSelectedUser(Database& db, int currentUserID, int selectedID) {
    bool needsRefresh = true;
    mysqlpp::StoreQueryResult userResult;
    string statusMessage;

    while (true) {
        if (!Util::ensureLoaded(needsRefresh, userResult, "Query failed",
                                "[ERROR] User ID #" + to_string(selectedID) + " does not exist.",
                                Query::getUserDetails, db, selectedID, true)) {
            return;
        }

        const mysqlpp::Row& row = userResult[0];
        char currentRole = row["Role"].at(0);
        string currentUsername = string(row["Username"]);
        string currentName = string(row["Name"]);
        string currentEmail = string(row["Email"]);
        string currentPhone = string(row["PhoneNumber"]);

        if (static_cast<int>(row["IsDeleted"]) != 0) {
            Util::showCard("Deleted User #" + to_string(selectedID),
                "Full Name:        " + currentName + "\n"
                "Username:         " + currentUsername + "\n"
                "Email Address:    " + currentEmail + "\n"
                "Phone Number:     " + currentPhone + "\n"
                "Role:             " + UserManagement::getRoleDisplayName(currentRole) + "\n"
                "Deletion Date:    " + string(row["DeletionDate"]) + "\n"
                "Deletion Reason:  " + string(row["DeletionReason"]) + "\n",
                55);
            return;
        }

        int activeRentals = static_cast<int>(row["ActiveRentals"]);
        int activeRepairs = static_cast<int>(row["ActiveRepairs"]);

        string info = "  User ID:        " + string(row["UserID"]) + "\n"
                    + "  Active Rentals: " + to_string(activeRentals) + " bike(s)\n"
                    + "  Open Repairs:   " + to_string(activeRepairs) + " repair job(s)\n"
                    + (statusMessage.empty() ? "" : ("  " + statusMessage + "\n"));
        statusMessage.clear();

        const string options[] = {
            "Role:           " + UserManagement::getRoleDisplayName(currentRole) + " (" + currentRole + ")",
            "Full Name:      " + currentName,
            "Username:       " + currentUsername,
            "Email Address:  " + currentEmail,
            "Phone Number:   " + currentPhone,
            "Reset Password: ********",
            "Delete User Account",
            "Return to User List"
        };

        string idSuffix = " (ID #" + to_string(selectedID) + ")";
        int choice = Util::selectMenu("Selected User" + idSuffix, options, 68, info);
        if (choice == 8) return;

        if (choice == 1) {
            char newRole = selectRoleMenu("Update Role" + idSuffix,
                "  User: " + currentUsername + " | Current Role: "
                + UserManagement::getRoleDisplayName(currentRole) + " (" + currentRole + ")\n", 60);
            if (newRole == '\0' || newRole == currentRole) {
                statusMessage = "No changes made.";
            } else if (selectedID == currentUserID && newRole != 'A') {
                Util::showMessage("[ERROR] You cannot change your own Administrator role.");
            } else if (Util::runQuery("Role update failed", Query::updateUserField, db, selectedID, string("Role"), string(1, newRole))) {
                statusMessage = "[SUCCESS] User role updated to " + UserManagement::getRoleDisplayName(newRole) + "!";
                needsRefresh = true;
            }
        } else if (choice >= 2 && choice <= 5) {
            if (editUserField(db, selectedID, choice - 2, row, statusMessage, idSuffix)) needsRefresh = true;
        } else if (choice == 6) {
            Util::printHeader("Reset Password for " + currentUsername, 55, '-');
            string newPassword;
            if (promptConfirmedPassword("Enter new password (or 0 to cancel): ", "Password reset cancelled.", newPassword, &statusMessage) &&
                Util::runQuery("Password reset failed", Query::updateUserField, db, selectedID, string("Password"), newPassword)) {
                statusMessage = "[SUCCESS] Password for '" + currentUsername + "' has been reset.";
            }
        } else if (choice == 7) {
            if (deleteUserPrompt(db, currentUserID, selectedID, currentName, currentUsername, activeRentals, activeRepairs, &statusMessage)) {
                return;
            }
        }
    }
}

void UserManagement::menu() {
    while (true) {
        mysqlpp::StoreQueryResult result;
        Util::PageChoice page = Util::fetchPageAction(
            result, "Failed to query users", "MANAGE USERS", "Update", 6, true, true,
            "No users registered in the system. Press [A] to add a user.",
            Query::getAllUsers, db);
        if (page.action == Util::PAGE_CANCEL) return;
        if (page.action == Util::PAGE_ADD) addUserAccount(db, currentUserID);
        else if (page.id > 0 && page.rowIndex >= 0) {
            if (page.action == Util::PAGE_DELETE) {
                if (static_cast<int>(result[page.rowIndex]["IsDeleted"]) != 0) {
                    Util::showMessage("[INFO] User #" + to_string(page.id) + " is already deleted.");
                    continue;
                }
                mysqlpp::StoreQueryResult userResult;
                if (Util::fetchResult(userResult, "Query failed", "[ERROR] User ID #" + to_string(page.id) + " does not exist.",
                                      Query::getUserDetails, db, page.id, true)) {
                    const mysqlpp::Row& details = userResult[0];
                    deleteUserPrompt(db, currentUserID, page.id, string(details["Name"]), string(details["Username"]),
                                     static_cast<int>(details["ActiveRentals"]), static_cast<int>(details["ActiveRepairs"]));
                }
            } else {
                manageSelectedUser(db, currentUserID, page.id);
            }
        }
    }
}
