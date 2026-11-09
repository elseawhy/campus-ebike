#include "user/UserManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <limits>

using namespace std;

bool UserManagement::collectAndCreateUser(Database& db, char roleChar, const string& headerTitle) {
    Util::clearScreen();
    Util::printHeader(headerTitle, 55, '=');

    string name = Util::readLine("Enter Full Name (or 0 to cancel): ");
    if (name.empty() || name == "0") {
        Util::clearScreen();
        cout << "Registration cancelled.\n\n";
        return false;
    }

    string email = Util::readLine("Enter Email Address: ");
    if (email.empty()) {
        Util::clearScreen();
        cout << "[ERROR] Email address cannot be empty.\n\n";
        Util::pause();
        return false;
    }

    try {
        if (Query::emailExists(db, email)) {
            Util::clearScreen();
            cout << "[ERROR] An account with email '" << email << "' already exists.\n\n";
            Util::pause();
            return false;
        }
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Database query error: " << exception.what() << "\n\n";
        Util::pause();
        return false;
    }

    string phone = Util::readLine("Enter Phone Number: ");
    if (phone.empty()) {
        Util::clearScreen();
        cout << "[ERROR] Phone number cannot be empty.\n\n";
        Util::pause();
        return false;
    }

    string username = Util::readLine("Enter Desired Username: ");
    if (username.empty()) {
        Util::clearScreen();
        cout << "[ERROR] Username cannot be empty.\n\n";
        Util::pause();
        return false;
    }

    try {
        if (Query::usernameExists(db, username)) {
            Util::clearScreen();
            cout << "[ERROR] Username '" << username << "' is already taken. Please choose another.\n\n";
            Util::pause();
            return false;
        }
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Database query error: " << exception.what() << "\n\n";
        Util::pause();
        return false;
    }

    string password = Util::readLine("Enter Password: ");
    if (password.empty()) {
        Util::clearScreen();
        cout << "[ERROR] Password cannot be empty.\n\n";
        Util::pause();
        return false;
    }

    string confirmPassword = Util::readLine("Confirm Password: ");
    if (password != confirmPassword) {
        Util::clearScreen();
        cout << "[ERROR] Passwords do not match. Registration cancelled.\n\n";
        Util::pause();
        return false;
    }

    cout << "\nConfirm registration for username '" << username << "' (" << getRoleDisplayName(roleChar) << ")? (y/n): ";
    char confirm;
    cin >> confirm;
    cin.ignore(numeric_limits<streamsize>::max(), '\n');

    if (confirm != 'y' && confirm != 'Y') {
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
        cout << "Account Type: " << getRoleDisplayName(roleChar) << "\n\n";
        cout << "Credentials are now active in the system.\n";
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
    Util::clearScreen();
    Util::printHeader("Add New User Account", 55, '=');
    cout << "Select Account Role:\n";
    cout << "  [1] Student (S)\n";
    cout << "  [2] Non-Student / Public (N)\n";
    cout << "  [3] Staff (E)\n";
    cout << "  [4] Admin (A)\n";
    cout << "  [5] Cancel\n";
    int roleChoice = Util::getChoice("Choice: ");

    char roleChar = (roleChoice == 1) ? 'S' : (roleChoice == 2) ? 'N' : (roleChoice == 3) ? 'E' : (roleChoice == 4) ? 'A' : '\0';

    if (roleChar == '\0') {
        Util::clearScreen();
        cout << "Add User cancelled.\n\n";
        return;
    }

    collectAndCreateUser(db, roleChar, "Add New " + getRoleDisplayName(roleChar) + " Account");
}
