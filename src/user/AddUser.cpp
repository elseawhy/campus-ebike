#include "user/UserManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

bool UserManagement::collectAndCreateUser(Database& db, char roleChar, const string& headerTitle) {
    Util::clearScreen();
    Util::printHeader(headerTitle, 55, '=');

    // 1. Full Name
    string name;
    while (true) {
        name = Util::readLine("Enter Full Name (or 0 to cancel): ");
        if (name == "0") {
            Util::clearScreen();
            cout << "Registration cancelled.\n\n";
            return false;
        }
        if (name.empty()) {
            cout << "[ERROR] Full Name cannot be empty. Please try again.\n";
            continue;
        }
        break;
    }

    // 2. Email Address
    string email;
    while (true) {
        email = Util::readLine("Enter Email Address (or 0 to cancel): ");
        if (email == "0") {
            Util::clearScreen();
            cout << "Registration cancelled.\n\n";
            return false;
        }
        if (email.empty()) {
            cout << "[ERROR] Email address cannot be empty. Please try again.\n";
            continue;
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

    // 3. Phone Number
    string phone;
    while (true) {
        phone = Util::readLine("Enter Phone Number (or 0 to cancel): ");
        if (phone == "0") {
            Util::clearScreen();
            cout << "Registration cancelled.\n\n";
            return false;
        }
        if (phone.empty()) {
            cout << "[ERROR] Phone number cannot be empty. Please try again.\n";
            continue;
        }
        break;
    }

    // 4. Username
    string username;
    while (true) {
        username = Util::readLine("Enter Desired Username (or 0 to cancel): ");
        if (username == "0") {
            Util::clearScreen();
            cout << "Registration cancelled.\n\n";
            return false;
        }
        if (username.empty()) {
            cout << "[ERROR] Username cannot be empty. Please try again.\n";
            continue;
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

    // 5. Password & Confirmation (Students use default password)
    string password;
    if (roleChar == 'S') {
        password = "student123";
    } else {
        while (true) {
            password = Util::readLine("Enter Password (or 0 to cancel): ");
            if (password == "0") {
                Util::clearScreen();
                cout << "Registration cancelled.\n\n";
                return false;
            }
            if (password.empty()) {
                cout << "[ERROR] Password cannot be empty. Please try again.\n";
                continue;
            }

            string confirmPassword = Util::readLine("Confirm Password (or 0 to cancel): ");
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
        int newUserID = Query::createUser(db, name, email, username, phone, password, roleChar);
        Util::clearScreen();
        Util::printHeader("Account Created Successfully!", 55, '=');
        cout << "[SUCCESS] User '" << name << "' registered successfully!\n";
        cout << "User ID:      #" << newUserID << "\n";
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
        "Non-Student / Public (N)",
        "Staff (E)",
        "Admin (A)",
        "Cancel"
    };

    int roleChoice = Util::selectMenu("Add New User Account", options, 55, "Select Account Role:\n");
    char roleChar = (roleChoice == 1) ? 'S' : (roleChoice == 2) ? 'N' : (roleChoice == 3) ? 'E' : (roleChoice == 4) ? 'A' : '\0';

    if (roleChar == '\0') {
        return;
    }

    collectAndCreateUser(db, roleChar, "Add New " + getRoleDisplayName(roleChar) + " Account");
}
