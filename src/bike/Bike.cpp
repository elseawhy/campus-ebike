#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

static string formatFleetCell(const string& label, int count, int width = 26) {
    return Util::padRight("- " + label + ": " + to_string(count) + (count == 1 ? " bike" : " bikes"), width);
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

static bool showBlockedBikeState(int bikeID, char state) {
    if (state != 'I' && state != 'R') return false;
    Util::showMessage("[ERROR] Bike #" + to_string(bikeID) + " is currently "
        + (state == 'I' ? "In Use ('I').\nPlease end or mark it stolen from Rental Management first."
                        : "Under Repair ('R').\nPlease complete the active repair ticket first."));
    return true;
}

static bool disposeBikePrompt(Database& db, int bikeID) {
    string reason = Util::promptReasonConfirm(
        "Dispose Bike #" + to_string(bikeID),
        "WARNING: Disposing a bike will permanently remove it from active service (X).",
        "Enter reason for disposal (or 0 to cancel): ",
        "Are you sure you want to permanently dispose Bike #" + to_string(bikeID) + "? (y/n): ");
    if (reason.empty()) return false;
    if (reason.length() > 255) {
        Util::showMessage("[ERROR] Disposal reason must be at most 255 characters.");
        return false;
    }

    bool disposed = false;
    if (!Util::runQuery(disposed, "Disposal failed", Query::deleteBike, db, bikeID, reason)) return false;
    if (!disposed) {
        Util::showMessage("[ERROR] Bike #" + to_string(bikeID) +
            " could not be disposed (it may now be in use, under repair, or already disposed).");
        return true;
    }
    Util::showMessage("[SUCCESS] Bike #" + to_string(bikeID) + " permanently removed from active service (X).");
    return true;
}

static bool addBikesPrompt(Database& db) {
    string locationName;
    int availableSlots = 0;
    int locationID = BikeManagement::selectLocation(
        db, locationName, "Add Bike(s) - Select Location", true, &availableSlots);
    if (locationID <= 0) return false;

    mysqlpp::StoreQueryResult modelResult;
    Util::PageChoice modelPage = Util::paginate(
        modelResult,
        { "Add Bike(s) - Select Model", "Select Model", 4,
          "No bike models currently in the system.", false, false, "Add", true },
        Query::getModelsWithRates, db);
    if (modelPage.id <= 0 || modelPage.rowIndex < 0) return false;
    string modelName = string(modelResult[modelPage.rowIndex]["Model Name"]);

    Util::printHeader("Add Bike(s) - Quantity", 60, '=');
    cout << "Location        : " << locationName << "\n"
         << "Model           : " << modelName << " (ID #" << modelPage.id << ")\n"
         << "Available Slots : " << availableSlots << " bike(s)\n";
    Util::printDivider();

    int quantity = Util::getInput("Enter amount of bikes to add (1 - " + to_string(availableSlots) + ", or 0 to cancel): ");
    if (quantity <= 0) return false;
    if (quantity > availableSlots) {
        Util::showMessage("[ERROR] Cannot add " + to_string(quantity) + " bike(s). Location only has "
                          + to_string(availableSlots) + " slot(s) remaining.");
        return false;
    }

    int firstID = 0;
    if (!Util::runQuery(firstID, "Failed to insert bikes", Query::insertBikes, db, modelPage.id, locationID, quantity)) {
        return false;
    }
    Util::showCard("Bikes Successfully Added",
        "[SUCCESS] " + to_string(quantity) + " new bike(s) successfully added to the fleet!\n"
        + string(60, '-') + "\n"
        + "Location     : " + locationName + " (ID #" + to_string(locationID) + ")\n"
        + "Model        : " + modelName + " (ID #" + to_string(modelPage.id) + ")\n"
        + "Quantity     : " + to_string(quantity) + " bike(s)\n"
        + (quantity == 1
            ? ("New Bike ID  : #" + to_string(firstID) + "\n")
            : ("New Bike IDs : #" + to_string(firstID) + " to #" + to_string(firstID + quantity - 1) + "\n"))
        + "Initial State: Available (A)\n");
    return true;
}

static bool inspectBike(Database& db, int selectedID, bool isAdmin) {
    bool needsRefresh = true;
    bool listNeedsRefresh = false;
    mysqlpp::StoreQueryResult bikeResult;

    while (true) {
        if (!Util::fetchResult(needsRefresh, bikeResult, "[ERROR] Bike ID #" + to_string(selectedID) + " no longer exists.",
                               Query::getBikeDetails, db, selectedID)) {
            return true;
        }

        const mysqlpp::Row& row = bikeResult[0];
        string modelName = string(row["ModelName"]);
        char currentState = row["State"].at(0);

        if (currentState == 'X') {
            Util::showCard("Deleted Bike #" + to_string(selectedID),
                "Model:            " + modelName + "\n"
                "Last Location:    " + string(row["LocationName"]) + "\n"
                "State:            Disposed (X)\n"
                "Deletion Date:    " + string(row["DeletionDate"]) + "\n"
                "Deletion Reason:  " + string(row["DeletionReason"]) + "\n",
                55);
            return listNeedsRefresh;
        }

        if (currentState == 'S') {
            string stolenInfo = "  Model:          " + modelName + "\n"
                              + "  Last Location:  " + string(row["LocationName"]) + "\n"
                              + "  Last User:      " + string(row["LastUser"]) + "\n"
                              + "  Stolen Date:    " + string(row["DeletionDate"]) + "\n";

            const Util::MenuItem stolenItems[] = {
                { "Recover Bike", 1 },
                { isAdmin ? "Dispose Bike Permanently" : "", 2 },
                { "Return to Bike List", 3 }
            };

            int stolenAction = Util::selectMenu("Stolen Bike #" + to_string(selectedID), stolenItems, 55, stolenInfo);
            if (stolenAction == 3) return listNeedsRefresh;
            if (stolenAction == 1) {
                string stationName;
                int stationID = BikeManagement::selectLocation(
                    db, stationName, "Recover Bike #" + to_string(selectedID) + " - Select Dock Location", true);
                if (stationID <= 0) continue;

                const Util::MenuItem recoveryStates[] = {
                    { "Available (A)", 'A' }, { "Low Battery (L)", 'L' }, { "Damaged (D)", 'D' }, { "Cancel", 0 }
                };
                char recoveredState = static_cast<char>(Util::selectMenu("Select Recovered Condition", recoveryStates, 55,
                    "  Bike: #" + to_string(selectedID) + " (" + modelName + ")\n"
                    "  Dock: " + stationName + "\n"));
                if (recoveredState == '\0') continue;

                if (Util::confirm("Recover Bike #" + to_string(selectedID) + " to " + stationName
                                  + " as " + BikeManagement::getStateDisplayName(recoveredState) + "? (y/n): ") &&
                    Util::runQuery("Recovery failed", Query::recoverBike, db, selectedID, stationID, recoveredState)) {
                    Util::showMessage("[SUCCESS] Bike #" + to_string(selectedID) + " recovered to " + stationName
                                      + " (" + BikeManagement::getStateDisplayName(recoveredState) + ")!");
                    return true;
                }
            } else if (stolenAction == 2 && disposeBikePrompt(db, selectedID)) {
                return true;
            }
            continue;
        }

        string bikeInfo = "  Model:            " + modelName + "\n"
                        + "  Current Location: " + string(row["LocationName"]) + "\n"
                        + "  Current State:    " + BikeManagement::getStateDisplayName(currentState) + " (" + currentState + ")\n";

        const Util::MenuItem bikeItems[] = {
            { "Change Location", 1 },
            { "Change Bike State", 2 },
            { isAdmin ? "Delete Bike" : "", 3 },
            { "Return to Bike List", 4 }
        };

        int action = Util::selectMenu("Selected Bike #" + to_string(selectedID), bikeItems, 62, bikeInfo);
        if (action == 4) return listNeedsRefresh;
        if (showBlockedBikeState(selectedID, currentState)) continue;

        if (action == 1) {
            string newLocationName;
            int newLocationID = BikeManagement::selectLocation(
                db, newLocationName, "Relocate Bike #" + to_string(selectedID), true);
            if (newLocationID > 0 && newLocationID != static_cast<int>(row["LocationID"]) &&
                Util::runQuery("Location update failed", Query::updateField<int>, db, "BIKE", selectedID, "LocationID", newLocationID)) {
                Util::showMessage("[SUCCESS] Bike #" + to_string(selectedID) + " relocated to " + newLocationName + "!");
                needsRefresh = listNeedsRefresh = true;
            }
        } else if (action == 2) {
            const Util::MenuItem stateItems[] = {
                { "Available (A)", 'A' }, { "Low Battery (L)", 'L' }, { "Charging (C)", 'C' },
                { "Damaged (D)", 'D' }, { "Stolen (S)", 'S' }, { "Cancel", 0 }
            };
            char newState = static_cast<char>(Util::selectMenu("Change State - Bike #" + to_string(selectedID), stateItems, 55,
                "  Current State: " + BikeManagement::getStateDisplayName(currentState) + " (" + currentState + ")\n"));
            if (newState != '\0' && newState != currentState &&
                Util::runQuery("State update failed", Query::updateBikeState, db, selectedID, newState)) {
                Util::showMessage("[SUCCESS] Bike #" + to_string(selectedID)
                    + (newState == 'S' ? " marked as Stolen (S)."
                                       : (" state updated to " + BikeManagement::getStateDisplayName(newState) + "!")));
                if (newState == 'S') return true;
                needsRefresh = listNeedsRefresh = true;
            }
        } else if (action == 3 && disposeBikePrompt(db, selectedID)) {
            return true;
        }
    }
}

void BikeManagement::menu() {
    while (true) {
        BikeDashboardStats stats;
        if (!Util::runQuery(stats, "Failed to load fleet stats", Query::getBikeDashboardStats, db, false, currentUserID, true)) return;

        string info = " Total Inventory: " + to_string(stats.totalBikes) + " Bikes across "
                    + to_string(stats.totalLocations) + " Locations (" + to_string(stats.totalCapacity) + " Docking Slots)\n"
                    + string(75, '-') + "\n"
                    + "  [READY TO RIDE]           [BIKE HEALTH]             [MAINTENANCE]\n"
                    + "  " + formatFleetCell("Available", stats.availableCount)
                    + formatFleetCell("Low Battery", stats.lowBatteryCount)
                    + formatFleetCell("Damaged", stats.damagedCount, 20) + "\n"
                    + "  " + formatFleetCell("In Use", stats.inUseCount)
                    + formatFleetCell("Charging", stats.chargingCount)
                    + formatFleetCell("Under Repair", stats.repairCount, 20) + "\n"
                    + string(54, ' ') + formatFleetCell("Stolen", stats.stolenCount, 20) + "\n";

        if (stats.activeRepairBikeID > 0) {
            info += string(75, '-') + "\n Notice: You have an ongoing repair ticket for Bike #"
                  + to_string(stats.activeRepairBikeID) + "!\n";
        } else if (stats.totalBikes == 0) {
            info += string(75, '-') + "\n Notice: No bikes currently in the system. Select 'Manage Bikes' and press [A] to add bikes.\n";
        }

        bool isAdmin = (currentRole == 'A');
        const Util::MenuItem items[] = {
            { "Manage Bikes", 1 },
            { "Charge Bike", 2 },
            { stats.activeRepairBikeID > 0 ? ("Active Repair (Bike #" + to_string(stats.activeRepairBikeID) + ")") : "Repair Bike", 3 },
            { isAdmin ? "Manage Models" : "View Bike Models", 4 },
            { isAdmin ? "Manage Locations" : "View Locations", 5 },
            { "Return to Main Menu", 6 }
        };

        switch (Util::selectMenu("Bike Management", items, 75, info)) {
            case 1:
                Util::runCrudLoop(
                    { "MANAGE BIKES", "Update", 4, "No bikes in the system. Press [A] to add bikes.", true, isAdmin },
                    [&]() { return Query::getAllBikes(db, isAdmin); },
                    [&]() { return addBikesPrompt(db); },
                    [&](const mysqlpp::StoreQueryResult& result, const Util::PageChoice& page) {
                        char state = result[page.rowIndex]["RawState"].at(0);
                        if (state == 'X') {
                            Util::showMessage("[INFO] Bike #" + to_string(page.id) + " is already disposed (X).");
                            return false;
                        }
                        return !showBlockedBikeState(page.id, state) && disposeBikePrompt(db, page.id);
                    },
                    [&](const mysqlpp::StoreQueryResult&, const Util::PageChoice& page) {
                        return inspectBike(db, page.id, isAdmin);
                    });
                break;
            case 2: chargeBike(); break;
            case 3: repairBike(); break;
            case 4: manageModels(); break;
            case 5: manageLocations(); break;
            case 6: return;
        }
    }
}
