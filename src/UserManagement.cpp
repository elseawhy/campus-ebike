#include "UserManagement.h"
#include "Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

string UserManagement::getRoleDisplayName(char role) {
    switch (role) {
        case 'S': return "Student";  case 'N': return "Non-Student";
        case 'E': return "Staff";    case 'A': return "Admin";
        default:  return "Unknown";
    }
}

static char selectRoleMenu(const string& title, const string& headerText, int width = 55, bool includeStudent = true) {
    const Util::MenuItem roleItems[] = {
        { includeStudent ? "Student (S)" : "", 'S' },
        { "Non-Student (N)", 'N' }, { "Staff (E)", 'E' }, { "Admin (A)", 'A' }, { "Cancel", 0 }
    };
    return static_cast<char>(Util::selectMenu(title, roleItems, width, headerText));
}

static int checkUserUnique(Database& db, const char* column, const string& value,
                           int excludeID, const char* errorContext,
                           const string& duplicateMessage, bool inlineError) {
    bool alreadyUsed = false;
    if (!Util::runQuery(alreadyUsed, errorContext, Query::recordExists, db, "USER", column, value, excludeID)) return -1;
    if (!alreadyUsed) return 0;
    if (inlineError) cout << duplicateMessage << "\n";
    else Util::showMessage(duplicateMessage);
    return 1;
}

static bool validateUserField(const char* column, const string& value, string& outError) {
    if (column == nullptr) return true;
    string columnName(column);
    if (columnName == "Email") {
        size_t atPos = value.find('@');
        bool hasBadChar = false;
        for (unsigned char character : value) {
            if (character <= 32 || character == 127) { hasBadChar = true; break; }
        }
        string domain = (atPos != string::npos) ? value.substr(atPos + 1) : "";
        size_t dotPos = domain.find('.');
        if (atPos == string::npos || atPos == 0 || atPos + 1 >= value.length() ||
            value.find('@', atPos + 1) != string::npos || hasBadChar ||
            dotPos == string::npos || dotPos == 0 || domain.back() == '.' ||
            domain.find("..") != string::npos) {
            outError = "Please enter a valid email address (e.g. name@example.com).";
            return false;
        }
    } else if (columnName == "PhoneNumber") {
        int digitCount = 0;
        for (unsigned char character : value) {
            if (character >= '0' && character <= '9') {
                ++digitCount;
            } else if (character != '+' && character != '-' && character != ' ' && character != '(' && character != ')') {
                digitCount = -1;
                break;
            }
        }
        if (digitCount < 7 || digitCount > 15) {
            outError = "Phone number must contain 7-15 digits and only digits, spaces, '+', '-', '(' or ')'.";
            return false;
        }
    } else if (columnName == "Username") {
        bool validChars = (value.length() >= 3 && value.length() <= 20);
        for (size_t index = 0; validChars && index < value.length(); ++index) {
            unsigned char character = static_cast<unsigned char>(value[index]);
            bool isAlpha = (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z');
            bool isDigit = (character >= '0' && character <= '9');
            if (!isAlpha && !isDigit && character != '_' && character != '-' && character != '.') validChars = false;
        }
        if (!validChars) {
            outError = "Username must be 3-20 characters (letters, digits, '_', '-', '.').";
            return false;
        }
    }
    return true;
}

static bool promptField(Database& db, const string& prompt, const string& fieldLabel,
                        string& outValue, size_t maxLength,
                        const char* column = nullptr, bool checkUnique = false) {
    while (true) {
        outValue = Util::readLine(prompt);
        if (outValue == "0") return false;
        string validationError;
        if (outValue.empty()) {
            cout << "[ERROR] " << fieldLabel << " cannot be empty. Please try again.\n";
        } else if (Util::utf8Length(outValue) > maxLength) {
            cout << "[ERROR] " << fieldLabel << " must be at most " << maxLength << " characters.\n";
        } else if (!validateUserField(column, outValue, validationError)) {
            cout << "[ERROR] " << validationError << "\n";
        } else if (checkUnique && column != nullptr) {
            int status = checkUserUnique(
                db, column, outValue, 0, "Database query error",
                "[ERROR] " + fieldLabel + " '" + outValue + "' is already in use. Please choose another.", true);
            if (status < 0) return false;
            if (status == 0) return true;
        } else {
            return true;
        }
    }
}

static bool promptConfirmedPassword(string& outPassword, bool retryUntilValid = true,
                                    const string& disallowSameAs = "", bool allowEmptyDefault = false) {
    while (true) {
        outPassword = Util::readPassword(
            allowEmptyDefault ? "Enter Student Password (Enter for 'student123', or 0 to cancel): "
                              : (retryUntilValid ? "Enter Password (or 0 to cancel): "
                                                 : "Enter New Password (or 0 to cancel): "));
        if (outPassword == "0" || (!retryUntilValid && outPassword.empty())) return false;
        if (outPassword.empty()) {
            if (allowEmptyDefault) {
                outPassword = "student123";
                return true;
            }
            cout << "[ERROR] Password cannot be empty. Please try again.\n";
            continue;
        }
        if (outPassword.length() < 6) {
            if (!retryUntilValid) {
                Util::showMessage("[ERROR] Password must be at least 6 characters.");
                return false;
            }
            cout << "[ERROR] Password must be at least 6 characters. Please try again.\n";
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
    if (static_cast<int>(userRow["IsDeleted"]) != 0) {
        Util::showMessage("[INFO] User #" + to_string(targetUserID) + " is already deleted.");
        return true;
    }
    int activeRentals = static_cast<int>(userRow["ActiveRentals"]);
    int activeRepairs = static_cast<int>(userRow["ActiveRepairs"]);
    string blockError;
    if (targetUserID == currentUserID) blockError = "You cannot delete your own Administrator account.";
    else if (activeRentals > 0) blockError = "Cannot delete user: Account has " + to_string(activeRentals) + " active rental(s). Active rentals must be returned first.";
    else if (activeRepairs > 0) blockError = "Cannot delete user: Staff member is currently assigned to " + to_string(activeRepairs) + " open repair job(s). Please cancel or complete repairs first.";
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
    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) return false;
    bool deleted = false;
    if (!Util::runQuery(deleted, "Delete failed", Query::deleteUser, db, targetUserID, reason)) return false;
    Util::showMessage(deleted
        ? ("[SUCCESS] User #" + to_string(targetUserID) + " successfully deleted.")
        : ("[ERROR] User #" + to_string(targetUserID) + " could not be deleted (active rental/repair, last active admin, or already deleted)."));
    return true;
}

bool UserManagement::addUser(Database& db, bool isAdminAdd, int adminUserID) {
    char roleChar = isAdminAdd ? selectRoleMenu("Add New User Account", "Select Account Role:\n") : 'N';
    if (roleChar == '\0') return false;
    if (isAdminAdd && adminUserID > 0 && !Util::verifySession(Query::isSessionValid, db, adminUserID, 'A')) return false;

    Util::printHeader(isAdminAdd ? ("Add New " + getRoleDisplayName(roleChar) + " Account")
                                 : "New Account Registration", 55, '=');

    string name, email, phone, username;
    if (!promptField(db, "Enter Full Name (or 0 to cancel): ", "Full Name", name, 100) ||
        !promptField(db, "Enter Email Address (or 0 to cancel): ", "Email address", email, 100, "Email", true) ||
        !promptField(db, "Enter Phone Number (or 0 to cancel): ", "Phone number", phone, 20, "PhoneNumber", false) ||
        !promptField(db, "Enter Desired Username (or 0 to cancel): ", "Username", username, 20, "Username", true)) {
        return false;
    }

    string password;
    if (!promptConfirmedPassword(password, true, "", roleChar == 'S')) return false;
    if (!Util::confirm("\nConfirm registration for username '" + username + "' (" + getRoleDisplayName(roleChar) + ")? (y/n): ")) return false;
    if (isAdminAdd && adminUserID > 0 && !Util::verifySession(Query::isSessionValid, db, adminUserID, 'A')) return false;

    if (!Util::runQuery("Failed to create user", Query::createUser, db, name, email, username, phone, password, roleChar)) return false;
    Util::showCard("Account Created Successfully!",
        "[SUCCESS] User '" + name + "' registered successfully!\n"
        "Username:     " + username + "\n"
        "Account Type: " + getRoleDisplayName(roleChar) + "\n"
        + ((roleChar == 'S' && password == "student123") ? ("Default Pass: " + password + "\n") : "")
        + "\nCredentials are now active in the system.\n",
        55);
    return true;
}

bool UserManagement::editUser(Database& db, int targetUserID, int adminViewerID) {
    bool isAdminView = (adminViewerID > 0);
    bool needsRefresh = true;
    bool hasMutated = false;
    mysqlpp::StoreQueryResult userResult;

    while (true) {
        if (isAdminView && !Util::verifySession(Query::isSessionValid, db, adminViewerID, 'A')) return hasMutated;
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

        if (static_cast<int>(row["IsDeleted"]) != 0) {
            if (isAdminView) {
                Util::showCard("Deleted User #" + to_string(targetUserID),
                    "Full Name:        " + currentName + "\n"
                    "Username:         " + currentUsername + "\n"
                    "Email Address:    " + currentEmail + "\n"
                    "Phone Number:     " + currentPhone + "\n"
                    "Role:             " + getRoleDisplayName(currentRole) + "\n"
                    "Deletion Date:    " + string(row["DeletionDate"]) + "\n"
                    "Deletion Reason:  " + string(row["DeletionReason"]) + "\n",
                    55);
            }
            return hasMutated;
        }

        string info = "  User ID:        " + string(row["UserID"]) + "\n"
                    + (isAdminView
                        ? ("  Active Rentals: " + string(row["ActiveRentals"]) + " bike(s)\n"
                           "  Open Repairs:   " + string(row["ActiveRepairs"]) + " repair job(s)\n")
                        : ("  Role:           " + getRoleDisplayName(currentRole) + " (" + currentRole + ")\n"));

        bool readOnlyRole = (isAdminView && currentRole == 'S');
        bool readOnlyEmail = (!isAdminView && currentRole == 'S');
        const Util::MenuItem items[] = {
            { isAdminView ? ("Role:           " + getRoleDisplayName(currentRole) + " (" + currentRole + ")" + (readOnlyRole ? " (Read Only)" : "")) : "", 1 },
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
        if (!Util::verifySession(Query::isSessionValid, db, isAdminView ? adminViewerID : targetUserID, isAdminView ? 'A' : '\0')) return hasMutated;

        if (choice == 1) {
            if (readOnlyRole) {
                Util::showMessage("[ERROR] Institutional student account roles cannot be modified.");
                continue;
            }
            char newRole = selectRoleMenu("Update Role" + idSuffix,
                "  User: " + currentUsername + " | Current Role: "
                + getRoleDisplayName(currentRole) + " (" + currentRole + ")\n", 60, false);
            if (newRole == '\0' || newRole == currentRole) continue;
            if (targetUserID == adminViewerID && newRole != 'A') {
                Util::showMessage("[ERROR] You cannot change your own Administrator role.");
            } else {
                if (newRole == 'N') {
                    mysqlpp::StoreQueryResult liveUser;
                    if (!Util::fetchResult(liveUser, "[ERROR] User ID #" + to_string(targetUserID) + " no longer exists.",
                                           Query::getUserDetails, db, targetUserID, true)) {
                        return hasMutated;
                    }
                    int openRepairs = static_cast<int>(liveUser[0]["ActiveRepairs"]);
                    if (openRepairs > 0) {
                        Util::printHeader("Confirm Role Demotion", 60, '-');
                        cout << "WARNING: User '" << currentUsername << "' currently has " << openRepairs
                             << " open repair ticket(s).\n"
                             << "Demoting this user to " << getRoleDisplayName(newRole)
                             << " will cancel those open ticket(s) and return the bike(s) to Damaged ('D').\n\n";
                        if (!Util::confirm("Continue and demote user? (y/n): ")) {
                            needsRefresh = true;
                            continue;
                        }
                    }
                }
                if (!Util::verifySession(Query::isSessionValid, db, adminViewerID, 'A')) return hasMutated;
                bool updated = false;
                int releasedRepairs = 0;
                if (Util::runQuery(updated, "Role update failed", Query::updateUserRole, db, targetUserID, newRole, releasedRepairs)) {
                    Util::showMessage(updated
                        ? ("[SUCCESS] User role updated to " + getRoleDisplayName(newRole) + "!"
                           + (releasedRepairs > 0
                               ? ("\n" + to_string(releasedRepairs) + " open repair ticket(s) released and bike(s) returned to Damaged ('D').")
                               : ""))
                        : "[ERROR] Account role could not be updated (deactivated, student, last active admin, or no longer exists).");
                    needsRefresh = true;
                    if (updated) hasMutated = true;
                }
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
                "Enter new " + string(spec.prompt) + " (or press Enter to cancel): ",
                false, spec.maxLength);
            if (newValue.empty()) continue;
            if (!Util::verifySession(Query::isSessionValid, db, isAdminView ? adminViewerID : targetUserID, isAdminView ? 'A' : '\0')) return hasMutated;

            string validationError;
            if (!validateUserField(spec.column, newValue, validationError)) {
                Util::showMessage("[ERROR] " + validationError);
                continue;
            }
            if ((choice == 3 || choice == 4) &&
                checkUserUnique(db, spec.column, newValue, targetUserID, "Update failed",
                    "[ERROR] The " + string(spec.prompt) + " '" + newValue + "' is already in use.", false) != 0) {
                continue;
            }
            bool updated = false;
            if (Util::runQuery(updated, "Update failed", Query::updateUserField, db, targetUserID, spec.column, newValue)) {
                if (!updated && !isAdminView) return hasMutated;
                Util::showMessage(updated
                    ? ("[SUCCESS] " + string(spec.label) + " updated successfully!")
                    : "[ERROR] Account was deactivated or no longer exists.");
                needsRefresh = true;
                if (updated) hasMutated = true;
            }
        } else if (choice == 6) {
            bool requireCurrentPassword = (!isAdminView || targetUserID == adminViewerID);
            Util::printHeader(requireCurrentPassword ? "Change Password" : ("Reset Password for " + currentUsername), 55, '-');
            string currentPassword;
            if (requireCurrentPassword) {
                currentPassword = Util::readPassword("Enter Current Password (or 0 to cancel): ");
                if (currentPassword.empty() || currentPassword == "0") continue;
                bool passwordValid = false;
                if (!Util::runQuery(passwordValid, "Password change failed", Query::verifyPassword, db, targetUserID, currentPassword)) continue;
                if (!passwordValid) {
                    if (!Util::verifySession(Query::isSessionValid, db, targetUserID, isAdminView ? 'A' : '\0')) return hasMutated;
                    Util::showMessage("[ERROR] Current password is incorrect.");
                    continue;
                }
            }
            string newPassword;
            if (!promptConfirmedPassword(newPassword, false, currentPassword)) continue;
            if (!Util::verifySession(Query::isSessionValid, db, isAdminView ? adminViewerID : targetUserID, isAdminView ? 'A' : '\0')) return hasMutated;
            bool updated = false;
            if (Util::runQuery(updated, requireCurrentPassword ? "Password change failed" : "Password reset failed",
                               Query::updateUserPassword, db, targetUserID, newPassword)) {
                if (!updated && !isAdminView) return hasMutated;
                Util::showMessage(updated
                    ? (requireCurrentPassword ? "[SUCCESS] Password changed successfully!"
                                              : ("[SUCCESS] Password for '" + currentUsername + "' has been reset."))
                    : "[ERROR] Password could not be updated (account deactivated or no longer exists).");
                if (!updated) needsRefresh = true;
            }
        } else if (choice == 7) {
            mysqlpp::StoreQueryResult liveUser;
            if (!Util::fetchResult(liveUser, "[ERROR] User ID #" + to_string(targetUserID) + " no longer exists.",
                                   Query::getUserDetails, db, targetUserID, true)) {
                return true;
            }
            if (deleteUserPrompt(db, adminViewerID, liveUser[0])) return true;
            needsRefresh = true;
        }
    }
}

void UserManagement::menu(Database& db, int currentUserID) {
    mysqlpp::StoreQueryResult result;
    bool needsRefresh = true;
    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) return;
        Util::PageChoice page = Util::paginate(
            needsRefresh, result,
            { "MANAGE USERS", "Update", 6, "No users registered in the system. Press [A] to add a user.", true, true },
            Query::getAllUsers, db);
        if (page.action == Util::PAGE_CANCEL) return;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) return;
        if (page.action == Util::PAGE_ADD) {
            if (addUser(db, true, currentUserID)) needsRefresh = true;
            continue;
        }
        if (page.id <= 0 || page.rowIndex < 0) continue;
        if (page.action == Util::PAGE_DELETE) {
            if (static_cast<int>(result[page.rowIndex]["IsDeleted"]) != 0) {
                Util::showMessage("[INFO] User #" + to_string(page.id) + " is already deleted.");
                continue;
            }
            mysqlpp::StoreQueryResult userResult;
            if (Util::fetchResult(userResult, "[ERROR] User ID #" + to_string(page.id) + " does not exist.",
                                  Query::getUserDetails, db, page.id, true) &&
                deleteUserPrompt(db, currentUserID, userResult[0])) {
                needsRefresh = true;
            }
        } else if (editUser(db, page.id, currentUserID)) {
            needsRefresh = true;
        }
    }
}
