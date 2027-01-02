#include "UserManagement.h"
#include "Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

static mysqlpp::StoreQueryResult getUserDetails(int userID) {
    return Database::query(R"(SELECT u.UserID, u.Name, u.Email, u.Username, u.PhoneNumber, u.Role, (u.DeletionDate IS NOT NULL) AS IsDeleted,
              COALESCE(DATE_FORMAT(u.DeletionDate, '%%Y-%%m-%%d %%H:%%i'), 'N/A') AS DeletionDate, COALESCE(u.DeletionReason, 'N/A') AS DeletionReason,
              (SELECT COUNT(*) FROM RENTAL WHERE UserID = u.UserID AND EndTime IS NULL) AS ActiveRentals,
              (SELECT COUNT(*) FROM REPAIR WHERE UserID = u.UserID AND DateFixed IS NULL) AS ActiveRepairs FROM USER u WHERE u.UserID = %0;)", userID);
}

static int updateUserRole(int userID, char newRole) {
    if (!Query::canModifyPrivilegedRole(userID, newRole) ||
        Database::execute("UPDATE USER SET Role = %0q WHERE UserID = %1 AND DeletionDate IS NULL AND Role != 'S';", newRole, userID).rows() == 0) return 0;
    if (newRole != 'N') return 1;
    Database::execute(R"(UPDATE BIKE b JOIN REPAIR r ON b.BikeID = r.BikeID SET b.State = 'D'
               WHERE r.UserID = %0 AND r.DateFixed IS NULL AND b.State = 'R';)", userID);
    return static_cast<int>(Database::execute("DELETE FROM REPAIR WHERE UserID = %0 AND DateFixed IS NULL;", userID).rows()) + 1;
}

static char selectRoleMenu(const string& title, const string& headerText, bool allowStudent = false) {
    return static_cast<char>(Util::selectMenu(title, {
        { 'S', allowStudent ? "Student (S)" : "" },
        { 'N', "Non-Student (N)" }, { 'E', "Staff (E)" }, { 'A', "Admin (A)" }
    }, allowStudent ? 55 : 60, headerText, "Cancel"));
}

static int checkUserUnique(const char* column, const string& value, int excludeID = 0) {
    bool isEmail = (column[0] == 'E'), alreadyUsed = false;
    if (!runQuery(alreadyUsed, excludeID == 0 ? "Database query error" : "Update failed", Query::recordExists, "USER", "UserID", column, value, excludeID)) return -1;
    if (!alreadyUsed) return 0;
    if (excludeID == 0) cout << "[ERROR] " << (isEmail ? "Email address" : "Username") << " '" << value << "' is already in use. Please choose another.\n";
    else Util::showMessage(string("[ERROR] The ") + (isEmail ? "email address" : "username") + " '" + value + "' is already in use.");
    return 1;
}

static const char* validateUserField(const char* column, const string& value) {
    if (column[0] == 'E') {
        size_t atPos = value.find('@'), dotPos = (atPos != string::npos) ? value.find('.', atPos + 1) : string::npos;
        bool isValid = atPos != string::npos && atPos > 0 && value.find('@', atPos + 1) == string::npos &&
                       dotPos != string::npos && dotPos > atPos + 1 && value.back() != '.' && value.find("..", atPos + 1) == string::npos;
        for (size_t index = 0; isValid && index < value.size(); ++index)
            isValid = (static_cast<unsigned char>(value[index]) > 32 && value[index] != 127);
        if (!isValid) return "Please enter a valid email address (e.g. name@example.com).";
    } else if (column[0] == 'P') {
        int digitCount = 0;
        for (size_t index = 0; digitCount >= 0 && index < value.size(); ++index)
            if (value[index] >= '0' && value[index] <= '9') ++digitCount;
            else if (value[index] != '+' && value[index] != '-' && value[index] != ' ' && value[index] != '(' && value[index] != ')') digitCount = -1;
        if (digitCount < 7 || digitCount > 15) return "Phone number must contain 7-15 digits and only digits, spaces, '+', '-', '(' or ')'.";
    } else if (column[0] == 'U') {
        bool validChars = (value.length() >= 3 && value.length() <= 20);
        for (size_t index = 0; validChars && index < value.size(); ++index)
            validChars = (value[index] >= 'a' && value[index] <= 'z') || (value[index] >= 'A' && value[index] <= 'Z') ||
                         (value[index] >= '0' && value[index] <= '9') || value[index] == '_' || value[index] == '-' || value[index] == '.';
        if (!validChars) return "Username must be 3-20 characters (letters, digits, '_', '-', '.').";
    }
    return nullptr;
}

static bool promptField(string& outValue, const char* column = "") {
    static constexpr const char *prompts[] = { "Full Name", "Email Address", "Phone Number", "Desired Username" },
                                *labels[] = { "Full Name", "Email address", "Phone number", "Username" };
    int fieldIndex = (column[0] == 'E') ? 1 : ((column[0] == 'P') ? 2 : ((column[0] == 'U') ? 3 : 0)), maxLength = (fieldIndex >= 2) ? 20 : 100;
    while (true) {
        if ((outValue = Util::readLine(string("Enter ") + prompts[fieldIndex] + " (or 0 to cancel): ")) == "0") return false;
        if (outValue.empty()) cout << "[ERROR] " << labels[fieldIndex] << " cannot be empty. Please try again.\n";
        else if (Util::utf8Length(outValue) > maxLength) cout << "[ERROR] " << labels[fieldIndex] << " must be at most " << maxLength << " characters.\n";
        else if (const char* validationError = validateUserField(column, outValue)) cout << "[ERROR] " << validationError << "\n";
        else {
            int status = (column[0] == 'E' || column[0] == 'U') ? checkUserUnique(column, outValue) : 0;
            if (status <= 0) return status == 0;
        }
    }
}

static bool promptConfirmedPassword(string& outPassword, char roleChar = '\0') {
    bool retryUntilValid = (roleChar != '\0');
    while (true) {
        string input = Util::readPassword((roleChar == 'S') ? "Enter Student Password (Enter for 'student123', or 0 to cancel): "
                                                            : (retryUntilValid ? "Enter Password (or 0 to cancel): " : "Enter New Password (or 0 to cancel): "));
        if (input == "0" || (!retryUntilValid && input.empty())) return false;
        if (input.empty() && roleChar == 'S') {
            outPassword = "student123";
            return true;
        }
        const char* error = input.empty() ? "Password cannot be empty."
            : ((input.length() < 6) ? "Password must be at least 6 characters."
                : ((!outPassword.empty() && input == outPassword) ? "New password cannot be the same as current password." : nullptr));
        if (error == nullptr) {
            string confirmPassword = Util::readPassword(retryUntilValid ? "Confirm Password (or 0 to cancel): " : "Confirm New Password: ");
            if (retryUntilValid && confirmPassword == "0") return false;
            else if (input == confirmPassword) {
                outPassword = input;
                return true;
            }
            error = retryUntilValid ? "Passwords do not match. Please re-enter your password." : "Passwords do not match. Operation cancelled.";
        }
        if (!retryUntilValid) {
            Util::showMessage(string("[ERROR] ") + error);
            return false;
        }
        cout << "[ERROR] " << error << (input.length() < 6 ? " Please try again.\n" : "\n");
    }
}

static bool deleteUserPrompt(int targetUserID) {
    mysqlpp::StoreQueryResult userResult;
    if (!runQuery(userResult, "Query failed", getUserDetails, targetUserID)) return false;
    string userIDText = to_string(targetUserID);
    if (userResult.empty() || static_cast<int>(userResult[0]["IsDeleted"]) != 0) {
        Util::showMessage(userResult.empty() ? ("[ERROR] User ID #" + userIDText + " no longer exists.") : ("[INFO] User #" + userIDText + " is already deleted."));
        return true;
    }

    const mysqlpp::Row& userRow = userResult[0];
    int activeRentals = static_cast<int>(userRow["ActiveRentals"]), activeRepairs = static_cast<int>(userRow["ActiveRepairs"]);
    if (targetUserID == Database::currentUserID || activeRentals > 0 || activeRepairs > 0) {
        Util::showMessage(targetUserID == Database::currentUserID ? "[ERROR] You cannot delete your own Administrator account."
            : (activeRentals > 0 ? ("[ERROR] Cannot delete user: Account has " + to_string(activeRentals) + " active rental(s). Active rentals must be returned first.")
                                 : ("[ERROR] Cannot delete user: Staff member is currently assigned to " + to_string(activeRepairs) + " open repair job(s). Please cancel or complete repairs first.")));
        return false;
    }

    string reason = Util::promptReasonConfirm("Delete User Account (ID #" + userIDText + ")", "WARNING: Deleting a user account will deactivate their access.",
        "Are you sure you want to delete user '" + string(userRow["Name"]) + "' (" + string(userRow["Username"]) + ")? (y/n): ", -60);
    bool deleted = false;
    if (reason.empty() || !verifySession('A') || !runQuery<true>(deleted, "Delete failed", Query::deactivateUserInTx, targetUserID, reason, true)) return false;
    Util::showMessage(deleted ? ("[SUCCESS] User #" + userIDText + " successfully deleted.")
                              : ("[ERROR] User #" + userIDText + " could not be deleted (active rental/repair, last active admin, or already deleted)."));
    return true;
}

bool UserManagement::addUser() {
    bool isAdminAdd = (Database::currentUserID > 0), created = false;
    char roleChar = isAdminAdd ? selectRoleMenu("Add New User Account", "Select Account Role:\n", true) : 'N';
    if (roleChar == '\0' || (isAdminAdd && !verifySession('A'))) return false;

    Util::printHeader(isAdminAdd ? ("Add New " + getRoleDisplayName(roleChar) + " Account") : "New Account Registration", 55);
    string name, email, phone, username, password;
    if (!promptField(name) || !promptField(email, "Email") ||
        !promptField(phone, "PhoneNumber") || !promptField(username, "Username") ||
        !promptConfirmedPassword(password, roleChar) ||
        !Util::confirm("\nConfirm registration for username '" + username + "' (" + getRoleDisplayName(roleChar) + ")? (y/n): ") ||
        (isAdminAdd && !verifySession('A')) ||
        !runQuery(created, "Failed to create user", Query::createUser, name, email, username, phone, password, roleChar) || !created) return false;

    Util::showCard("Account Created Successfully!",
        "[SUCCESS] User '" + name + "' registered successfully!\nUsername:     " + username + "\nAccount Type: " + getRoleDisplayName(roleChar) + "\n"
        + ((roleChar == 'S' && password == "student123") ? "Default Pass: student123\n" : "") + "\nCredentials are now active in the system.\n", 55);
    return true;
}

bool UserManagement::editUser(int targetUserID) {
    bool isAdminView = (targetUserID > 0), needsRefresh = true, hasMutated = false;
    if (!isAdminView) targetUserID = Database::currentUserID;
    char viewerRole = isAdminView ? 'A' : '\0';
    string userIDText = to_string(targetUserID), idSuffix = isAdminView ? (" (ID #" + userIDText + ")") : "";
    mysqlpp::StoreQueryResult userResult;

    while (true) {
        if (isAdminView && !verifySession('A')) return hasMutated;
        if (needsRefresh && !fetchResult(userResult, isAdminView ? ("[ERROR] User ID #" + userIDText + " does not exist.") : "[ERROR] Could not load profile details.", getUserDetails, targetUserID)) return hasMutated;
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

        bool readOnlyRole = (isAdminView && currentRole == 'S'), readOnlyEmail = (!isAdminView && currentRole == 'S'), updated = false;
        int choice = Util::selectMenu(isAdminView ? ("Selected User" + idSuffix) : "My Profile", {
            { 1, isAdminView ? ("Role:           " + getRoleDisplayName(currentRole) + " (" + currentRole + ")" + (readOnlyRole ? " (Read Only)" : "")) : "" },
            { 2, "Full Name:      " + string(row["Name"]) }, { 3, "Username:       " + currentUsername },
            { 4, "Email Address:  " + string(row["Email"]) + (readOnlyEmail ? " (Read Only)" : "") }, { 5, "Phone Number:   " + string(row["PhoneNumber"]) },
            { 6, isAdminView ? "Reset Password: ********" : "Password:       ********" },
            { 7, isAdminView ? "Delete User Account" : "" }
        }, isAdminView ? 68 : 76,
            "  User ID:        " + string(row["UserID"]) + "\n"
            + (isAdminView ? ("  Active Rentals: " + string(row["ActiveRentals"]) + " bike(s)\n  Open Repairs:   " + string(row["ActiveRepairs"]) + " repair job(s)\n")
                           : ("  Role:           " + getRoleDisplayName(currentRole) + " (" + currentRole + ")\n")));
        if (choice == 0 || !verifySession(viewerRole)) return hasMutated;
        else if ((choice == 1 && readOnlyRole) || (choice == 4 && readOnlyEmail))
            Util::showMessage(string("[ERROR] Institutional ") + (choice == 1 ? "student account roles" : "email addresses") + " cannot be modified.");
        else if (choice == 1) {
            char newRole = selectRoleMenu("Update Role" + idSuffix, "  User: " + currentUsername + " | Current Role: " + getRoleDisplayName(currentRole) + " (" + currentRole + ")\n");
            int roleStatus = 0;
            if (newRole == '\0' || newRole == currentRole) continue;
            else if (targetUserID == Database::currentUserID) Util::showMessage("[ERROR] You cannot change your own Administrator role.");
            else if (newRole == 'N' && !fetchResult(userResult, "[ERROR] User ID #" + userIDText + " no longer exists.", getUserDetails, targetUserID)) return hasMutated;
            else if (newRole == 'N' && static_cast<int>(userResult[0]["ActiveRepairs"]) > 0 && !Util::confirm("Confirm Role Demotion",
                    "WARNING: User '" + currentUsername + "' currently has " + string(userResult[0]["ActiveRepairs"])
                    + " open repair ticket(s).\nDemoting this user to " + getRoleDisplayName(newRole)
                    + " will cancel those open ticket(s) and return the bike(s) to Damaged ('D').\n\n",
                    "Continue and demote user? (y/n): ", -60)) continue;
            else if (!verifySession('A')) return hasMutated;
            else if (runQuery<true>(roleStatus, "Role update failed", updateUserRole, targetUserID, newRole)) {
                Util::showMessage(roleStatus > 0
                    ? ("[SUCCESS] User role updated to " + getRoleDisplayName(newRole) + "!"
                       + (roleStatus > 1 ? ("\n" + to_string(roleStatus - 1) + " open repair ticket(s) released and bike(s) returned to Damaged ('D').") : ""))
                    : "[ERROR] Account role could not be updated (deactivated, student, last active admin, or no longer exists).");
                needsRefresh = true;
                hasMutated |= (roleStatus > 0);
            }
        } else if (choice >= 2 && choice <= 5) {
            static constexpr const char *labels[] = { "Name", "Username", "Email", "Phone Number" },
                                        *prompts[] = { "full name", "username", "email address", "phone number" },
                                        *columns[] = { "Name", "Username", "Email", "PhoneNumber" };
            int fieldIndex = choice - 2;
            string newValue = Util::promptTextUpdate("Change " + string(labels[fieldIndex]) + idSuffix, labels[fieldIndex], string(row[columns[fieldIndex]]),
                "Enter new " + string(prompts[fieldIndex]) + " (or press Enter to cancel): ", (fieldIndex % 2 == 0) ? 100 : 20);
            if (newValue.empty()) continue;
            else if (!verifySession(viewerRole)) return hasMutated;
            else if (const char* validationError = validateUserField(columns[fieldIndex], newValue)) Util::showMessage(string("[ERROR] ") + validationError);
            else if (((choice != 3 && choice != 4) || checkUserUnique(columns[fieldIndex], newValue, targetUserID) == 0) &&
                     runQuery(updated, "Update failed", Query::updateField, "USER", "UserID", targetUserID, columns[fieldIndex], newValue)) {
                if (!updated && !isAdminView) return hasMutated;
                Util::showMessage(updated ? ("[SUCCESS] " + string(labels[fieldIndex]) + " updated successfully!") : "[ERROR] Account was deactivated or no longer exists.");
                needsRefresh = true;
                hasMutated |= updated;
            }
        } else if (choice == 6) {
            bool requireCurrentPassword = (!isAdminView || targetUserID == Database::currentUserID);
            Util::printHeader(requireCurrentPassword ? "Change Password" : ("Reset Password for " + currentUsername), -55);
            string password;
            if (requireCurrentPassword) {
                mysqlpp::StoreQueryResult passwordCheck;
                if ((password = Util::readPassword("Enter Current Password (or 0 to cancel): ")).empty() || password == "0" ||
                    !runQuery(passwordCheck, "Password change failed", Query::getUserAuth, targetUserID, password)) continue;
                if (passwordCheck.empty()) {
                    if (!verifySession(viewerRole)) return hasMutated;
                    Util::showMessage("[ERROR] Current password is incorrect.");
                    continue;
                }
            }

            if (!promptConfirmedPassword(password)) continue;
            if (!verifySession(viewerRole)) return hasMutated;
            if (runQuery(updated, requireCurrentPassword ? "Password change failed" : "Password reset failed",
                    string("UPDATE USER SET Password = ") + Query::saltedHashSql + " WHERE UserID = %1 AND DeletionDate IS NULL;", password, targetUserID)) {
                if (!updated && !isAdminView) return hasMutated;
                Util::showMessage(updated ? (requireCurrentPassword ? "[SUCCESS] Password changed successfully!" : ("[SUCCESS] Password for '" + currentUsername + "' has been reset."))
                                          : "[ERROR] Password could not be updated (account deactivated or no longer exists).");
                if (!updated) needsRefresh = true;
            }
        } else if (deleteUserPrompt(targetUserID)) return true;
        else needsRefresh = true;
    }
}

void UserManagement::menu() {
    mysqlpp::StoreQueryResult result;
    for (bool needsRefresh = true; verifySession('A'); ) {
        Util::PageChoice page = paginate(needsRefresh, result,
            { "MANAGE USERS", "Update", 0, "No users registered in the system. Press [A] to add a user.", "Add", true },
            R"(SELECT u.UserID AS 'User ID', CASE u.Role WHEN 'S' THEN 'Student' WHEN 'N' THEN 'Non-Student' WHEN 'E' THEN 'Staff' WHEN 'A' THEN 'Admin' ELSE u.Role END AS 'Role',
            u.Username AS 'Username', u.Name AS 'Full Name', u.Email AS 'Email Address', CASE WHEN u.DeletionDate IS NULL THEN 'Active' ELSE 'Deleted' END AS 'Status'
            FROM USER u ORDER BY (u.DeletionDate IS NOT NULL) ASC, u.DeletionDate DESC, u.UserID ASC;)");
        if (page.action == Util::PAGE_CANCEL || (page.action != Util::PAGE_SELECT && !verifySession('A'))) return;
        if (page.action == Util::PAGE_ADD) needsRefresh = addUser();
        else if (page.hasRow()) needsRefresh = (page.action == Util::PAGE_DELETE) ? deleteUserPrompt(page.id) : editUser(page.id);
    }
}
