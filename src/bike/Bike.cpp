#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

static string formatFleetCell(const string& label, int count, int width = 26) {
    return Util::pad("- " + label + ": " + to_string(count) + (count == 1 ? " bike" : " bikes"), width);
}

string BikeManagement::getStateDisplayName(char state) {
    switch (state) {
        case 'A': return "Available";    case 'I': return "In Use";
        case 'L': return "Low Battery";  case 'C': return "Charging";
        case 'D': return "Damaged";      case 'R': return "Under Repair";
        case 'S': return "Stolen";       case 'X': return "Disposed";
        default:  return string(1, state);
    }
}

static bool showBlockedBikeState(int bikeID, char state, bool hasOpenRepair = false) {
    if (state != 'I' && state != 'R' && !hasOpenRepair) return false;
    Util::showMessage("[ERROR] Bike #" + to_string(bikeID) + (state == 'I'
        ? " is currently In Use ('I').\nPlease end or mark it stolen from Rental Management first."
        : (state == 'R'
            ? " is currently Under Repair ('R').\nPlease cancel or complete the active repair ticket first."
            : " has an open repair ticket.\nPlease cancel or complete the active repair ticket first.")));
    return true;
}

static bool disposeBikePrompt(Database& db, int bikeID, int currentUserID) {
    string reason = Util::promptReasonConfirm(
        "Dispose Bike #" + to_string(bikeID),
        "WARNING: Disposing a bike will permanently remove it from active service (X).",
        "Enter reason for disposal (or 0 to cancel): ",
        "Are you sure you want to permanently dispose Bike #" + to_string(bikeID) + "? (y/n): ");
    if (reason.empty()) return false;
    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) return false;

    bool disposed = false;
    if (!Util::runQuery(disposed, "Disposal failed", Query::deleteBike, db, bikeID, reason)) return false;
    Util::showMessage(disposed
        ? ("[SUCCESS] Bike #" + to_string(bikeID) + " permanently removed from active service (X).")
        : ("[ERROR] Bike #" + to_string(bikeID)
           + " could not be disposed (it may now be in use, under repair, or already disposed)."));
    return true;
}

static bool addBikesPrompt(Database& db, int currentUserID, char currentRole) {
    string locationName;
    int availableSlots = 0;
    int locationID = BikeManagement::selectLocation(
        db, locationName, "Add Bike(s) - Select Location", true, &availableSlots);
    if (locationID <= 0) return false;
    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return false;

    mysqlpp::StoreQueryResult modelResult;
    Util::PageChoice modelPage = Util::paginate(
        modelResult,
        { "Add Bike(s) - Select Model", "Select Model", 4,
          "No bike models currently in the system.", false, false, "Add", true },
        Query::getModelsWithRates, db);
    if (modelPage.id <= 0 || modelPage.rowIndex < 0) return false;
    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return false;
    string modelName = string(modelResult[modelPage.rowIndex]["Model Name"]);

    Util::printHeader("Add Bike(s) - Quantity", 60, '=');
    cout << "Location        : " << locationName << "\n"
         << "Model           : " << modelName << " (ID #" << modelPage.id << ")\n"
         << "Available Slots : " << availableSlots << " bike(s)\n";
    Util::printDivider();

    int quantity = 0;
    if (!Util::promptNumber("Enter amount of bikes to add (1 - " + to_string(availableSlots) + ", or 0 to cancel): ",
                            quantity, 1, availableSlots,
                            "Quantity must be between 1 and " + to_string(availableSlots) + " slot(s).")) {
        return false;
    }
    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return false;

    int firstID = 0;
    if (!Util::runQuery(firstID, "Failed to insert bikes", Query::insertBikes, db, modelPage.id, locationID, quantity)) {
        return false;
    }
    if (firstID == -2) {
        Util::showMessage("[ERROR] Selected location no longer exists.");
        return false;
    }
    if (firstID <= 0) {
        Util::showMessage("[ERROR] Location no longer has enough free docking slots for " + to_string(quantity) + " bike(s).");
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
            : ("Starting ID  : #" + to_string(firstID) + " (" + to_string(quantity) + " bikes added)\n"))
        + "Initial State: Available (A)\n");
    return true;
}

static string formatStolenHistory(const mysqlpp::StoreQueryResult& stolenHistory, const string& indent) {
    if (stolenHistory.empty()) return "";
    string text = indent + "Stolen History (" + to_string(stolenHistory.size()) + "):\n";
    size_t shownCount = (stolenHistory.size() < 5) ? stolenHistory.size() : 5;
    for (size_t index = 0; index < shownCount; ++index) {
        text += indent + "  - " + string(stolenHistory[index]["StolenDate"]) + " | "
              + string(stolenHistory[index]["RiderName"])
              + " (" + string(stolenHistory[index]["RiderUsername"]) + ")\n";
    }
    if (stolenHistory.size() > shownCount) {
        text += indent + "  ... and " + to_string(stolenHistory.size() - shownCount) + " more incident(s)\n";
    }
    return text;
}

static bool inspectBike(Database& db, int selectedID, bool isAdmin, int currentUserID, char cachedState) {
    char requiredRole = isAdmin ? 'A' : 'E';
    bool needsRefresh = true;
    bool listNeedsRefresh = false;
    mysqlpp::StoreQueryResult bikeResult;
    mysqlpp::StoreQueryResult stolenHistory;

    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return listNeedsRefresh;
        bool refreshStolen = needsRefresh;
        if (!Util::fetchResult(needsRefresh, bikeResult, "[ERROR] Bike ID #" + to_string(selectedID) + " no longer exists.",
                               Query::getBikeDetails, db, selectedID)) {
            return true;
        }
        if (refreshStolen) {
            stolenHistory.clear();
            Util::runQuery(stolenHistory, "", Query::getBikeStolenHistory, db, selectedID);
        }

        const mysqlpp::Row& row = bikeResult[0];
        string modelName = string(row["ModelName"]);
        char currentState = row["State"].at(0);
        if (currentState != cachedState) listNeedsRefresh = true;

        if (currentState == 'X') {
            Util::showCard("Deleted Bike #" + to_string(selectedID),
                "Model:            " + modelName + "\n"
                "Last Location:    " + string(row["LocationName"]) + "\n"
                "State:            Disposed (X)\n"
                "Deletion Date:    " + string(row["DeletionDate"]) + "\n"
                "Deletion Reason:  " + string(row["DeletionReason"]) + "\n"
                + formatStolenHistory(stolenHistory, ""),
                55);
            return listNeedsRefresh;
        }

        if (currentState == 'S') {
            const Util::MenuItem stolenItems[] = {
                { "Recover Bike", 1 },
                { isAdmin ? "Dispose Bike Permanently" : "", 2 },
                { "Return to Bike List", 3 }
            };

            int stolenAction = Util::selectMenu("Stolen Bike #" + to_string(selectedID), stolenItems, 55,
                "  Model:          " + modelName + "\n"
                "  Last Location:  " + string(row["LocationName"]) + "\n"
                "  Last User:      " + string(row["LastUser"]) + "\n"
                "  Stolen Date:    " + string(row["DeletionDate"]) + "\n"
                + formatStolenHistory(stolenHistory, "  "));
            if (stolenAction == 3) return listNeedsRefresh;
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return listNeedsRefresh;
            if (stolenAction == 1) {
                string stationName;
                int stationID = BikeManagement::selectLocation(
                    db, stationName, "Recover Bike #" + to_string(selectedID) + " - Select Dock Location", true);
                if (stationID <= 0) continue;
                if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return listNeedsRefresh;

                const Util::MenuItem recoveryStates[] = {
                    { "Available (A)", 'A' }, { "Low Battery (L)", 'L' }, { "Damaged (D)", 'D' }, { "Cancel", 0 }
                };
                char recoveredState = static_cast<char>(Util::selectMenu("Select Recovered Condition", recoveryStates, 55,
                    "  Bike: #" + to_string(selectedID) + " (" + modelName + ")\n"
                    "  Dock: " + stationName + "\n"));
                if (recoveredState == '\0') continue;
                if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return listNeedsRefresh;

                Util::printHeader("Confirm Bike Recovery", 55, '-');
                cout << "Bike        : #" << selectedID << " (" << modelName << ")\n"
                     << "Dock Station: " << stationName << "\n"
                     << "New State   : " << BikeManagement::getStateDisplayName(recoveredState) << " (" << recoveredState << ")\n";
                Util::printDivider(55);

                int recovered = 0;
                if (Util::confirm("Recover Bike #" + to_string(selectedID) + " to " + stationName
                                  + " as " + BikeManagement::getStateDisplayName(recoveredState) + "? (y/n): ") &&
                    Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole) &&
                    Util::runQuery(recovered, "Recovery failed", Query::recoverBike, db, selectedID, stationID, recoveredState)) {
                    if (recovered == -2) {
                        Util::showMessage("[ERROR] Selected dock location no longer exists. Please choose another location.");
                        continue;
                    }
                    if (recovered < 0) {
                        Util::showMessage("[ERROR] Selected dock location is now full. Please choose another location.");
                        continue;
                    }
                    Util::showMessage(recovered > 0
                        ? ("[SUCCESS] Bike #" + to_string(selectedID) + " recovered to " + stationName
                           + " (" + BikeManagement::getStateDisplayName(recoveredState) + ")!")
                        : ("[ERROR] Bike #" + to_string(selectedID) + " is no longer marked as Stolen."));
                    return true;
                }
            } else if (stolenAction == 2 && disposeBikePrompt(db, selectedID, currentUserID)) {
                return true;
            }
            continue;
        }

        if (currentState == 'I') {
            Util::showCard("Bike In Use #" + to_string(selectedID),
                "Model:            " + modelName + "\n"
                "Pick-up Location: " + string(row["LocationName"]) + "\n"
                "Current State:    In Use (I)\n"
                "Current Rider:    " + string(row["LastUser"]) + "\n"
                + formatStolenHistory(stolenHistory, "")
                + "\n[INFO] To force return or mark this bike stolen, use Rental Management.\n",
                62);
            return listNeedsRefresh;
        }

        mysqlpp::StoreQueryResult repairResult;
        if (!Util::runQuery(repairResult, "Failed to load repair ticket", Query::getActiveRepairForBike, db, selectedID)) {
            return listNeedsRefresh;
        }
        bool hasOpenRepair = !repairResult.empty();

        if (currentState == 'R' || hasOpenRepair) {
            int repairID = hasOpenRepair ? static_cast<int>(repairResult[0]["RepairID"]) : 0;
            int assignedUserID = hasOpenRepair ? static_cast<int>(repairResult[0]["UserID"]) : 0;

            string repairHeader = "  Model:            " + modelName + "\n"
                                + "  Current Location: " + string(row["LocationName"]) + "\n"
                                + "  Current State:    " + BikeManagement::getStateDisplayName(currentState) + " (" + currentState + ")\n";
            if (hasOpenRepair) {
                const mysqlpp::Row& ticket = repairResult[0];
                repairHeader += "  Repair Ticket:    #" + to_string(repairID) + "\n"
                              + "  Assigned Staff:   " + string(ticket["StaffName"])
                              + " (" + string(ticket["StaffUsername"]) + ")\n"
                              + "  Date Reported:    " + string(ticket["DateReported"]) + "\n"
                              + "  Reported Issue:   " + string(ticket["Description"]) + "\n"
                              + "  Repair Cost:      "
                              + (ticket["RepairCost"].is_null()
                                  ? "Not entered yet"
                                  : ("RM " + Util::formatNumber(static_cast<double>(ticket["RepairCost"])))) + "\n";
            } else {
                repairHeader += "  Assigned Staff:   Unassigned\n";
            }
            repairHeader += formatStolenHistory(stolenHistory, "  ");

            const Util::MenuItem repairItems[] = {
                { (isAdmin || assignedUserID == currentUserID)
                    ? (currentState == 'R' ? "Cancel Repair (Return to Damaged)" : "Cancel Open Repair Ticket")
                    : "", 1 },
                { "Return to Bike List", 2 }
            };

            int repairAction = Util::selectMenu(
                (currentState == 'R' ? "Bike Under Repair #" : "Bike With Open Repair #") + to_string(selectedID),
                repairItems, 64, repairHeader);
            if (repairAction == 2) return listNeedsRefresh;
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return listNeedsRefresh;
            if (repairAction == 1 && (isAdmin || assignedUserID == currentUserID)) {
                Util::printHeader("Cancel Repair Confirmation", 55, '-');
                cout << "Bike    : #" << selectedID << " (" << modelName << ")\n"
                     << "Location: " << row["LocationName"] << "\n";
                if (hasOpenRepair) cout << "Ticket  : #" << repairID << " (" << repairResult[0]["StaffName"] << ")\n";
                Util::printDivider(55);
                bool cancelled = false;
                if (Util::confirm("Cancel repair for Bike #" + to_string(selectedID)
                                  + (currentState == 'R' ? " and return it to Damaged ('D')" : "") + "? (y/n): ") &&
                    Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole) &&
                    Util::runQuery(cancelled, "Failed to cancel repair", Query::cancelRepair, db, repairID, selectedID)) {
                    Util::showMessage(cancelled
                        ? (currentState == 'R'
                            ? ("[SUCCESS] Repair cancelled. Bike #" + to_string(selectedID) + " is now Damaged ('D').")
                            : ("[SUCCESS] Open repair ticket cancelled for Bike #" + to_string(selectedID) + "."))
                        : "[ERROR] Repair ticket or bike state changed externally.");
                    needsRefresh = listNeedsRefresh = true;
                }
            }
            continue;
        }

        const Util::MenuItem bikeItems[] = {
            { "Change Location", 1 },
            { "Change Bike State", 2 },
            { isAdmin ? "Delete Bike" : "", 3 },
            { "Return to Bike List", 4 }
        };

        int action = Util::selectMenu("Selected Bike #" + to_string(selectedID), bikeItems, 62,
            "  Model:            " + modelName + "\n"
            + "  Current Location: " + string(row["LocationName"]) + "\n"
            + "  Current State:    " + BikeManagement::getStateDisplayName(currentState) + " (" + currentState + ")\n"
            + formatStolenHistory(stolenHistory, "  "));
        if (action == 4) return listNeedsRefresh;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return listNeedsRefresh;

        if (action == 1) {
            string newLocationName;
            int newLocationID = BikeManagement::selectLocation(
                db, newLocationName, "Relocate Bike #" + to_string(selectedID), true);
            if (newLocationID <= 0) continue;
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return listNeedsRefresh;
            if (newLocationID == static_cast<int>(row["LocationID"])) {
                Util::showMessage("[INFO] Bike #" + to_string(selectedID) + " is already at " + newLocationName + ".");
                needsRefresh = true;
                continue;
            }
            int relocated = 0;
            if (Util::runQuery(relocated, "Location update failed", Query::relocateBike, db, selectedID, newLocationID)) {
                Util::showMessage(relocated > 0
                    ? ("[SUCCESS] Bike #" + to_string(selectedID) + " relocated to " + newLocationName + "!")
                    : (relocated == -2
                        ? "[ERROR] Selected location no longer exists. Please choose another location."
                        : (relocated < 0
                            ? "[ERROR] Selected location is now full. Please choose another location."
                            : ("[ERROR] Bike #" + to_string(selectedID) + " cannot be relocated (state changed externally or open repair exists)."))));
                needsRefresh = listNeedsRefresh = true;
            }
        } else if (action == 2) {
            const Util::MenuItem stateItems[] = {
                { "Available (A)", 'A' }, { "Low Battery (L)", 'L' }, { "Charging (C)", 'C' },
                { "Damaged (D)", 'D' }, { "Stolen (S)", 'S' }, { "Cancel", 0 }
            };
            char newState = static_cast<char>(Util::selectMenu("Change State - Bike #" + to_string(selectedID), stateItems, 55,
                "  Current State: " + BikeManagement::getStateDisplayName(currentState) + " (" + currentState + ")\n"));
            if (newState == '\0' || newState == currentState) continue;
            if (newState == 'S') {
                Util::printHeader("Mark Bike Stolen", 55, '-');
                cout << "Bike    : #" << selectedID << " (" << modelName << ")\n"
                     << "Location: " << row["LocationName"] << "\n";
                Util::printDivider(55);
                if (!Util::confirm("Are you sure you want to mark Bike #" + to_string(selectedID) + " as Stolen (S)? (y/n): ")) continue;
            }
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return listNeedsRefresh;
            bool updated = false;
            if (Util::runQuery(updated, "State update failed", Query::updateBikeState, db, selectedID, newState)) {
                Util::showMessage(updated
                    ? ("[SUCCESS] Bike #" + to_string(selectedID)
                       + (newState == 'S' ? " marked as Stolen (S)."
                                          : (" state updated to " + BikeManagement::getStateDisplayName(newState) + "!")))
                    : ("[ERROR] Bike #" + to_string(selectedID) + " cannot be updated (state changed externally or open repair exists)."));
                if (updated && newState == 'S') return true;
                needsRefresh = listNeedsRefresh = true;
            }
        } else if (action == 3 && disposeBikePrompt(db, selectedID, currentUserID)) {
            return true;
        }
    }
}

void BikeManagement::menu() {
    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
        BikeDashboardStats stats;
        if (!Util::runQuery(stats, "Failed to load fleet stats", Query::getBikeDashboardStats, db, false, currentUserID, true, true, false)) return;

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
        } else if (stats.totalBikes + stats.stolenCount + stats.disposedCount == 0) {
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

        int choice = Util::selectMenu("Bike Management", items, 75, info);
        if (choice == 6) return;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

        switch (choice) {
            case 1: {
                mysqlpp::StoreQueryResult bikeList;
                bool listNeedsRefresh = true;
                while (true) {
                    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                    Util::PageChoice page = Util::paginate(
                        listNeedsRefresh, bikeList,
                        { "MANAGE BIKES", "Update", 4, "No bikes in the system. Press [A] to add bikes.", true, isAdmin },
                        Query::getAllBikes, db, isAdmin);
                    if (page.action == Util::PAGE_CANCEL) break;
                    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                    if (page.action == Util::PAGE_ADD) {
                        if (addBikesPrompt(db, currentUserID, currentRole)) listNeedsRefresh = true;
                    } else if (page.id > 0 && page.rowIndex >= 0) {
                        if (page.action == Util::PAGE_DELETE) {
                            char cachedState = bikeList[page.rowIndex]["RawState"].at(0);
                            mysqlpp::StoreQueryResult bikeResult;
                            if (!Util::fetchResult(bikeResult, "[ERROR] Bike ID #" + to_string(page.id) + " no longer exists.",
                                                   Query::getBikeDetails, db, page.id)) {
                                listNeedsRefresh = true;
                                continue;
                            }
                            char liveState = bikeResult[0]["State"].at(0);
                            if (liveState != cachedState) listNeedsRefresh = true;
                            bool hasOpenRepair = false;
                            if (liveState != 'X' && liveState != 'I' && liveState != 'R') {
                                mysqlpp::StoreQueryResult openRepair;
                                if (!Util::runQuery(openRepair, "Failed to check repair ticket", Query::getActiveRepairForBike, db, page.id)) continue;
                                hasOpenRepair = !openRepair.empty();
                            }
                            if (liveState == 'X') Util::showMessage("[INFO] Bike #" + to_string(page.id) + " is already disposed (X).");
                            else if (!showBlockedBikeState(page.id, liveState, hasOpenRepair) && disposeBikePrompt(db, page.id, currentUserID)) listNeedsRefresh = true;
                        } else if (inspectBike(db, page.id, isAdmin, currentUserID, bikeList[page.rowIndex]["RawState"].at(0))) {
                            listNeedsRefresh = true;
                        }
                    }
                }
                break;
            }
            case 2: chargeBike(); break;
            case 3: repairBike(); break;
            case 4: manageCatalog(false); break;
            case 5: manageCatalog(true); break;
        }
    }
}
