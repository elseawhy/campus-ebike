#include "UI.h"
#include "bike/BikeManagement.h"
#include "Util.h"
#include <iostream>

using namespace Util;

UI::UI(Database& db) 
    : db(db), loggedIn(false), currentUserID(-1), currentRole(""), currentUserName("") {}

string UI::getRoleDisplayName() const {
    if (currentRole == "S") return "Student";
    if (currentRole == "N") return "Non-Student";
    if (currentRole == "E") return "Staff";
    if (currentRole == "A") return "Admin";
    return "Unknown";
}

bool UI::isLoggedIn() const {
    return loggedIn;
}

void UI::logout() {
    loggedIn = false;
    currentUserID = -1;
    currentRole = "";
    currentUserName = "";
    clearScreen();
    cout << "You have been logged out.\n\n";
}

void UI::authMenu() {
    printHeader("Campus E-Bike Rental System", 50, '=');
    cout << "1. Login\n";
    cout << "2. Register\n";
    cout << "3. Exit\n";
    printDivider(50, '=');

    switch (getChoice()) {
        case 1:
            login();
            break;
        case 2:
            registerAccount();
            break;
        case 3:
            clearScreen();
            cout << "Exiting the program. Goodbye!\n";
            exit(0);
        default:
            invalidChoice();
    }
}

void UI::login() {
    clearScreen();
    string username, password;

    printHeader("User Login", 50, '-');
    cout << "Enter Username: ";
    cin >> username;
    cout << "Enter Password: ";
    cin >> password;
    printDivider(50, '-');

    try {
        mysqlpp::Query query = db.getConnection().query();
        query << "SELECT UserID, Name, Username, Role "
              << "FROM USER "
              << "WHERE Username = " << mysqlpp::quote << username
              << "  AND Password = " << mysqlpp::quote << password << ";";

        mysqlpp::StoreQueryResult result = query.store();

        if (result && !result.empty()) {
            currentUserID   = result[0]["UserID"];
            currentUserName = result[0]["Name"].c_str();
            currentRole     = result[0]["Role"].c_str(); // 'S', 'N', 'E', or 'A'
            loggedIn        = true;

            clearScreen();
        } else {
            clearScreen();
            cout << "[ERROR] Invalid username or password. Please try again.\n\n";
        }
    } catch (const mysqlpp::Exception& ex) {
        cerr << "[ERROR] Database query error: " << ex.what() << "\n\n";
    }
}

void UI::registerAccount() {
    clearScreen();
    cout << "[Feature: User Registration - in progress]\n\n";
}

void UI::mainMenu() {
    printHeader("Campus E-Bike Rental System", 55, '=');
    cout << "Logged in as: " << currentUserName << " (" << getRoleDisplayName() << ")\n";
    printDivider(55, '-');
    cout << "1. Manage Profile\n";
    cout << "2. Rent a Bike\n";
    cout << "3. Active Rental\n";

    if (currentRole == "E") {
        cout << "4. Bike Management\n";
        cout << "5. Logout\n";
    } else if (currentRole == "A") {
        cout << "4. Bike Management\n";
        cout << "5. System Management\n";
        cout << "6. Logout\n";
    } else {
        cout << "4. Logout\n";
    }
    printDivider(55, '=');

    switch (getChoice()) {
        case 1:
        case 2:
        case 3:
            clearScreen();
            break;
        case 4:
            if (currentRole == "E" || currentRole == "A") {
                bikeManagement();
                clearScreen();
            } else {
                logout();
            }
            break;
        case 5:
            if (currentRole == "A") {
                systemManagement();
                clearScreen();
            } else if (currentRole == "E") {
                logout();
            } else {
                invalidChoice();
            }
            break;
        case 6:
            if (currentRole == "A") logout();
            else invalidChoice();
            break;
        default:
            invalidChoice();
    }
}

void UI::bikeManagement() {
    BikeManagement bm(db, currentUserID, currentRole);
    bm.menu();
}

void UI::systemManagement() {
    clearScreen();
    while (true) {
        printHeader("System Management", 55, '=');
        cout << "1. Add User\n";
        cout << "2. Update User\n";
        cout << "3. Delete User\n";
        cout << "4. Executive Report\n";
        cout << "5. Return to Main Menu\n";
        printDivider(55, '=');

        switch (getChoice()) {
            case 1:
            case 2:
            case 3:
            case 4:
                clearScreen();
                break;
            case 5:
                clearScreen();
                return;
            default:
                invalidChoice();
        }
    }
}
