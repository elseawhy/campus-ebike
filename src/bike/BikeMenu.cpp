#include "bike/BikeManagement.h"
#include "Util.h"
#include <iostream>

using namespace std;
using namespace Util;

BikeManagement::BikeManagement(Database& db, int userID, const string& role)
    : db(db), currentUserID(userID), currentRole(role) {}

void BikeManagement::menu() {
    clearScreen();
    while (true) {
        printHeader("Bike Management", 55, '=');
        cout << "1. View & Select Bike\n";
        cout << "2. Add Bike\n";
        cout << "3. Charge Bike\n";
        cout << "4. Repair Bike\n";
        cout << "5. View & Update Model\n";
        cout << "6. Add Model\n";
        cout << "7. Return to Main Menu\n";
        printDivider(55, '=');

        switch (getChoice()) {
            case 1:
                viewSelectBike();
                clearScreen();
                break;
            case 2:
                addBike();
                clearScreen();
                break;
            case 3:
                chargeBike();
                clearScreen();
                break;
            case 4:
                repairBike();
                clearScreen();
                break;
            case 5:
                viewModel();
                clearScreen();
                break;
            case 6:
                addModel();
                clearScreen();
                break;
            case 7:
                clearScreen();
                return;
            default:
                invalidChoice();
        }
    }
}

string BikeManagement::getStateDisplayName(const string& state) const {
    if (state == "A") return "Available";
    if (state == "I") return "In Use";
    if (state == "L") return "Low Battery";
    if (state == "C") return "Charging";
    if (state == "D") return "Damaged";
    if (state == "R") return "Under Repair";
    return state;
}
