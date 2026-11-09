#include "UI.h"
#include "Settings.h"
#include "bike/BikeManagement.h"
#include "user/UserManagement.h"
#include "rental/RentalManagement.h"
#include "Report.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>

UI::UI(Database& db) 
    : db(db), loggedIn(false), currentUserID(-1), currentRole('\0'), currentUserName("") {}

string UI::getRoleDisplayName() const {
    return UserManagement::getRoleDisplayName(currentRole);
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

    switch (Util::getInput()) {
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
    Util::printHeader("User Login", 50, '-');

    string username = Util::readLine("Enter Username (or 0 to cancel): ");
    if (username.empty() || username == "0") {
        Util::clearScreen();
        return;
    }

    string password = Util::readLine("Enter Password (or 0 to cancel): ");
    if (password == "0") {
        Util::clearScreen();
        return;
    }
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
            Util::pause();
        }
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Database query error: " << exception.what() << "\n\n";
        Util::pause();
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
    cout << optionNumber++ << ". Rental History\n";
    if (currentRole == 'E' || currentRole == 'A') {
        cout << optionNumber++ << ". Bike Management\n";
    }
    if (currentRole == 'A') {
        cout << optionNumber++ << ". User Management\n";
        cout << optionNumber++ << ". Analytics & Reports\n";
        cout << optionNumber++ << ". System Settings\n";
    }
    cout << optionNumber++ << ". Logout\n";
    Util::printDivider(55, '=');

    int action = Util::getInput();
    if (currentRole != 'A' && currentRole != 'E') {
        if (action == 4) action = 8;      // Logout
        else if (action > 4) action = -1; // Invalid
    } else if (currentRole == 'E') {
        if (action == 5) action = 8;      // Logout
        else if (action > 5) action = -1; // Invalid
    } else if (currentRole == 'A') {
        if (action > 8) action = -1;      // Invalid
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
        case 3:
            Util::clearScreen();
            Util::printHeader("Rental History", 55, '=');
            cout << "\n[INFO] Rental History feature is under development.\n\n";
            Util::pause();
            break;
        case 4: {
            BikeManagement bikeManagement(db, currentUserID, currentRole);
            bikeManagement.menu();
            break;
        }
        case 5: {
            UserManagement userManagement(db, currentUserID);
            userManagement.menu();
            break;
        }
        case 6:
            Report::viewDashboard(db);
            break;
        case 7:
            Settings::manageSettings();
            break;
        case 8:
            logout();
            return;
        default:
            Util::invalidChoice();
            return;
    }
    Util::clearScreen();
}
