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

static bool promptRequiredField(const string& prompt, const string& fieldLabel,
                                string& outValue, size_t maxLength) {
    while (true) {
        outValue = Util::readLine(prompt);
        if (outValue == "0") return false;
        if (outValue.empty()) {
            cout << "[ERROR] " << fieldLabel << " cannot be empty. Please try again.\n";
        } else if (outValue.length() > maxLength) {
            cout << "[ERROR] " << fieldLabel << " must be at most " << maxLength << " characters.\n";
        } else {
            return true;
        }
    }
}

static bool promptUniqueField(Database& db, const string& prompt, const string& fieldLabel,
                              const char* column, string& outValue, size_t maxLength) {
    while (promptRequiredField(prompt, fieldLabel, outValue, maxLength)) {
        bool alreadyUsed = false;
        if (!Util::runQuery(alreadyUsed, "Database query error",
                            Query::recordExists, db, "USER", column, outValue, 0)) {
            return false;
        }
        if (!alreadyUsed) return true;
        cout << "[ERROR] " << fieldLabel << " '" << outValue << "' is already in use. Please choose another.\n";
    }
    return false;
}

static bool promptConfirmedPassword(string& outPassword, bool retryUntilValid = true,
                                    const string& disallowSameAs = "") {
    while (true) {
        outPassword = Util::readPassword(retryUntilValid ? "Enter Password (or 0 to cancel): " : "Enter New Password (or 0 to cancel): ");
        if (outPassword == "0" || (!retryUntilValid && outPassword.empty())) return false;
        if (outPassword.empty()) {
            cout << "[ERROR] Password cannot be empty. Please try again.\n";
            continue;
        }
        if (!disallowSameAs.empty() && outPassword == disallowSameAs) {
            Util::showMessage("[ERROR] New password cannot be the same as current password.");
            return false;
        }

        string confirmPassword = Util::readPassword(
            retryUntilValid ? "Confirm Password (or 0 to cancel): " : "Confirm New Password: ");
        if (retryUntilValid && confirmPassword == "0") return false;
        if (outPassword == confirmPassword) return true;

        if (!retryUntilValid) {
            Util::showMessage("[ERROR] Passwords do not match. Operation cancelled.");
            return false;
        }
        cout << "[ERROR] Passwords do not match. Please re-enter your password.\n";
    }
}

static bool deleteUserPrompt(Database& db, int currentUserID, const mysqlpp::Row& userRow) {
    int targetUserID = static_cast<int>(userRow["UserID"]);
    int activeRentals = static_cast<int>(userRow["ActiveRentals"]);
    int activeRepairs = static_cast<int>(userRow["ActiveRepairs"]);
    string blockError;
    if (targetUserID == currentUserID) blockError = "You cannot delete your own Administrator account.";
    else if (activeRentals > 0) blockError = "Cannot delete user: Account has " + to_string(activeRentals) + " active rental(s). Active rentals must be returned first.";
    else if (activeRepairs > 0) blockError = "Cannot delete user: Staff member is currently assigned to " + to_string(activeRepairs) + " open repair job(s). Please reassign or complete repairs first.";
    if (!blockError.empty()) {
        Util::showMessage("[ERROR] " + blockError);
        return false;
    }

    string reason = Util::promptReasonConfirm(
        "Delete User Account (ID #" + to_string(targetUserID) + ")",
        "WARNING: Deleting a user account will deactivate their access.",
        "Enter reason for deletion (or 0 to cancel): ",
        "Are you sure you want to delete user '" + string(userRow["Name"])
            + "' (" + string(userRow["Username"]) + ")? (y/n): ",
        60);
    if (reason.empty()) return false;
    if (reason.length() > 255) {
        Util::showMessage("[ERROR] Deletion reason must be at most 255 characters.");
        return false;
    }
    if (!Util::runQuery("Delete failed", Query::deleteUser, db, targetUserID, reason)) return false;
    Util::showMessage("[SUCCESS] User #" + to_string(targetUserID) + " successfully deleted.");
    return true;
}

bool UserManagement::addUser(Database& db, bool isAdminAdd) {
    char roleChar = isAdminAdd ? selectRoleMenu("Add New User Account", "Select Account Role:\n") : 'N';
    if (roleChar == '\0') return false;

    Util::printHeader(isAdminAdd ? ("Add New " + getRoleDisplayName(roleChar) + " Account")
                                 : "New Account Registration", 55, '=');

    string name, email, phone, username;
    if (!promptRequiredField("Enter Full Name (or 0 to cancel): ", "Full Name", name, 100) ||
        !promptUniqueField(db, "Enter Email Address (or 0 to cancel): ", "Email address", "Email", email, 100) ||
        !promptRequiredField("Enter Phone Number (or 0 to cancel): ", "Phone number", phone, 20) ||
        !promptUniqueField(db, "Enter Desired Username (or 0 to cancel): ", "Username", "Username", username, 20)) {
        return false;
    }

    string password = "student123";
    if (roleChar != 'S' && !promptConfirmedPassword(password)) return false;
    if (!Util::confirm("\nConfirm registration for username '" + username + "' (" + getRoleDisplayName(roleChar) + ")? (y/n): ")) return false;

    if (!Util::runQuery("Failed to create user", Query::createUser, db, name, email, username, phone, password, roleChar)) return false;
    Util::showCard("Account Created Successfully!",
        "[SUCCESS] User '" + name + "' registered successfully!\n"
        "Username:     " + username + "\n"
        "Account Type: " + getRoleDisplayName(roleChar) + "\n"
        + (roleChar == 'S' ? ("Default Pass: " + password + "\n") : "")
        + "\nCredentials are now active in the system.\n",
        55);
    return true;
}

bool UserManagement::editUser(Database& db, int targetUserID, int adminViewerID, string* sessionUserName) {
    bool isAdminView = (adminViewerID > 0);
    bool needsRefresh = true;
    bool hasMutated = false;
    mysqlpp::StoreQueryResult userResult;

    while (true) {
        if (!Util::fetchResult(needsRefresh, userResult,
                               isAdminView ? ("[ERROR] User ID #" + to_string(targetUserID) + " does not exist.")
                                           : "[ERROR] Could not load profile details.",
                               Query::getUserDetails, db, targetUserID, isAdminView)) {
            return hasMutated;
        }

        const mysqlpp::Row& row = userResult[0];
        char currentRole = row["Role"].at(0);
        string currentName = string(row["Name"]);
        string currentUsername = string(row["Username"]);
        string currentEmail = string(row["Email"]);
        string currentPhone = string(row["PhoneNumber"]);

        if (isAdminView && static_cast<int>(row["IsDeleted"]) != 0) {
            Util::showCard("Deleted User #" + to_string(targetUserID),
                "Full Name:        " + currentName + "\n"
                "Username:         " + currentUsername + "\n"
                "Email Address:    " + currentEmail + "\n"
                "Phone Number:     " + currentPhone + "\n"
                "Role:             " + getRoleDisplayName(currentRole) + "\n"
                "Deletion Date:    " + string(row["DeletionDate"]) + "\n"
                "Deletion Reason:  " + string(row["DeletionReason"]) + "\n",
                55);
            return hasMutated;
        }

        string info = "  User ID:        " + string(row["UserID"]) + "\n"
                    + (isAdminView
                        ? ("  Active Rentals: " + string(row["ActiveRentals"]) + " bike(s)\n"
                           "  Open Repairs:   " + string(row["ActiveRepairs"]) + " repair job(s)\n")
                        : ("  Role:           " + getRoleDisplayName(currentRole) + " (" + currentRole + ")\n"));

        bool readOnlyEmail = (!isAdminView && currentRole == 'S');
        const Util::MenuItem items[] = {
            { isAdminView ? ("Role:           " + getRoleDisplayName(currentRole) + " (" + currentRole + ")") : "", 1 },
            { "Full Name:      " + currentName, 2 },
            { "Username:       " + currentUsername, 3 },
            { "Email Address:  " + currentEmail + (readOnlyEmail ? " (Read Only)" : ""), 4 },
            { "Phone Number:   " + currentPhone, 5 },
            { isAdminView ? "Reset Password: ********" : "Password:       ********", 6 },
            { isAdminView ? "Delete User Account" : "", 7 },
            { isAdminView ? "Return to User List" : "Return to Main Menu", 8 }
        };

        string idSuffix = isAdminView ? (" (ID #" + to_string(targetUserID) + ")") : "";
        int choice = Util::selectMenu(isAdminView ? ("Selected User" + idSuffix) : "My Profile",
                                      items, isAdminView ? 68 : 76, info);
        if (choice == 8) return hasMutated;

        if (choice == 1) {
            char newRole = selectRoleMenu("Update Role" + idSuffix,
                "  User: " + currentUsername + " | Current Role: "
                + getRoleDisplayName(currentRole) + " (" + currentRole + ")\n", 60);
            if (newRole == '\0' || newRole == currentRole) continue;
            if (targetUserID == adminViewerID && newRole != 'A') {
                Util::showMessage("[ERROR] You cannot change your own Administrator role.");
            } else if (Util::runQuery("Role update failed", Query::updateField<string>, db, "USER", targetUserID, "Role", string(1, newRole))) {
                Util::showMessage("[SUCCESS] User role updated to " + getRoleDisplayName(newRole) + "!");
                needsRefresh = hasMutated = true;
            }
        } else if (choice >= 2 && choice <= 5) {
            if (choice == 4 && readOnlyEmail) {
                Util::showMessage("[ERROR] Institutional email addresses cannot be modified.");
                continue;
            }
            struct FieldSpec { const char* label; const char* prompt; const char* column; size_t maxLength; };
            static const FieldSpec specs[] = {
                { "Name",         "full name",     "Name",        100 },
                { "Username",     "username",      "Username",     20 },
                { "Email",        "email address", "Email",       100 },
                { "Phone Number", "phone number",  "PhoneNumber",  20 }
            };
            const FieldSpec& spec = specs[choice - 2];
            string newValue = Util::promptTextUpdate(
                "Change " + string(spec.label) + idSuffix,
                spec.label, string(row[spec.column]),
                "Enter new " + string(spec.prompt) + " (or press Enter to cancel): ");
            if (newValue.empty()) continue;
            if (newValue.length() > spec.maxLength) {
                Util::showMessage("[ERROR] " + string(spec.label) + " must be at most " + to_string(spec.maxLength) + " characters.");
                continue;
            }

            Util::runQuery("Update failed", [&]() {
                if ((choice == 3 || choice == 4) &&
                    Query::recordExists(db, "USER", spec.column, newValue, targetUserID)) {
                    Util::showMessage("[ERROR] The " + string(spec.prompt) + " '" + newValue + "' is already in use.");
                    return;
                }
                Query::updateField<string>(db, "USER", targetUserID, spec.column, newValue);
                if (choice == 2 && sessionUserName != nullptr) *sessionUserName = newValue;
                Util::showMessage("[SUCCESS] " + string(spec.label) + " updated successfully!");
                needsRefresh = hasMutated = true;
            });
        } else if (choice == 6) {
            Util::printHeader(isAdminView ? ("Reset Password for " + currentUsername) : "Change Password", 55, '-');
            string currentPassword;
            if (!isAdminView) {
                currentPassword = Util::readPassword("Enter Current Password (or 0 to cancel): ");
                if (currentPassword.empty() || currentPassword == "0") continue;
                bool passwordValid = false;
                if (!Util::runQuery(passwordValid, "Password change failed", Query::verifyPassword, db, targetUserID, currentPassword)) continue;
                if (!passwordValid) {
                    Util::showMessage("[ERROR] Current password is incorrect.");
                    continue;
                }
            }
            string newPassword;
            if (promptConfirmedPassword(newPassword, false, currentPassword) &&
                Util::runQuery(isAdminView ? "Password reset failed" : "Password change failed",
                               Query::updateUserPassword, db, targetUserID, newPassword)) {
                Util::showMessage(isAdminView ? ("[SUCCESS] Password for '" + currentUsername + "' has been reset.")
                                              : "[SUCCESS] Password changed successfully!");
            }
        } else if (choice == 7 && deleteUserPrompt(db, adminViewerID, row)) {
            return true;
        }
    }
}

void UserManagement::menu(Database& db, int currentUserID, string* sessionUserName) {
    Util::runCrudLoop(
        { "MANAGE USERS", "Update", 6, "No users registered in the system. Press [A] to add a user.", true, true },
        [&]() { return Query::getAllUsers(db); },
        [&]() { return addUser(db, true); },
        [&](const mysqlpp::StoreQueryResult& result, const Util::PageChoice& page) {
            if (static_cast<int>(result[page.rowIndex]["IsDeleted"]) != 0) {
                Util::showMessage("[INFO] User #" + to_string(page.id) + " is already deleted.");
                return false;
            }
            mysqlpp::StoreQueryResult userResult;
            return Util::fetchResult(userResult, "[ERROR] User ID #" + to_string(page.id) + " does not exist.",
                                     Query::getUserDetails, db, page.id, true) &&
                   deleteUserPrompt(db, currentUserID, userResult[0]);
        },
        [&](const mysqlpp::StoreQueryResult&, const Util::PageChoice& page) {
            return editUser(db, page.id, currentUserID, (page.id == currentUserID) ? sessionUserName : nullptr);
        });
}
