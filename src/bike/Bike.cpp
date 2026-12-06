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
    if (state == 'I') {
        Util::showMessage("[ERROR] Bike #" + to_string(bikeID) + " is currently In Use ('I').\n"
                          "Please end or mark it stolen from Rental Management first.");
        return true;
    }
    if (state == 'R') {
        Util::showMessage("[ERROR] Bike #" + to_string(bikeID) + " is currently Under Repair ('R').\n"
                          "Please complete the active repair ticket first.");
        return true;
    }
    return false;
}

static bool disposeBikePrompt(Database& db,
                              int bikeID,
                              const string& headerTitle,
                              const string& warningText,
                              string* statusMessage = nullptr) {
    Util::printHeader(headerTitle, 55, '-');
    cout << warningText << "\n\n";

    string reason = Util::readLine("Enter reason for disposal (or 0 to cancel): ");
    if (reason.empty() || reason == "0" ||
        !Util::confirm("Are you sure you want to permanently dispose Bike #" + to_string(bikeID) + "? (y/n): ")) {
        if (statusMessage != nullptr) *statusMessage = "Disposal cancelled.";
        return false;
    }

    if (!Util::runQuery("Disposal failed", Query::deleteBike, db, bikeID, reason)) return false;
    Util::showMessage("[SUCCESS] Bike #" + to_string(bikeID) + " permanently removed from active service (X).");
    return true;
}

BikeManagement::SelectedBike BikeManagement::selectBike(Database& db,
                                                        int locationID,
                                                        char state,
                                                        const string& header,
                                                        bool includeRate,
                                                        const string& emptyMessage) {
    mysqlpp::StoreQueryResult result;
    int rowIndex = -1;
    int selectedID = Util::fetchAndPaginate(
        result, "Failed to query bikes",
        emptyMessage.empty() ? "No available bikes currently at this location." : emptyMessage,
        header, "Select Bike", includeRate ? 3 : 2, &rowIndex,
        Query::getBikes, db, locationID, state, includeRate, false);
    if (selectedID <= 0 || rowIndex < 0) return {};

    return {
        selectedID,
        string(result[rowIndex]["Model Name"]),
        includeRate ? static_cast<double>(result[rowIndex]["RawHourlyRate"]) : 0.0
    };
}

static void addBikesFlow(Database& db) {
    string locationName;
    int availableSlots = 0;
    int locationID = BikeManagement::selectLocation(
        db, locationName, "Add Bike(s) - Select Location", true, &availableSlots);
    if (locationID <= 0) return;

    mysqlpp::StoreQueryResult modelResult;
    int modelRow = -1;
    int modelID = Util::fetchAndPaginate(
        modelResult, "Failed to query models", "No bike models currently in the system.",
        "Add Bike(s) - Select Model", "Select Model", 4, &modelRow,
        Query::getModelsWithRates, db, 0);
    if (modelID <= 0 || modelRow < 0) return;
    string modelName = string(modelResult[modelRow]["Model Name"]);

    Util::printHeader("Add Bike(s) - Quantity", 60, '=');
    cout << "Location        : " << locationName << "\n"
         << "Model           : " << modelName << " (ID #" << modelID << ")\n"
         << "Available Slots : " << availableSlots << " bike(s)\n";
    Util::printDivider(60, '-');

    int quantity = Util::getInput("Enter amount of bikes to add (1 - " + to_string(availableSlots) + ", or 0 to cancel): ");
    if (quantity <= 0) return;
    if (quantity > availableSlots) {
        Util::showMessage("[ERROR] Cannot add " + to_string(quantity) + " bike(s). Location only has "
                          + to_string(availableSlots) + " slot(s) remaining.");
        return;
    }

    int firstID = 0;
    if (Util::runQueryResult(firstID, "Failed to insert bikes", Query::insertBikes, db, modelID, locationID, quantity)) {
        Util::showCard("Bikes Successfully Added",
            "[SUCCESS] " + to_string(quantity) + " new bike(s) successfully added to the fleet!\n"
            + string(60, '-') + "\n"
            + "Location     : " + locationName + " (ID #" + to_string(locationID) + ")\n"
            + "Model        : " + modelName + " (ID #" + to_string(modelID) + ")\n"
            + "Quantity     : " + to_string(quantity) + " bike(s)\n"
            + (quantity == 1
                ? ("New Bike ID  : #" + to_string(firstID) + "\n")
                : ("New Bike IDs : #" + to_string(firstID) + " to #" + to_string(firstID + quantity - 1) + "\n"))
            + "Initial State: Available (A)\n");
    }
}

static void manageSelectedBike(Database& db, char currentRole, int selectedID) {
    bool needsRefresh = true;
    mysqlpp::StoreQueryResult bikeResult;
    string statusMessage;

    while (true) {
        if (!Util::ensureLoaded(needsRefresh, bikeResult, "Query failed",
                                "[ERROR] Bike ID #" + to_string(selectedID) + " no longer exists.",
                                Query::getBikeDetails, db, selectedID)) {
            return;
        }

        const mysqlpp::Row& row = bikeResult[0];
        string modelName = string(row["ModelName"]);
        int currentLocationID = static_cast<int>(row["LocationID"]);
        char currentState = row["State"].at(0);

        if (currentState == 'X') {
            Util::showCard("Deleted Bike #" + to_string(selectedID),
                "Model:            " + modelName + "\n"
                "Last Location:    " + string(row["LocationName"]) + "\n"
                "State:            Disposed (X)\n"
                "Deletion Date:    " + string(row["DeletionDate"]) + "\n"
                "Deletion Reason:  " + string(row["DeletionReason"]) + "\n",
                55);
            return;
        }

        if (currentState == 'S') {
            string info = "  Model:          " + modelName + "\n"
                        + "  Last Location:  " + string(row["LocationName"]) + "\n"
                        + "  Last User:      " + string(row["LastUser"]) + "\n"
                        + "  Stolen Date:    " + string(row["DeletionDate"]) + "\n";

            const Util::MenuItem stolenItems[] = {
                { "Recover Bike", 1 },
                { currentRole == 'A' ? "Dispose Bike Permanently" : "", 2 },
                { "Return to Bike List", 3 }
            };

            int stolenAction = Util::selectMenu("Stolen Bike #" + to_string(selectedID), stolenItems, 55, info);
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
                    return;
                }
            } else if (stolenAction == 2) {
                if (disposeBikePrompt(db, selectedID, "Dispose Stolen Bike #" + to_string(selectedID),
                                      "WARNING: Permanently disposing this bike moves it to Disposed (X).")) {
                    return;
                }
            } else {
                return;
            }
            continue;
        }

        string info = "  Model:            " + modelName + "\n"
                    + "  Current Location: " + string(row["LocationName"]) + "\n"
                    + "  Current State:    " + BikeManagement::getStateDisplayName(currentState) + " (" + currentState + ")\n"
                    + (statusMessage.empty() ? "" : ("  " + statusMessage + "\n"));
        statusMessage.clear();

        const Util::MenuItem items[] = {
            { "Change Location", 1 },
            { "Change Bike State", 2 },
            { currentRole == 'A' ? "Delete Bike" : "", 3 },
            { "Return to Bike List", 4 }
        };

        int action = Util::selectMenu("Selected Bike #" + to_string(selectedID), items, 62, info);
        if (action == 4) return;
        if (showBlockedBikeState(selectedID, currentState)) continue;

        if (action == 1) {
            string newLocationName;
            int newLocationID = BikeManagement::selectLocation(
                db, newLocationName, "Relocate Bike #" + to_string(selectedID), true);
            if (newLocationID <= 0 || newLocationID == currentLocationID) {
                statusMessage = "No changes made.";
            } else if (Util::runQuery("Location update failed", Query::updateField<int>, db, "BIKE", "BikeID", selectedID, "LocationID", newLocationID)) {
                statusMessage = "[SUCCESS] Bike #" + to_string(selectedID) + " relocated to " + newLocationName + "!";
                needsRefresh = true;
            }
        } else if (action == 2) {
            const Util::MenuItem stateItems[] = {
                { "Available (A)", 'A' }, { "Low Battery (L)", 'L' }, { "Charging (C)", 'C' },
                { "Damaged (D)", 'D' }, { "Stolen (S)", 'S' }, { "Cancel", 0 }
            };
            char newState = static_cast<char>(Util::selectMenu("Change State - Bike #" + to_string(selectedID), stateItems, 55,
                "  Current State: " + BikeManagement::getStateDisplayName(currentState) + " (" + currentState + ")\n"));
            if (newState == '\0' || newState == currentState) {
                statusMessage = "No changes made.";
            } else if (Util::runQuery("State update failed", Query::updateBikeState, db, selectedID, newState)) {
                if (newState == 'S') {
                    Util::showMessage("[SUCCESS] Bike #" + to_string(selectedID) + " marked as Stolen (S).");
                    return;
                }
                statusMessage = "[SUCCESS] Bike #" + to_string(selectedID) + " state updated to "
                              + BikeManagement::getStateDisplayName(newState) + "!";
                needsRefresh = true;
            }
        } else if (action == 3) {
            if (disposeBikePrompt(db, selectedID, "Delete Bike: #" + to_string(selectedID),
                                  "WARNING: Deleting a bike will remove it from active service.", &statusMessage)) {
                return;
            }
        }
    }
}

static void manageBikesList(Database& db, char currentRole) {
    bool isAdmin = (currentRole == 'A');
    while (true) {
        mysqlpp::StoreQueryResult result;
        Util::PageChoice page = Util::fetchPageAction(
            result, "Failed to query bikes", "MANAGE BIKES", "Update", 4, true, isAdmin,
            "No bikes in the system. Press [A] to add bikes.",
            Query::getBikes, db, 0, '\0', true, isAdmin);
        if (page.action == Util::PAGE_CANCEL) return;
        if (page.action == Util::PAGE_ADD) addBikesFlow(db);
        else if (page.id > 0 && page.rowIndex >= 0) {
            if (page.action == Util::PAGE_DELETE) {
                char state = result[page.rowIndex]["RawState"].at(0);
                if (state == 'X') Util::showMessage("[INFO] Bike #" + to_string(page.id) + " is already disposed (X).");
                else if (!showBlockedBikeState(page.id, state)) {
                    disposeBikePrompt(db, page.id, "Delete Bike: #" + to_string(page.id),
                                      "WARNING: Deleting a bike will permanently remove it from active service (X).");
                }
            } else {
                manageSelectedBike(db, currentRole, page.id);
            }
        }
    }
}

void BikeManagement::menu() {
    while (true) {
        BikeDashboardStats stats = Query::getBikeDashboardStats(db, false, currentUserID);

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
            case 1: manageBikesList(db, currentRole); break;
            case 2: chargeBike(); break;
            case 3: repairBike(); break;
            case 4: manageModels(); break;
            case 5: manageLocations(); break;
            case 6: return;
        }
    }
}
