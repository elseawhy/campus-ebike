#include "user/UserManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <limits>

using namespace std;

void UserManagement::registerAccount(Database& db) {
    Util::clearScreen();
    Util::printHeader("New Account Registration", 55, '=');
    cout << "Select Account Type:\n";
    cout << "  [1] Student (S) - Special Campus Rate\n";
    cout << "  [2] Non-Student / Public (N) - Standard Rate\n";
    cout << "  [3] Cancel\n";
    int rChoice = Util::getChoice("Choice: ");

    char roleChar = '\0';
    if (rChoice == 1) roleChar = 'S';
    else if (rChoice == 2) roleChar = 'N';

    if (roleChar == '\0') {
        Util::clearScreen();
        cout << "Registration cancelled.\n\n";
        return;
    }

    Util::clearScreen();
    Util::printHeader(getRoleDisplayName(roleChar) + " Registration", 55, '-');

    string name = Util::readLine("Enter Full Name (or 0 to cancel): ");
    if (name.empty() || name == "0") {
        Util::clearScreen();
        cout << "Registration cancelled.\n\n";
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
            cout << "[ERROR] An account with email '" << email << "' already exists.\n\n";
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

    string username = Util::readLine("Enter Desired Username: ");
    if (username.empty()) {
        Util::clearScreen();
        cout << "[ERROR] Username cannot be empty.\n\n";
        Util::pause();
        return;
    }

    try {
        if (Query::usernameExists(db, username)) {
            Util::clearScreen();
            cout << "[ERROR] Username '" << username << "' is already taken. Please choose another.\n\n";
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
        cout << "[ERROR] Passwords do not match. Registration cancelled.\n\n";
        Util::pause();
        return;
    }

    cout << "\nConfirm registration for username '" << username << "'? (y/n): ";
    char confirm;
    cin >> confirm;
    cin.ignore(numeric_limits<streamsize>::max(), '\n');

    if (confirm == 'y' || confirm == 'Y') {
        try {
            int newUserID = Query::createUser(db, name, email, username, phone, pass, roleChar);
            Util::clearScreen();
            Util::printHeader("Registration Successful!", 55, '=');
            cout << "Welcome to Campus E-Bike Rental, " << name << "!\n";
            cout << "Your Account ID: #" << newUserID << "\n";
            cout << "Username:        " << username << "\n";
            cout << "Account Type:    " << getRoleDisplayName(roleChar) << "\n\n";
            cout << "You may now log in with your credentials.\n";
            Util::printDivider(55, '=');
            Util::pause();
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to register account: " << exception.what() << "\n\n";
            Util::pause();
        }
    } else {
        Util::clearScreen();
        cout << "Registration cancelled.\n\n";
    }
}
