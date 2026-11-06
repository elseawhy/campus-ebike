#include "UI.h"
#include <iostream>
#include <limits>

UI::UI() {
    loggedIn = false;
    currentRole = "student";
    currentUserName = "Muhammad Amirul";
}

int UI::getChoice() {
    int choice;
    cout << "Enter your choice: ";
    if (!(cin >> choice)) {
        if (cin.eof()) exit(0);
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        return -1;
    }
    return choice;
}

void UI::clearScreen() {
    #ifdef _WIN32
        system("cls");
    #else
        system("clear");
    #endif
}

bool UI::isLoggedIn() const {
    return loggedIn;
}

void UI::invalidChoice() {
    clearScreen();
    cout << "Invalid choice. Please try again.\n\n";
}

void UI::logout() {
    loggedIn = false;
    clearScreen();
    cout << "You have been logged out.\n\n";
}

void UI::authMenu() {
    cout << "-------Campus E-Bike Rental System-------\n";
    cout << "1. Login\n";
    cout << "2. Register\n";
    cout << "3. Exit\n";
    cout << "-----------------------------------------\n";

    switch (getChoice()) {
        case 1:
            login();
            break;
        case 2:
            clearScreen();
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
    cout << "-----------------User Login-----------------\n";
    cout << "Select a role to test the menu:\n";
    cout << "1. Student\n";
    cout << "2. Non-Student (Public)\n";
    cout << "3. Staff\n";
    cout << "4. Admin\n";
    cout << "--------------------------------------------\n";

    switch (getChoice()) {
        case 1:
            currentRole = "student";
            currentUserName = "Muhammad Amirul (Student)";
            loggedIn = true;
            break;
        case 2:
            currentRole = "non-student";
            currentUserName = "John Visitor (Public)";
            loggedIn = true;
            break;
        case 3:
            currentRole = "staff";
            currentUserName = "Ahmad Workshop Staff";
            loggedIn = true;
            break;
        case 4:
            currentRole = "admin";
            currentUserName = "System Administrator";
            loggedIn = true;
            break;
        default:
            invalidChoice();
            return;
    }
    clearScreen();
}

void UI::mainMenu() {
    cout << "-------Campus E-Bike Rental System-------\n";
    cout << "Logged in as: " << currentUserName << " (" << currentRole << ")\n";
    cout << "-----------------------------------------\n";
    cout << "1. Manage Profile\n";
    cout << "2. Rent a Bike\n";
    cout << "3. Active Rental\n";

    if (currentRole == "staff") {
        cout << "4. Bike Management\n";
        cout << "5. Logout\n";
    } else if (currentRole == "admin") {
        cout << "4. Bike Management\n";
        cout << "5. System Management\n";
        cout << "6. Logout\n";
    } else {
        cout << "4. Logout\n";
    }
    cout << "-----------------------------------------\n";

    switch (getChoice()) {
        case 1:
        case 2:
        case 3:
            clearScreen();
            break;
        case 4:
            if (currentRole == "staff" || currentRole == "admin") bikeManagement();
            else logout();
            break;
        case 5:
            if (currentRole == "admin") clearScreen();
            else if (currentRole == "staff") logout();
            else invalidChoice();
            break;
        case 6:
            if (currentRole == "admin") logout();
            else invalidChoice();
            break;
        default:
            invalidChoice();
    }
}

void UI::bikeManagement() {
    clearScreen();
    while (true) {
        cout << "--------------------Bike Management--------------------\n";
        cout << "1. Add Bike\n";
        cout << "2. Charge Bike\n";
        cout << "3. Repair Bike\n";
        cout << "4. Update Bike\n";
        if (currentRole == "staff") {
            cout << "5. Return to Main Menu\n";
        } else {
            cout << "5. Delete Bike\n";
            cout << "6. Return to Main Menu\n";
        }
        cout << "-------------------------------------------------------\n";

        switch (getChoice()) {
            case 1:
            case 2:
            case 3:
            case 4:
                clearScreen();
                break;
            case 5:
                clearScreen();
                if (currentRole == "staff") return;
                break; // For admin, Delete Bike does nothing
            case 6:
                clearScreen();
                if (currentRole == "admin") return;
                invalidChoice();
                break;
            default:
                invalidChoice();
        }
    }
}
