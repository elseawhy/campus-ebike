#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;

BikeManagement::BikeManagement(Database& db, int userID, char role)
    : db(db), currentUserID(userID), currentRole(role) {}

void BikeManagement::menu() {
    Util::clearScreen();
    while (true) {
        BikeDashboardStats stats = Query::getBikeDashboardStats(db);

        auto formatCount = [](const string& label, int count) {
            return "- " + label + ": " + to_string(count) + (count == 1 ? " bike" : " bikes");
        };

        Util::printHeader("Bike Management", 75, '=');
        cout << " Total Inventory: " << stats.totalBikes << " Bikes across "
             << stats.totalLocations << " Locations (" << stats.totalCapacity << " Docking Slots)\n";
        Util::printDivider(75, '-');
        cout << "  " << left << setw(26) << "[READY TO RIDE]"
             << setw(26) << "[BATTERY & POWER]"
             << setw(20) << "[MAINTENANCE]" << "\n";
        cout << "  " << left << setw(26) << formatCount("Available", stats.availableCount)
             << setw(26) << formatCount("Low Battery", stats.lowBatteryCount)
             << setw(20) << formatCount("Damaged", stats.damagedCount) << "\n";
        cout << "  " << left << setw(26) << formatCount("In Use", stats.inUseCount)
             << setw(26) << formatCount("Charging", stats.chargingCount)
             << setw(20) << formatCount("Under Repair", stats.repairCount) << "\n";
        Util::printDivider(75, '-');

        bool hasActiveRepair = false;
        int activeBikeID = 0;
        try {
            mysqlpp::StoreQueryResult activeRepairResult = Query::getActiveRepairForStaff(db, currentUserID);
            if (activeRepairResult && !activeRepairResult.empty()) {
                hasActiveRepair = true;
                activeBikeID = static_cast<int>(activeRepairResult[0]["BikeID"]);
            }
        } catch (const mysqlpp::Exception&) {
            // Silently fallback if query fails
        }

        if (hasActiveRepair) {
            cout << " Notice: You have an ongoing repair ticket for Bike #" << activeBikeID << "!\n";
        } else if (stats.lowBatteryCount > 0 && stats.damagedCount > 0) {
            cout << " Notice: " << stats.lowBatteryCount << " bike(s) need charging | "
                 << stats.damagedCount << " damaged bike(s) awaiting repair!\n";
        } else if (stats.lowBatteryCount > 0) {
            cout << " Notice: " << stats.lowBatteryCount << " bike(s) need charging!\n";
        } else if (stats.damagedCount > 0) {
            cout << " Notice: " << stats.damagedCount << " damaged bike(s) awaiting repair!\n";
        } else if (stats.totalBikes == 0) {
            cout << " Notice: No bikes currently in the system. Use option 2 to add bikes.\n";
        } else {
            cout << " Notice: All bikes are charged and operational.\n";
        }
        Util::printDivider(75, '=');

        int optionNumber = 1;
        cout << optionNumber++ << ". View & Select Bike\n";
        cout << optionNumber++ << ". Add Bike\n";
        cout << optionNumber++ << ". Charge Bike\n";
        if (hasActiveRepair) {
            cout << optionNumber++ << ". Active Repair (Bike #" << activeBikeID << ")\n";
        } else {
            cout << optionNumber++ << ". Repair Bike\n";
        }
        if (currentRole == 'A') {
            cout << optionNumber++ << ". View & Update Model\n";
            cout << optionNumber++ << ". Add Model\n";
            cout << optionNumber++ << ". View & Update Location\n";
            cout << optionNumber++ << ". Add Location\n";
        } else {
            cout << optionNumber++ << ". View Bike Models\n";
            cout << optionNumber++ << ". View Locations\n";
        }
        cout << optionNumber++ << ". Return to Main Menu\n";
        Util::printDivider(75, '=');

        int choice = Util::getChoice();
        int action = choice;
        if (currentRole != 'A') {
            if (choice == 6) action = 7;
            else if (choice == 7) action = 9;
            else if (choice > 7) action = -1;
        }

        switch (action) {
            case 1:
                viewSelectBike();
                Util::clearScreen();
                break;
            case 2:
                addBike();
                Util::clearScreen();
                break;
            case 3:
                chargeBike();
                Util::clearScreen();
                break;
            case 4:
                repairBike();
                Util::clearScreen();
                break;
            case 5:
                viewModel();
                Util::clearScreen();
                break;
            case 6:
                addModel();
                Util::clearScreen();
                break;
            case 7:
                viewLocation();
                Util::clearScreen();
                break;
            case 8:
                addLocation();
                Util::clearScreen();
                break;
            case 9:
                Util::clearScreen();
                return;
            default:
                Util::invalidChoice();
        }
    }
}

string BikeManagement::getStateDisplayName(char state) const {
    switch (state) {
        case 'A': return "Available";
        case 'I': return "In Use";
        case 'L': return "Low Battery";
        case 'C': return "Charging";
        case 'D': return "Damaged";
        case 'R': return "Under Repair";
        default:  return string(1, state);
    }
}
