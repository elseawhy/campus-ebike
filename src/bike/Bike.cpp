#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"

using namespace std;

static string formatFleetCell(const string& label, int count, int width = 26) { return Util::pad("- " + label + ": " + to_string(count) + (count == 1 ? " bike" : " bikes"), width); }

string BikeManagement::getStateDisplayName(char state) {
    switch (state) {
        case 'A': return "Available";    case 'I': return "In Use";
        case 'L': return "Low Battery";  case 'C': return "Charging";
        case 'D': return "Damaged";      case 'R': return "Under Repair";
        case 'S': return "Stolen";       case 'X': return "Disposed";
        default:  return string(1, state);
    }
}

string BikeManagement::locationSlotError(int status, const char* label) {
    return string("[ERROR] Selected ") + label
         + (status == -2 ? " no longer exists" : " is now full")
         + ". Please choose another location.";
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
    if (!Util::runQuery(disposed, "Disposal failed", Query::updateBikeState, db, bikeID, 'X', reason)) return false;
    Util::showMessage(disposed
        ? ("[SUCCESS] Bike #" + to_string(bikeID) + " permanently removed from active service (X).")
        : ("[ERROR] Bike #" + to_string(bikeID)
           + " could not be disposed (it may now be in use, under repair, or already disposed)."));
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
    if (stolenHistory.size() > shownCount) text += indent + "  ... and " + to_string(stolenHistory.size() - shownCount) + " more incident(s)\n";
    return text;
}

void BikeManagement::menu() {
    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
        BikeDashboardStats stats;
        if (!Util::runQuery(stats, "Failed to load fleet stats", Query::getBikeDashboardStats, db, false, currentUserID, true, true, false)) return;

        bool isAdmin = (currentRole == 'A');
        const Util::MenuItem items[] = {
            { "Manage Bikes", 1 },
            { "Charge Bike", 2 },
            { stats.activeRepairBikeID > 0 ? ("Active Repair (Bike #" + to_string(stats.activeRepairBikeID) + ")") : "Repair Bike", 3 },
            { isAdmin ? "Manage Models" : "View Bike Models", 4 },
            { isAdmin ? "Manage Locations" : "View Locations", 5 },
            { "Return to Main Menu", 6 }
        };

        int choice = Util::selectMenu("Bike Management", items, 75,
            " Total Inventory: " + to_string(stats.totalBikes) + " Bikes across "
            + to_string(stats.totalLocations) + " Locations (" + to_string(stats.totalCapacity) + " Docking Slots)\n"
            + string(75, '-') + "\n"
            + "  [READY TO RIDE]           [BIKE HEALTH]             [MAINTENANCE]\n"
            + "  " + formatFleetCell("Available", stats.availableCount)
            + formatFleetCell("Low Battery", stats.lowBatteryCount)
            + formatFleetCell("Damaged", stats.damagedCount, 20) + "\n"
            + "  " + formatFleetCell("In Use", stats.inUseCount)
            + formatFleetCell("Charging", stats.chargingCount)
            + formatFleetCell("Under Repair", stats.repairCount, 20) + "\n"
            + string(54, ' ') + formatFleetCell("Stolen", stats.stolenCount, 20) + "\n"
            + (stats.activeRepairBikeID > 0
                ? (string(75, '-') + "\n Notice: You have an ongoing repair ticket for Bike #" + to_string(stats.activeRepairBikeID) + "!\n")
                : (stats.totalBikes + stats.stolenCount + stats.disposedCount == 0
                    ? (string(75, '-') + "\n Notice: No bikes currently in the system. Select 'Manage Bikes' and press [A] to add bikes.\n")
                    : "")));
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
                    mysqlpp::StoreQueryResult detailResult;
                    if (page.action == Util::PAGE_ADD) {
                        string locationName;
                        int availableSlots = 0, locationID = selectLocation(db, locationName, "Add Bike(s) - Select Location", true, &availableSlots);
                        if (locationID <= 0) continue;
                        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

                        Util::PageChoice modelPage = Util::paginate(
                            detailResult,
                            { "Add Bike(s) - Select Model", "Select Model", 4,
                              "No bike models currently in the system.", false, false, "Add", true },
                            Query::getModelsWithRates, db);
                        if (modelPage.id <= 0 || modelPage.rowIndex < 0) continue;
                        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                        string modelName = string(detailResult[modelPage.rowIndex]["Model Name"]);

                        Util::printHeader("Add Bike(s) - Quantity", 60, '=',
                            "Location        : " + locationName + "\n"
                            "Model           : " + modelName + " (ID #" + to_string(modelPage.id) + ")\n"
                            "Available Slots : " + to_string(availableSlots) + " bike(s)\n", true);

                        int quantity = 0, firstID = 0;
                        if (!Util::promptNumber("Enter amount of bikes to add (1 - " + to_string(availableSlots) + ", or 0 to cancel): ",
                                                quantity, 1, availableSlots,
                                                "Quantity must be between 1 and " + to_string(availableSlots) + " slot(s).")) continue;
                        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                        if (!Util::runQuery(firstID, "Failed to insert bikes", Query::insertBikes, db, modelPage.id, locationID, quantity)) continue;
                        if (firstID <= 0) {
                            Util::showMessage(firstID == -2
                                ? "[ERROR] Selected location no longer exists."
                                : ("[ERROR] Location no longer has enough free docking slots for " + to_string(quantity) + " bike(s)."));
                            continue;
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
                        listNeedsRefresh = true;
                        continue;
                    }
                    if (page.id <= 0 || page.rowIndex < 0) continue;

                    char cachedState = bikeList[page.rowIndex]["RawState"].at(0);
                    if (page.action == Util::PAGE_DELETE) {
                        if (!Util::fetchResult(detailResult, "[ERROR] Bike ID #" + to_string(page.id) + " no longer exists.",
                                               Query::getBikeDetails, db, page.id)) {
                            listNeedsRefresh = true;
                            continue;
                        }
                        char liveState = detailResult[0]["State"].at(0);
                        if (liveState != cachedState) listNeedsRefresh = true;
                        if (liveState != 'X' && liveState != 'I' && liveState != 'R' &&
                            !Util::runQuery(detailResult, "Failed to check repair ticket", Query::getActiveRepairForBike, db, page.id)) continue;
                        if (liveState == 'X' || liveState == 'I' || liveState == 'R' || !detailResult.empty()) {
                            Util::showMessage(liveState == 'X'
                                ? ("[INFO] Bike #" + to_string(page.id) + " is already disposed (X).")
                                : ("[ERROR] Bike #" + to_string(page.id) + (liveState == 'I'
                                    ? " is currently In Use ('I').\nPlease end or mark it stolen from Rental Management first."
                                    : string(liveState == 'R' ? " is currently Under Repair ('R')" : " has an open repair ticket")
                                      + ".\nPlease cancel or complete the active repair ticket first.")));
                        } else if (disposeBikePrompt(db, page.id, currentUserID)) {
                            listNeedsRefresh = true;
                        }
                        continue;
                    }

                    bool needsRefresh = true;
                    mysqlpp::StoreQueryResult stolenHistory;
                    while (true) {
                        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                        if (needsRefresh) {
                            if (!Util::fetchResult(detailResult, "[ERROR] Bike ID #" + to_string(page.id) + " no longer exists.",
                                                   Query::getBikeDetails, db, page.id)) {
                                listNeedsRefresh = true;
                                break;
                            }
                            stolenHistory.clear();
                            Util::runQuery(stolenHistory, "", db,
                                "SELECT COALESCE(DATE_FORMAT(r.EndTime, '%%Y-%%m-%%d %%H:%%i'), 'N/A') AS StolenDate, "
                                "u.Name AS RiderName, u.Username AS RiderUsername "
                                "FROM RENTAL r JOIN USER u ON r.UserID = u.UserID "
                                "WHERE r.BikeID = %0 AND r.IsStolen = 1 ORDER BY r.EndTime DESC, r.RentalID DESC;",
                                page.id);
                            needsRefresh = false;
                        }

                        const mysqlpp::Row& row = detailResult[0];
                        string modelName = string(row["ModelName"]);
                        char currentState = row["State"].at(0);
                        if (currentState != cachedState) listNeedsRefresh = true;

                        if (currentState == 'X') {
                            Util::showCard("Deleted Bike #" + to_string(page.id),
                                "Model:            " + modelName + "\n"
                                "Last Location:    " + string(row["LocationName"]) + "\n"
                                "State:            Disposed (X)\n"
                                "Deletion Date:    " + string(row["DeletionDate"]) + "\n"
                                "Deletion Reason:  " + string(row["DeletionReason"]) + "\n"
                                + formatStolenHistory(stolenHistory, ""),
                                55);
                            break;
                        }

                        if (currentState == 'S') {
                            const Util::MenuItem stolenItems[] = { { "Recover Bike", 1 }, { isAdmin ? "Dispose Bike Permanently" : "", 2 }, { "Return to Bike List", 3 } };
                            int stolenAction = Util::selectMenu("Stolen Bike #" + to_string(page.id), stolenItems, 55,
                                "  Model:          " + modelName + "\n"
                                "  Last Location:  " + string(row["LocationName"]) + "\n"
                                "  Last User:      " + string(row["LastUser"]) + "\n"
                                "  Stolen Date:    " + string(row["DeletionDate"]) + "\n"
                                + formatStolenHistory(stolenHistory, "  "));
                            if (stolenAction == 3) break;
                            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                            if (stolenAction == 1) {
                                string stationName;
                                int stationID = selectLocation(
                                    db, stationName, "Recover Bike #" + to_string(page.id) + " - Select Dock Location", true);
                                if (stationID <= 0) continue;
                                if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

                                const Util::MenuItem recoveryStates[] = {
                                    { "Available (A)", 'A' }, { "Low Battery (L)", 'L' }, { "Damaged (D)", 'D' }, { "Cancel", 0 }
                                };
                                char recoveredState = static_cast<char>(Util::selectMenu("Select Recovered Condition", recoveryStates, 55,
                                    "  Bike: #" + to_string(page.id) + " (" + modelName + ")\n"
                                    "  Dock: " + stationName + "\n"));
                                if (recoveredState == '\0') continue;
                                if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

                                int recovered = 0;
                                if (Util::confirm("Confirm Bike Recovery",
                                        "Bike        : #" + to_string(page.id) + " (" + modelName + ")\n"
                                        "Dock Station: " + stationName + "\n"
                                        "New State   : " + getStateDisplayName(recoveredState) + " (" + recoveredState + ")\n",
                                        "Recover Bike #" + to_string(page.id) + " to " + stationName
                                        + " as " + getStateDisplayName(recoveredState) + "? (y/n): ") &&
                                    Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole) &&
                                    Util::runQuery(recovered, "Recovery failed", Query::moveBikeToLocation, db, page.id, stationID, recoveredState)) {
                                    Util::showMessage(recovered > 0
                                        ? ("[SUCCESS] Bike #" + to_string(page.id) + " recovered to " + stationName
                                           + " (" + getStateDisplayName(recoveredState) + ")!")
                                        : (recovered < 0 ? locationSlotError(recovered, "dock location")
                                                         : ("[ERROR] Bike #" + to_string(page.id) + " is no longer marked as Stolen.")));
                                    if (recovered < 0) continue;
                                    listNeedsRefresh = true;
                                    break;
                                }
                            } else if (stolenAction == 2 && disposeBikePrompt(db, page.id, currentUserID)) {
                                listNeedsRefresh = true;
                                break;
                            }
                            continue;
                        }

                        if (currentState == 'I') {
                            Util::showCard("Bike In Use #" + to_string(page.id),
                                "Model:            " + modelName + "\n"
                                "Pick-up Location: " + string(row["LocationName"]) + "\n"
                                "Current State:    In Use (I)\n"
                                "Current Rider:    " + string(row["LastUser"]) + "\n"
                                + formatStolenHistory(stolenHistory, "")
                                + "\n[INFO] To force return or mark this bike stolen, use Rental Management.\n",
                                62);
                            break;
                        }

                        mysqlpp::StoreQueryResult repairResult;
                        if (!Util::runQuery(repairResult, "Failed to load repair ticket", Query::getActiveRepairForBike, db, page.id)) break;
                        int repairID = repairResult.empty() ? 0 : static_cast<int>(repairResult[0]["RepairID"]);
                        string bikeHeader = "  Model:            " + modelName + "\n"
                                          + "  Current Location: " + string(row["LocationName"]) + "\n"
                                          + "  Current State:    " + getStateDisplayName(currentState) + " (" + currentState + ")\n";

                        if (currentState == 'R' || repairID > 0) {
                            if (repairID > 0) {
                                const mysqlpp::Row& ticket = repairResult[0];
                                bikeHeader += "  Repair Ticket:    #" + to_string(repairID) + "\n"
                                            + "  Assigned Staff:   " + string(ticket["StaffName"])
                                            + " (" + string(ticket["StaffUsername"]) + ")\n"
                                            + "  Date Reported:    " + string(ticket["DateReported"]) + "\n"
                                            + "  Reported Issue:   " + string(ticket["Description"]) + "\n"
                                            + "  Repair Cost:      "
                                            + (ticket["RepairCost"].is_null()
                                                ? "Not entered yet"
                                                : ("RM " + Util::formatNumber(static_cast<double>(ticket["RepairCost"])))) + "\n";
                            } else {
                                bikeHeader += "  Assigned Staff:   Unassigned\n";
                            }
                            bikeHeader += formatStolenHistory(stolenHistory, "  ");

                            const Util::MenuItem repairItems[] = {
                                { (isAdmin || (repairID > 0 && static_cast<int>(repairResult[0]["UserID"]) == currentUserID))
                                    ? (currentState == 'R' ? "Cancel Repair (Return to Damaged)" : "Cancel Open Repair Ticket") : "", 1 },
                                { "Return to Bike List", 2 }
                            };

                            if (Util::selectMenu((currentState == 'R' ? "Bike Under Repair #" : "Bike With Open Repair #") + to_string(page.id),
                                                 repairItems, 64, bikeHeader) != 1) break;
                            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                            bool cancelled = false;
                            if (Util::confirm("Cancel Repair Confirmation",
                                    "Bike    : #" + to_string(page.id) + " (" + modelName + ")\n"
                                    "Location: " + string(row["LocationName"]) + "\n"
                                    + (repairID > 0 ? ("Ticket  : #" + to_string(repairID) + " (" + string(repairResult[0]["StaffName"]) + ")\n") : ""),
                                    "Cancel repair for Bike #" + to_string(page.id)
                                    + (currentState == 'R' ? " and return it to Damaged ('D')" : "") + "? (y/n): ") &&
                                Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole) &&
                                Util::runQuery(cancelled, "Failed to cancel repair", Query::finishRepair, db, repairID, page.id, false)) {
                                Util::showMessage(cancelled
                                    ? (currentState == 'R'
                                        ? ("[SUCCESS] Repair cancelled. Bike #" + to_string(page.id) + " is now Damaged ('D').")
                                        : ("[SUCCESS] Open repair ticket cancelled for Bike #" + to_string(page.id) + "."))
                                    : "[ERROR] Repair ticket or bike state changed externally.");
                                needsRefresh = listNeedsRefresh = true;
                            }
                            continue;
                        }

                        const Util::MenuItem bikeItems[] = { { "Change Location", 1 }, { "Change Bike State", 2 }, { isAdmin ? "Delete Bike" : "", 3 }, { "Return to Bike List", 4 } };

                        int action = Util::selectMenu("Selected Bike #" + to_string(page.id), bikeItems, 62,
                            bikeHeader + formatStolenHistory(stolenHistory, "  "));
                        if (action == 4) break;
                        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

                        if (action == 1) {
                            string newLocationName;
                            int newLocationID = selectLocation(
                                db, newLocationName, "Relocate Bike #" + to_string(page.id), true);
                            if (newLocationID <= 0) continue;
                            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                            if (newLocationID == static_cast<int>(row["LocationID"])) {
                                Util::showMessage("[INFO] Bike #" + to_string(page.id) + " is already at " + newLocationName + ".");
                                needsRefresh = true;
                                continue;
                            }
                            int relocated = 0;
                            if (Util::runQuery(relocated, "Location update failed", Query::moveBikeToLocation, db, page.id, newLocationID, '\0')) {
                                Util::showMessage(relocated > 0
                                    ? ("[SUCCESS] Bike #" + to_string(page.id) + " relocated to " + newLocationName + "!")
                                    : (relocated < 0
                                        ? locationSlotError(relocated)
                                        : ("[ERROR] Bike #" + to_string(page.id) + " cannot be relocated (state changed externally or open repair exists).")));
                                needsRefresh = listNeedsRefresh = true;
                            }
                        } else if (action == 2) {
                            const Util::MenuItem stateItems[] = {
                                { "Available (A)", 'A' }, { "Low Battery (L)", 'L' }, { "Charging (C)", 'C' },
                                { "Damaged (D)", 'D' }, { "Stolen (S)", 'S' }, { "Cancel", 0 }
                            };
                            char newState = static_cast<char>(Util::selectMenu("Change State - Bike #" + to_string(page.id), stateItems, 55,
                                "  Current State: " + getStateDisplayName(currentState) + " (" + currentState + ")\n"));
                            if (newState == '\0' || newState == currentState) continue;
                            if (newState == 'S' && !Util::confirm("Mark Bike Stolen",
                                    "Bike    : #" + to_string(page.id) + " (" + modelName + ")\n"
                                    "Location: " + string(row["LocationName"]) + "\n",
                                    "Are you sure you want to mark Bike #" + to_string(page.id) + " as Stolen (S)? (y/n): ")) {
                                continue;
                            }
                            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                            bool updated = false;
                            if (Util::runQuery(updated, "State update failed", Query::updateBikeState, db, page.id, newState, string())) {
                                Util::showMessage(updated
                                    ? ("[SUCCESS] Bike #" + to_string(page.id)
                                       + (newState == 'S' ? " marked as Stolen (S)."
                                                          : (" state updated to " + getStateDisplayName(newState) + "!")))
                                    : ("[ERROR] Bike #" + to_string(page.id) + " cannot be updated (state changed externally or open repair exists)."));
                                needsRefresh = listNeedsRefresh = true;
                                if (updated && newState == 'S') break;
                            }
                        } else if (action == 3 && disposeBikePrompt(db, page.id, currentUserID)) {
                            listNeedsRefresh = true;
                            break;
                        }
                    }
                }
                break;
            }
            case 2: chargeBike(); break;
            case 3: repairBike(); break;
            case 4: case 5: manageCatalog(choice == 5); break;
        }
    }
}
