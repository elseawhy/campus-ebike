#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"

using namespace std;

BikeManagement::BikeManagement(Database& db, int userID, char role)
    : db(db), currentUserID(userID), currentRole(role) {}

static string formatCell(const string& label, int count, int width = 26) {
    return Util::padRight("- " + label + ": " + to_string(count) + (count == 1 ? " bike" : " bikes"), width);
}

void BikeManagement::menu() {
    while (true) {
        BikeDashboardStats stats = Query::getBikeDashboardStats(db);

        string info = " Total Inventory: " + to_string(stats.totalBikes) + " Bikes across "
                    + to_string(stats.totalLocations) + " Locations (" + to_string(stats.totalCapacity) + " Docking Slots)\n"
                    + string(75, '-') + "\n"
                    + "  [READY TO RIDE]           [BIKE HEALTH]             [MAINTENANCE]\n"
                    + "  " + formatCell("Available", stats.availableCount)
                    + formatCell("Low Battery", stats.lowBatteryCount)
                    + formatCell("Damaged", stats.damagedCount, 20) + "\n"
                    + "  " + formatCell("In Use", stats.inUseCount)
                    + formatCell("Charging", stats.chargingCount)
                    + formatCell("Under Repair", stats.repairCount, 20) + "\n"
                    + string(54, ' ') + formatCell("Stolen", stats.stolenCount, 20) + "\n";

        bool hasActiveRepair = false;
        int activeBikeID = 0;
        try {
            mysqlpp::StoreQueryResult activeRepair = Query::getActiveRepairForStaff(db, currentUserID);
            if (!activeRepair.empty()) {
                hasActiveRepair = true;
                activeBikeID = static_cast<int>(activeRepair[0]["BikeID"]);
            }
        } catch (const mysqlpp::Exception&) {}

        if (hasActiveRepair) {
            info += string(75, '-') + "\n Notice: You have an ongoing repair ticket for Bike #" + to_string(activeBikeID) + "!\n";
        } else if (stats.totalBikes == 0) {
            info += string(75, '-') + "\n Notice: No bikes currently in the system. Select 'Add Bike' below to add bikes.\n";
        }

        string repairLabel = hasActiveRepair ? ("Active Repair (Bike #" + to_string(activeBikeID) + ")") : "Repair Bike";
        int action = 0;
        if (currentRole == 'A') {
            const string options[] = {
                "View & Select Bike", "Charge Bike", repairLabel, "Add Bike", "View Deleted Bike", "View Stolen Bike",
                "View & Update Model", "Add Model", "View & Update Location", "Add Location", "Return to Main Menu"
            };
            action = Util::selectMenu("Bike Management", options, 75, info);
        } else {
            const string options[] = {
                "View & Select Bike", "Charge Bike", repairLabel, "Add Bike", "View Stolen Bike",
                "View Bike Models", "View Locations", "Return to Main Menu"
            };
            const int staffActions[] = {0, 1, 2, 3, 4, 6, 7, 9, 11};
            action = staffActions[Util::selectMenu("Bike Management", options, 75, info)];
        }

        switch (action) {
            case 1: viewSelectBike(); break;
            case 2: chargeBike(); break;
            case 3: repairBike(); break;
            case 4: addBike(); break;
            case 5: viewDeletedBike(); break;
            case 6: viewStolenBike(); break;
            case 7: viewModel(); break;
            case 8: addModel(); break;
            case 9: viewLocation(); break;
            case 10: addLocation(); break;
            case 11: return;
        }
    }
}

string BikeManagement::getStateDisplayName(char state) {
    switch (state) {
        case 'A': return "Available";
        case 'I': return "In Use";
        case 'L': return "Low Battery";
        case 'C': return "Charging";
        case 'D': return "Damaged";
        case 'R': return "Under Repair";
        case 'S': return "Stolen";
        case 'X': return "Disposed";
        default:  return string(1, state);
    }
}
