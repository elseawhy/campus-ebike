#include "user/UserManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <limits>

using namespace std;

void UserManagement::addUser() {
    Util::clearScreen();
    Util::printHeader("Add New User Account", 55, '=');
    cout << "Select Account Role:\n";
    cout << "  [1] Student (S)\n";
    cout << "  [2] Non-Student / Public (N)\n";
    cout << "  [3] Staff (E)\n";
    cout << "  [4] Admin (A)\n";
    cout << "  [5] Cancel\n";
    int rChoice = Util::getChoice("Choice: ");

    char roleChar = '\0';
    if (rChoice == 1) roleChar = 'S';
    else if (rChoice == 2) roleChar = 'N';
    else if (rChoice == 3) roleChar = 'E';
    else if (rChoice == 4) roleChar = 'A';

    if (roleChar == '\0') {
        Util::clearScreen();
        cout << "Add User cancelled.\n\n";
        return;
    }

    Util::clearScreen();
    Util::printHeader("Add New " + getRoleDisplayName(roleChar) + " Account", 55, '-');

    string name = Util::readLine("Enter Full Name (or 0 to cancel): ");
    if (name.empty() || name == "0") {
        Util::clearScreen();
        cout << "Add User cancelled.\n\n";
        return;
    }

    string email = Util::readLine("Enter Email Address: ");
    if (email.empty()) {
        Util::clearScreen();
        cout << "[ERROR] Email address cannot be empty.\n\n";
        Util::pause();
        return;
    }

    try {
        if (Query::emailExists(db, email)) {
            Util::clearScreen();
            cout << "[ERROR] A user with email '" << email << "' already exists in the system.\n\n";
            Util::pause();
            return;
        }
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Database query error: " << exception.what() << "\n\n";
        Util::pause();
        return;
    }

    string phone = Util::readLine("Enter Phone Number: ");
    if (phone.empty()) {
        Util::clearScreen();
        cout << "[ERROR] Phone number cannot be empty.\n\n";
        Util::pause();
        return;
    }

    string username = Util::readLine("Enter Username: ");
    if (username.empty()) {
        Util::clearScreen();
        cout << "[ERROR] Username cannot be empty.\n\n";
        Util::pause();
        return;
    }

    try {
        if (Query::usernameExists(db, username)) {
            Util::clearScreen();
            cout << "[ERROR] Username '" << username << "' is already taken.\n\n";
            Util::pause();
            return;
        }
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Database query error: " << exception.what() << "\n\n";
        Util::pause();
        return;
    }

    string pass = Util::readLine("Enter Password: ");
    if (pass.empty()) {
        Util::clearScreen();
        cout << "[ERROR] Password cannot be empty.\n\n";
        Util::pause();
        return;
    }

    string confirmPass = Util::readLine("Confirm Password: ");
    if (pass != confirmPass) {
        Util::clearScreen();
        cout << "[ERROR] Passwords do not match. User creation cancelled.\n\n";
        Util::pause();
        return;
    }

    cout << "\nCreate user '" << username << "' as " << getRoleDisplayName(roleChar) << "? (y/n): ";
    char confirm;
    cin >> confirm;
    cin.ignore(numeric_limits<streamsize>::max(), '\n');

    if (confirm == 'y' || confirm == 'Y') {
        try {
            int newUserID = Query::createUser(db, name, email, username, phone, pass, roleChar);
            Util::clearScreen();
            Util::printDivider(60, '-');
            cout << "[SUCCESS] User '" << name << "' created successfully!\n";
            cout << "User ID:  #" << newUserID << "\n";
            cout << "Username: " << username << "\n";
            cout << "Role:     " << getRoleDisplayName(roleChar) << "\n";
            Util::printDivider(60, '-');
            Util::pause();
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to create user: " << exception.what() << "\n\n";
            Util::pause();
        }
    } else {
        Util::clearScreen();
        cout << "User creation cancelled.\n\n";
    }
}
