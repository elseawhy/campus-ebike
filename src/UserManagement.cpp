#include "UserManagement.h"
#include "Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

static char selectRoleMenu(const string& title, const string& headerText, int width = 55, bool includeStudent = true) {
    const Util::MenuItem roleItems[] = {
        { includeStudent ? "Student (S)" : "", 'S' },
        { "Non-Student (N)", 'N' }, { "Staff (E)", 'E' }, { "Admin (A)", 'A' }, { "Cancel", 0 }
    };
    return static_cast<char>(Util::selectMenu(title, roleItems, width, headerText));
}

static int checkUserUnique(Database& db, const char* column, const string& value,
                           int excludeID, const string& duplicateMessage) {
    if (bool alreadyUsed = false; !Util::runQuery(alreadyUsed, excludeID == 0 ? "Database query error" : "Update failed",
            Query::recordExists, db, "USER", column, value, excludeID)) return -1;
    else if (!alreadyUsed) return 0;
    if (excludeID == 0) cout << duplicateMessage << "\n";
    else Util::showMessage(duplicateMessage);
    return 1;
}

static const char* validateUserField(const char* column, const string& value) {
    if (column == nullptr) return nullptr;
    if (column[0] == 'E') {
        size_t atPos = value.find('@'), dotPos = (atPos != string::npos) ? value.find('.', atPos + 1) : string::npos;
        bool isValid = atPos != string::npos && atPos > 0 && value.find('@', atPos + 1) == string::npos &&
                       dotPos != string::npos && dotPos > atPos + 1 && value.back() != '.' && value.find("..", atPos + 1) == string::npos;
        for (unsigned char character : value) if (character <= 32 || character == 127) isValid = false;
        if (!isValid) return "Please enter a valid email address (e.g. name@example.com).";
    } else if (column[0] == 'P') {
        int digitCount = 0;
        for (unsigned char character : value)
            if (character >= '0' && character <= '9') digitCount += (digitCount >= 0);
            else if (character != '+' && character != '-' && character != ' ' && character != '(' && character != ')') digitCount = -1;
        if (digitCount < 7 || digitCount > 15) return "Phone number must contain 7-15 digits and only digits, spaces, '+', '-', '(' or ')'.";
    } else if (column[0] == 'U') {
        bool validChars = (value.length() >= 3 && value.length() <= 20);
        for (unsigned char character : value)
            if (!((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
                  (character >= '0' && character <= '9') || character == '_' || character == '-' || character == '.')) validChars = false;
        if (!validChars) return "Username must be 3-20 characters (letters, digits, '_', '-', '.').";
    }
    return nullptr;
}

static bool promptField(Database& db, const string& promptName, const string& fieldLabel,
                        string& outValue, int maxLength, const char* column = nullptr) {
    while (true) {
        if ((outValue = Util::readLine("Enter " + promptName + " (or 0 to cancel): ")) == "0") return false;
        if (outValue.empty()) cout << "[ERROR] " << fieldLabel << " cannot be empty. Please try again.\n";
        else if (Util::utf8Length(outValue) > maxLength) cout << "[ERROR] " << fieldLabel << " must be at most " << maxLength << " characters.\n";
        else if (const char* validationError = validateUserField(column, outValue)) cout << "[ERROR] " << validationError << "\n";
        else if (column != nullptr && (column[0] == 'E' || column[0] == 'U')) {
            if (int status = checkUserUnique(db, column, outValue, 0, "[ERROR] " + fieldLabel + " '" + outValue + "' is already in use. Please choose another."); status <= 0) return status == 0;
        } else return true;
    }
}

static bool promptConfirmedPassword(string& outPassword, bool retryUntilValid = true,
                                    const string& disallowSameAs = "", bool allowEmptyDefault = false) {
    while (true) {
        outPassword = Util::readPassword(allowEmptyDefault ? "Enter Student Password (Enter for 'student123', or 0 to cancel): "
                                                           : (retryUntilValid ? "Enter Password (or 0 to cancel): " : "Enter New Password (or 0 to cancel): "));
        if (outPassword == "0" || (!retryUntilValid && outPassword.empty())) return false;
        if (outPassword.empty() && allowEmptyDefault) {
            outPassword = "student123";
            return true;
        }
        const char* error = outPassword.empty() ? "Password cannot be empty."
            : ((outPassword.length() < 6) ? "Password must be at least 6 characters."
                : ((!disallowSameAs.empty() && outPassword == disallowSameAs) ? "New password cannot be the same as current password." : nullptr));
        if (error == nullptr) {
            string confirmPassword = Util::readPassword(retryUntilValid ? "Confirm Password (or 0 to cancel): " : "Confirm New Password: ");
            if (retryUntilValid && confirmPassword == "0") return false;
            if (outPassword == confirmPassword) return true;
            error = retryUntilValid ? "Passwords do not match. Please re-enter your password." : "Passwords do not match. Operation cancelled.";
        }
        if (!retryUntilValid) {
            Util::showMessage(string("[ERROR] ") + error);
            return false;
        }
        cout << "[ERROR] " << error << (outPassword.length() < 6 ? " Please try again.\n" : "\n");
    }
}

static bool deleteUserPrompt(Database& db, int currentUserID, int targetUserID) {
    mysqlpp::StoreQueryResult userResult;
    if (!Util::runQuery(userResult, "Query failed", Query::getUserDetails, db, targetUserID)) return false;
    string userIDText = to_string(targetUserID);
    if (userResult.empty() || static_cast<int>(userResult[0]["IsDeleted"]) != 0) {
        Util::showMessage(userResult.empty() ? ("[ERROR] User ID #" + userIDText + " no longer exists.") : ("[INFO] User #" + userIDText + " is already deleted."));
        return true;
    }
    const mysqlpp::Row& userRow = userResult[0];
    int activeRentals = static_cast<int>(userRow["ActiveRentals"]), activeRepairs = static_cast<int>(userRow["ActiveRepairs"]);
    if (targetUserID == currentUserID || activeRentals > 0 || activeRepairs > 0) {
        Util::showMessage(targetUserID == currentUserID ? "[ERROR] You cannot delete your own Administrator account."
            : (activeRentals > 0 ? ("[ERROR] Cannot delete user: Account has " + to_string(activeRentals) + " active rental(s). Active rentals must be returned first.")
                                 : ("[ERROR] Cannot delete user: Staff member is currently assigned to " + to_string(activeRepairs) + " open repair job(s). Please cancel or complete repairs first.")));
        return false;
    }

    string reason = Util::promptReasonConfirm("Delete User Account (ID #" + userIDText + ")", "WARNING: Deleting a user account will deactivate their access.",
        "Enter reason for deletion (or 0 to cancel): ", "Are you sure you want to delete user '" + string(userRow["Name"]) + "' (" + string(userRow["Username"]) + ")? (y/n): ", 60);
    if (reason.empty() || !Util::verifySession(db, currentUserID, 'A')) return false;
    bool deleted = false;
    if (!Util::runQuery(deleted, "Delete failed", Query::deleteUser, db, targetUserID, reason)) return false;
    Util::showMessage(deleted ? ("[SUCCESS] User #" + userIDText + " successfully deleted.")
                              : ("[ERROR] User #" + userIDText + " could not be deleted (active rental/repair, last active admin, or already deleted)."));
    return true;
}

bool UserManagement::addUser(Database& db, int adminUserID) {
    bool isAdminAdd = (adminUserID > 0);
    char roleChar = isAdminAdd ? selectRoleMenu("Add New User Account", "Select Account Role:\n") : 'N';
    if (roleChar == '\0' || (isAdminAdd && !Util::verifySession(db, adminUserID, 'A'))) return false;

    Util::printHeader(isAdminAdd ? ("Add New " + getRoleDisplayName(roleChar) + " Account") : "New Account Registration", 55, '=');
    string name, email, phone, username, password;
    if (!promptField(db, "Full Name", "Full Name", name, 100) ||
        !promptField(db, "Email Address", "Email address", email, 100, "Email") ||
        !promptField(db, "Phone Number", "Phone number", phone, 20, "PhoneNumber") ||
        !promptField(db, "Desired Username", "Username", username, 20, "Username") ||
        !promptConfirmedPassword(password, true, "", roleChar == 'S') ||
        !Util::confirm("\nConfirm registration for username '" + username + "' (" + getRoleDisplayName(roleChar) + ")? (y/n): ") ||
        (isAdminAdd && !Util::verifySession(db, adminUserID, 'A'))) return false;

    if (bool created = false; !Util::runQuery(created, "Failed to create user", Query::createUser, db, name, email, username, phone, password, roleChar)) return false;
    Util::showCard("Account Created Successfully!",
        "[SUCCESS] User '" + name + "' registered successfully!\nUsername:     " + username + "\nAccount Type: " + getRoleDisplayName(roleChar) + "\n"
        + ((roleChar == 'S' && password == "student123") ? ("Default Pass: " + password + "\n") : "") + "\nCredentials are now active in the system.\n", 55);
    return true;
}

bool UserManagement::editUser(Database& db, int targetUserID, int adminViewerID) {
    bool isAdminView = (adminViewerID > 0), needsRefresh = true, hasMutated = false;
    int viewerID = isAdminView ? adminViewerID : targetUserID;
    char viewerRole = isAdminView ? 'A' : '\0';
    string userIDText = to_string(targetUserID), idSuffix = isAdminView ? (" (ID #" + userIDText + ")") : "";
    mysqlpp::StoreQueryResult userResult;

    while (true) {
        if (isAdminView && !Util::verifySession(db, adminViewerID, 'A')) return hasMutated;
        if (needsRefresh && !Util::fetchResult(userResult, isAdminView ? ("[ERROR] User ID #" + userIDText + " does not exist.") : "[ERROR] Could not load profile details.", Query::getUserDetails, db, targetUserID)) return hasMutated;
        needsRefresh = false;

        const mysqlpp::Row& row = userResult[0];
        char currentRole = row["Role"].at(0);
        string currentUsername = string(row["Username"]);

        if (static_cast<int>(row["IsDeleted"]) != 0) {
            if (isAdminView) Util::showCard("Deleted User #" + userIDText,
                "Full Name:        " + string(row["Name"]) + "\nUsername:         " + currentUsername + "\nEmail Address:    " + string(row["Email"])
                + "\nPhone Number:     " + string(row["PhoneNumber"]) + "\nRole:             " + getRoleDisplayName(currentRole)
                + "\nDeletion Date:    " + string(row["DeletionDate"]) + "\nDeletion Reason:  " + string(row["DeletionReason"]) + "\n", 55);
            return hasMutated;
        }

        bool readOnlyRole = (isAdminView && currentRole == 'S'), readOnlyEmail = (!isAdminView && currentRole == 'S');
        const Util::MenuItem items[] = {
            { isAdminView ? ("Role:           " + getRoleDisplayName(currentRole) + " (" + currentRole + ")" + (readOnlyRole ? " (Read Only)" : "")) : "", 1 },
            { "Full Name:      " + string(row["Name"]), 2 }, { "Username:       " + currentUsername, 3 },
            { "Email Address:  " + string(row["Email"]) + (readOnlyEmail ? " (Read Only)" : ""), 4 }, { "Phone Number:   " + string(row["PhoneNumber"]), 5 },
            { isAdminView ? "Reset Password: ********" : "Password:       ********", 6 },
            { isAdminView ? "Delete User Account" : "", 7 }, { isAdminView ? "Return to User List" : "Return to Main Menu", 8 }
        };

        int choice = Util::selectMenu(isAdminView ? ("Selected User" + idSuffix) : "My Profile", items, isAdminView ? 68 : 76,
            "  User ID:        " + string(row["UserID"]) + "\n"
            + (isAdminView ? ("  Active Rentals: " + string(row["ActiveRentals"]) + " bike(s)\n  Open Repairs:   " + string(row["ActiveRepairs"]) + " repair job(s)\n")
                           : ("  Role:           " + getRoleDisplayName(currentRole) + " (" + currentRole + ")\n")));
        if (choice == 8 || !Util::verifySession(db, viewerID, viewerRole)) return hasMutated;

        if ((choice == 1 && readOnlyRole) || (choice == 4 && readOnlyEmail)) {
            Util::showMessage(string("[ERROR] Institutional ") + (choice == 1 ? "student account roles" : "email addresses") + " cannot be modified.");
            continue;
        }
        bool updated = false;
        if (choice == 1) {
            char newRole = selectRoleMenu("Update Role" + idSuffix, "  User: " + currentUsername + " | Current Role: " + getRoleDisplayName(currentRole) + " (" + currentRole + ")\n", 60, false);
            if (newRole == '\0' || newRole == currentRole) continue;
            if (targetUserID == adminViewerID && newRole != 'A') {
                Util::showMessage("[ERROR] You cannot change your own Administrator role.");
                continue;
            }
            if (newRole == 'N') {
                if (!Util::fetchResult(userResult, "[ERROR] User ID #" + userIDText + " no longer exists.", Query::getUserDetails, db, targetUserID)) return hasMutated;
                if (int openRepairs = static_cast<int>(userResult[0]["ActiveRepairs"]); openRepairs > 0 && !Util::confirm("Confirm Role Demotion",
                        "WARNING: User '" + currentUsername + "' currently has " + to_string(openRepairs)
                        + " open repair ticket(s).\nDemoting this user to " + getRoleDisplayName(newRole)
                        + " will cancel those open ticket(s) and return the bike(s) to Damaged ('D').\n\n",
                        "Continue and demote user? (y/n): ", 60, '-', false)) {
                    needsRefresh = true;
                    continue;
                }
            }
            if (!Util::verifySession(db, adminViewerID, 'A')) return hasMutated;
            if (int releasedRepairs = 0; Util::runQuery(updated, "Role update failed", Query::updateUserRole, db, targetUserID, newRole, releasedRepairs)) {
                Util::showMessage(updated
                    ? ("[SUCCESS] User role updated to " + getRoleDisplayName(newRole) + "!"
                       + (releasedRepairs > 0 ? ("\n" + to_string(releasedRepairs) + " open repair ticket(s) released and bike(s) returned to Damaged ('D').") : ""))
                    : "[ERROR] Account role could not be updated (deactivated, student, last active admin, or no longer exists).");
                needsRefresh = true; hasMutated |= updated;
            }
        } else if (choice >= 2 && choice <= 5) {
            struct FieldSpec { const char *label, *prompt, *column; int maxLength; };
            static const FieldSpec specs[] = {
                { "Name", "full name", "Name", 100 }, { "Username", "username", "Username", 20 },
                { "Email", "email address", "Email", 100 }, { "Phone Number", "phone number", "PhoneNumber", 20 }
            };
            const FieldSpec& spec = specs[choice - 2];
            string newValue = Util::promptTextUpdate("Change " + string(spec.label) + idSuffix, spec.label, string(row[spec.column]),
                "Enter new " + string(spec.prompt) + " (or press Enter to cancel): ", false, spec.maxLength);
            if (newValue.empty()) continue;
            if (!Util::verifySession(db, viewerID, viewerRole)) return hasMutated;
            if (const char* validationError = validateUserField(spec.column, newValue)) Util::showMessage(string("[ERROR] ") + validationError);
            else if (((choice != 3 && choice != 4) || checkUserUnique(db, spec.column, newValue, targetUserID, "[ERROR] The " + string(spec.prompt) + " '" + newValue + "' is already in use.") == 0) &&
                     Util::runQuery(updated, "Update failed", Query::updateField, db, "USER", targetUserID, spec.column, newValue, " AND DeletionDate IS NULL")) {
                if (!updated && !isAdminView) return hasMutated;
                Util::showMessage(updated ? ("[SUCCESS] " + string(spec.label) + " updated successfully!") : "[ERROR] Account was deactivated or no longer exists.");
                needsRefresh = true; hasMutated |= updated;
            }
        } else if (choice == 6) {
            bool requireCurrentPassword = (!isAdminView || targetUserID == adminViewerID);
            Util::printHeader(requireCurrentPassword ? "Change Password" : ("Reset Password for " + currentUsername), 55, '-');
            string currentPassword, newPassword;
            if (requireCurrentPassword) {
                if ((currentPassword = Util::readPassword("Enter Current Password (or 0 to cancel): ")).empty() || currentPassword == "0") continue;
                mysqlpp::StoreQueryResult passwordCheck;
                if (!Util::runQuery(passwordCheck, "Password change failed", Query::getUserAuth, db, targetUserID, string(), currentPassword)) continue;
                if (passwordCheck.empty()) {
                    if (!Util::verifySession(db, viewerID, viewerRole)) return hasMutated;
                    Util::showMessage("[ERROR] Current password is incorrect.");
                    continue;
                }
            }
            if (!promptConfirmedPassword(newPassword, false, currentPassword)) continue;
            if (!Util::verifySession(db, viewerID, viewerRole)) return hasMutated;
            if (Util::runQuery(updated, requireCurrentPassword ? "Password change failed" : "Password reset failed", Query::updateUserPassword, db, targetUserID, newPassword)) {
                if (!updated && !isAdminView) return hasMutated;
                Util::showMessage(updated ? (requireCurrentPassword ? "[SUCCESS] Password changed successfully!" : ("[SUCCESS] Password for '" + currentUsername + "' has been reset."))
                                          : "[ERROR] Password could not be updated (account deactivated or no longer exists).");
                if (!updated) needsRefresh = true;
            }
        } else {
            if (deleteUserPrompt(db, adminViewerID, targetUserID)) return true;
            needsRefresh = true;
        }
    }
}

void UserManagement::menu(Database& db, int currentUserID) {
    mysqlpp::StoreQueryResult result;
    bool needsRefresh = true;
    while (true) {
        if (!Util::verifySession(db, currentUserID, 'A')) return;
        Util::PageChoice page = Util::paginate(needsRefresh, result,
            { "MANAGE USERS", "Update", 0, "No users registered in the system. Press [A] to add a user.", true, true }, db,
            "SELECT u.UserID AS 'User ID', CASE u.Role WHEN 'S' THEN 'Student' WHEN 'N' THEN 'Non-Student' WHEN 'E' THEN 'Staff' WHEN 'A' THEN 'Admin' ELSE u.Role END AS 'Role', "
            "u.Username AS 'Username', u.Name AS 'Full Name', u.Email AS 'Email Address', CASE WHEN u.DeletionDate IS NULL THEN 'Active' ELSE 'Deleted' END AS 'Status' "
            "FROM USER u ORDER BY (u.DeletionDate IS NOT NULL) ASC, u.DeletionDate DESC, u.UserID ASC;");
        if (page.action == Util::PAGE_CANCEL || !Util::verifySession(db, currentUserID, 'A')) return;
        if (page.action == Util::PAGE_ADD) needsRefresh = addUser(db, currentUserID);
        else if (page.id > 0 && page.rowIndex >= 0)
            needsRefresh = (page.action == Util::PAGE_DELETE) ? deleteUserPrompt(db, currentUserID, page.id) : editUser(db, page.id, currentUserID);
    }
}
