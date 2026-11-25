#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"

using namespace std;

BikeManagement::BikeManagement(Database& db, int userID, char role)
    : db(db), currentUserID(userID), currentRole(role) {}

void BikeManagement::menu() {
    while (true) {
        BikeDashboardStats stats = Query::getBikeDashboardStats(db);

        auto formatCount = [](const string& label, int count) {
            return "- " + label + ": " + to_string(count) + (count == 1 ? " bike" : " bikes");
        };

        auto pad = [](string text, int width) {
            if (static_cast<int>(text.length()) < width) {
                text += string(width - text.length(), ' ');
            }
            return text;
        };

        string info = " Total Inventory: " + to_string(stats.totalBikes) + " Bikes across "
                    + to_string(stats.totalLocations) + " Locations (" + to_string(stats.totalCapacity) + " Docking Slots)\n"
                    + string(75, '-') + "\n"
                    + "  " + pad("[READY TO RIDE]", 26) + pad("[BATTERY & POWER]", 26) + pad("[MAINTENANCE]", 20) + "\n"
                    + "  " + pad(formatCount("Available", stats.availableCount), 26)
                    + pad(formatCount("Low Battery", stats.lowBatteryCount), 26)
                    + pad(formatCount("Damaged", stats.damagedCount), 20) + "\n"
                    + "  " + pad(formatCount("In Use", stats.inUseCount), 26)
                    + pad(formatCount("Charging", stats.chargingCount), 26)
                    + pad(formatCount("Under Repair", stats.repairCount), 20) + "\n"
                    + string(75, '-') + "\n";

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
            info += " Notice: You have an ongoing repair ticket for Bike #" + to_string(activeBikeID) + "!\n";
        } else if (stats.lowBatteryCount > 0 && stats.damagedCount > 0) {
            info += " Notice: " + to_string(stats.lowBatteryCount) + " bike(s) need charging | "
                 + to_string(stats.damagedCount) + " damaged bike(s) awaiting repair!\n";
        } else if (stats.lowBatteryCount > 0) {
            info += " Notice: " + to_string(stats.lowBatteryCount) + " bike(s) need charging!\n";
        } else if (stats.damagedCount > 0) {
            info += " Notice: " + to_string(stats.damagedCount) + " damaged bike(s) awaiting repair!\n";
        } else if (stats.totalBikes == 0) {
            info += " Notice: No bikes currently in the system. Select 'Add Bike' below to add bikes.\n";
        } else {
            info += " Notice: All bikes are charged and operational.\n";
        }

        int action = 0;
        if (currentRole == 'A') {
            const string options[] = {
                "View & Select Bike",
                "Charge Bike",
                hasActiveRepair ? ("Active Repair (Bike #" + to_string(activeBikeID) + ")") : "Repair Bike",
                "Add Bike",
                "View Deleted Bike",
                "View & Update Model",
                "Add Model",
                "View & Update Location",
                "Add Location",
                "Return to Main Menu"
            };
            action = Util::selectMenu("Bike Management", options, 75, info);
        } else {
            const string options[] = {
                "View & Select Bike",
                "Charge Bike",
                hasActiveRepair ? ("Active Repair (Bike #" + to_string(activeBikeID) + ")") : "Repair Bike",
                "Add Bike",
                "View Bike Models",
                "View Locations",
                "Return to Main Menu"
            };
            action = Util::selectMenu("Bike Management", options, 75, info);
            if (action == 5) action = 6;
            else if (action == 6) action = 8;
            else if (action == 7) action = 10;
        }

        switch (action) {
            case 1:
                viewSelectBike();
                break;
            case 2:
                chargeBike();
                break;
            case 3:
                repairBike();
                break;
            case 4:
                addBike();
                break;
            case 5:
                viewDeletedBike();
                break;
            case 6:
                viewModel();
                break;
            case 7:
                addModel();
                break;
            case 8:
                viewLocation();
                break;
            case 9:
                addLocation();
                break;
            case 10:
                return;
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
        case 'X': return "Disposed";
        default:  return string(1, state);
    }
}
