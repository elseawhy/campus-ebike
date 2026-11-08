#include "UI.h"
#include "bike/BikeManagement.h"
#include "user/UserManagement.h"
#include "rental/RentalManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <limits>



UI::UI(Database& db) 
    : db(db), loggedIn(false), currentUserID(-1), currentRole('\0'), currentUserName("") {}

string UI::getRoleDisplayName() const {
    switch (currentRole) {
        case 'S': return "Student";
        case 'N': return "Non-Student";
        case 'E': return "Staff";
        case 'A': return "Admin";
        default: return "Unknown";
    }
}

bool UI::isLoggedIn() const {
    return loggedIn;
}

void UI::logout() {
    loggedIn = false;
    currentUserID = -1;
    currentRole = '\0';
    currentUserName = "";
    Util::clearScreen();
    cout << "You have been logged out.\n\n";
}

void UI::authMenu() {
    Util::printHeader("Campus E-Bike Rental System", 50, '=');
    cout << "1. Login\n";
    cout << "2. Register\n";
    cout << "3. Exit\n";
    Util::printDivider(50, '=');

    switch (Util::getChoice()) {
        case 1:
            login();
            break;
        case 2:
            UserManagement::registerAccount(db);
            Util::clearScreen();
            break;
        case 3:
            Util::clearScreen();
            cout << "Exiting the program. Goodbye!\n";
            exit(0);
        default:
            Util::invalidChoice();
    }
}

void UI::login() {
    Util::clearScreen();
    string username, password;

    Util::printHeader("User Login", 50, '-');
    cout << "Enter Username: ";
    cin >> username;
    cout << "Enter Password: ";
    cin >> password;
    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    Util::printDivider(50, '-');

    try {
        mysqlpp::StoreQueryResult result = Query::authenticate(db, username, password);

        if (result && !result.empty()) {
            currentUserID   = result[0]["UserID"];
            currentUserName = result[0]["Name"].c_str();
            currentRole     = result[0]["Role"].c_str()[0]; // 'S', 'N', 'E', or 'A'
            loggedIn        = true;

            Util::clearScreen();
        } else {
            Util::clearScreen();
            cout << "[ERROR] Invalid username or password. Please try again.\n\n";
        }
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Database query error: " << exception.what() << "\n\n";
    }
}

void UI::mainMenu() {
    bool hasActiveRental = false;
    int activeBikeID = 0;
    try {
        mysqlpp::StoreQueryResult activeRentalResult = Query::getActiveRentalForUser(db, currentUserID);
        if (activeRentalResult && !activeRentalResult.empty()) {
            hasActiveRental = true;
            activeBikeID = static_cast<int>(activeRentalResult[0]["BikeID"]);
        }
    } catch (const mysqlpp::Exception&) {
        // Fallback silently if query fails
    }

    Util::printHeader("Campus E-Bike Rental System", 55, '=');
    cout << "Logged in as: " << currentUserName << " (" << getRoleDisplayName() << ")\n";
    Util::printDivider(55, '-');
    int optionNumber = 1;
    cout << optionNumber++ << ". Manage Profile\n";
    if (hasActiveRental) {
        cout << optionNumber++ << ". Active Rental (Bike #" << activeBikeID << ")\n";
    } else {
        cout << optionNumber++ << ". Rent a Bike\n";
    }
    if (currentRole == 'E' || currentRole == 'A') {
        cout << optionNumber++ << ". Bike Management\n";
    }
    if (currentRole == 'A') {
        cout << optionNumber++ << ". User Management\n";
    }
    cout << optionNumber++ << ". Logout\n";
    Util::printDivider(55, '=');

    int choice = Util::getChoice();
    int action = choice;
    if (currentRole != 'A' && currentRole != 'E') {
        if (choice == 3) action = 5;      // Logout
        else if (choice > 3) action = -1; // Invalid
    } else if (currentRole == 'E') {
        if (choice == 4) action = 5;      // Logout
        else if (choice > 4) action = -1; // Invalid
    }

    switch (action) {
        case 1:
            UserManagement::manageProfile(db, currentUserID, currentUserName);
            break;
        case 2: {
            RentalManagement rentalManagement(db, currentUserID, currentRole);
            if (hasActiveRental) {
                rentalManagement.activeRental();
            } else {
                rentalManagement.rentBike();
            }
            break;
        }
        case 3: {
            BikeManagement bikeManagement(db, currentUserID, currentRole);
            bikeManagement.menu();
            break;
        }
        case 4: {
            UserManagement userManagement(db, currentUserID, currentRole);
            userManagement.menu();
            break;
        }
        case 5:
            logout();
            return;
        default:
            Util::invalidChoice();
            return;
    }
    Util::clearScreen();
}
