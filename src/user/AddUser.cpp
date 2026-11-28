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

bool UserManagement::collectAndCreateUser(Database& db, char roleChar, const string& headerTitle) {
    Util::clearScreen();
    Util::printHeader(headerTitle, 55, '=');

    string name;
    if (!promptRequiredField("Enter Full Name (or 0 to cancel): ", "Full Name", name)) {
        return false;
    }

    string email;
    while (true) {
        if (!promptRequiredField("Enter Email Address (or 0 to cancel): ", "Email address", email)) {
            return false;
        }
        try {
            if (Query::emailExists(db, email)) {
                cout << "[ERROR] An account with email '" << email << "' already exists. Please choose another.\n";
                continue;
            }
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Database query error: " << exception.what() << "\n\n";
            Util::pause();
            return false;
        }
        break;
    }

    string phone;
    if (!promptRequiredField("Enter Phone Number (or 0 to cancel): ", "Phone number", phone)) {
        return false;
    }

    string username;
    while (true) {
        if (!promptRequiredField("Enter Desired Username (or 0 to cancel): ", "Username", username)) {
            return false;
        }
        try {
            if (Query::usernameExists(db, username)) {
                cout << "[ERROR] Username '" << username << "' is already taken. Please choose another.\n";
                continue;
            }
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Database query error: " << exception.what() << "\n\n";
            Util::pause();
            return false;
        }
        break;
    }

    // Password & Confirmation (Students use default password)
    string password;
    if (roleChar == 'S') {
        password = "student123";
    } else {
        while (true) {
            if (!promptRequiredField("Enter Password (or 0 to cancel): ", "Password", password, true)) {
                return false;
            }
            string confirmPassword = Util::readPassword("Confirm Password (or 0 to cancel): ");
            if (confirmPassword == "0") {
                Util::clearScreen();
                cout << "Registration cancelled.\n\n";
                return false;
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
        return false;
    }

    try {
        Query::createUser(db, name, email, username, phone, password, roleChar);
        Util::clearScreen();
        Util::printHeader("Account Created Successfully!", 55, '=');
        cout << "[SUCCESS] User '" << name << "' registered successfully!\n";
        cout << "Username:     " << username << "\n";
        cout << "Account Type: " << getRoleDisplayName(roleChar) << "\n";
        if (roleChar == 'S') {
            cout << "Default Pass: " << password << "\n";
        }
        cout << "\nCredentials are now active in the system.\n";
        Util::printDivider(55, '=');
        Util::pause();
        return true;
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Failed to create user: " << exception.what() << "\n\n";
        Util::pause();
        return false;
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
