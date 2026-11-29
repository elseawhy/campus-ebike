#include "user/UserManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

static bool promptRequiredField(const string& prompt, const string& fieldLabel, string& outValue, bool isPassword = false) {
    while (true) {
        outValue = isPassword ? Util::readPassword(prompt) : Util::readLine(prompt);
        if (outValue == "0") {
            Util::clearScreen();
            cout << "Registration cancelled.\n\n";
            return false;
        }
        if (outValue.empty()) {
            cout << "[ERROR] " << fieldLabel << " cannot be empty. Please try again.\n";
            continue;
        }
        return true;
    }
}

static bool promptUniqueField(Database& db,
                              const string& prompt,
                              const string& fieldLabel,
                              bool checkEmail,
                              string& outValue) {
    while (promptRequiredField(prompt, fieldLabel, outValue)) {
        try {
            if (checkEmail ? Query::emailExists(db, outValue) : Query::usernameExists(db, outValue)) {
                cout << "[ERROR] " << fieldLabel << " '" << outValue << "' is already in use. Please choose another.\n";
                continue;
            }
            return true;
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Database query error: " << exception.what() << "\n\n";
            Util::pause();
            return false;
        }
    }
    return false;
}

void UserManagement::collectAndCreateUser(Database& db, char roleChar, const string& headerTitle) {
    Util::clearScreen();
    Util::printHeader(headerTitle, 55, '=');

    string name;
    string email;
    string phone;
    string username;
    if (!promptRequiredField("Enter Full Name (or 0 to cancel): ", "Full Name", name) ||
        !promptUniqueField(db, "Enter Email Address (or 0 to cancel): ", "Email address", true, email) ||
        !promptRequiredField("Enter Phone Number (or 0 to cancel): ", "Phone number", phone) ||
        !promptUniqueField(db, "Enter Desired Username (or 0 to cancel): ", "Username", false, username)) {
        return;
    }

    // Password & Confirmation (Students use default password)
    string password = "student123";
    if (roleChar != 'S') {
        while (true) {
            if (!promptRequiredField("Enter Password (or 0 to cancel): ", "Password", password, true)) {
                return;
            }
            string confirmPassword = Util::readPassword("Confirm Password (or 0 to cancel): ");
            if (confirmPassword == "0") {
                Util::clearScreen();
                cout << "Registration cancelled.\n\n";
                return;
            }
            if (password != confirmPassword) {
                cout << "[ERROR] Passwords do not match. Please re-enter your password.\n";
                continue;
            }
            break;
        }
    }

    if (!Util::confirm("\nConfirm registration for username '" + username + "' (" + getRoleDisplayName(roleChar) + ")? (y/n): ")) {
        Util::clearScreen();
        cout << "Registration cancelled.\n\n";
        return;
    }

    try {
        Query::createUser(db, name, email, username, phone, password, roleChar);
        Util::clearScreen();
        Util::printHeader("Account Created Successfully!", 55, '=');
        cout << "[SUCCESS] User '" << name << "' registered successfully!\n"
             << "Username:     " << username << "\n"
             << "Account Type: " << getRoleDisplayName(roleChar) << "\n";
        if (roleChar == 'S') {
            cout << "Default Pass: " << password << "\n";
        }
        cout << "\nCredentials are now active in the system.\n";
        Util::printDivider(55, '=');
        Util::pause();
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Failed to create user: " << exception.what() << "\n\n";
        Util::pause();
    }
}

void UserManagement::addUser() {
    const string options[] = {
        "Student (S)",
        "Non-Student (N)",
        "Staff (E)",
        "Admin (A)",
        "Cancel"
    };

    int roleChoice = Util::selectMenu("Add New User Account", options, 55, "Select Account Role:\n");
    char roleChar = (roleChoice >= 1 && roleChoice <= 4) ? "SNEA"[roleChoice - 1] : '\0';

    if (roleChar == '\0') {
        return;
    }

    collectAndCreateUser(db, roleChar, "Add New " + getRoleDisplayName(roleChar) + " Account");
}

void UserManagement::registerAccount(Database& db) {
    collectAndCreateUser(db, 'N', "New Account Registration");
}
