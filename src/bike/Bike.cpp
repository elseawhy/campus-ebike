#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"

using namespace std;

static string formatFleetCell(const string& label, int count, int width = 26) {
    return Util::pad("- " + label + ": " + to_string(count) + (count == 1 ? " bike" : " bikes"), width);
}

static bool disposeBikePrompt(Database& db, int bikeID, int currentUserID) {
    string bikeIDText = to_string(bikeID), reason = Util::promptReasonConfirm("Dispose Bike #" + bikeIDText,
        "WARNING: Disposing a bike will permanently remove it from active service (X).",
        "Enter reason for disposal (or 0 to cancel): ", "Are you sure you want to permanently dispose Bike #" + bikeIDText + "? (y/n): ");
    if (reason.empty() || !Util::verifySession(db, currentUserID, 'A')) return false;
    bool disposed = false;
    if (!Util::runQuery(disposed, "Disposal failed", Query::updateBikeState, db, bikeID, 'X', reason)) return false;
    Util::showMessage(disposed ? ("[SUCCESS] Bike #" + bikeIDText + " permanently removed from active service (X).")
                               : ("[ERROR] Bike #" + bikeIDText + " could not be disposed (it may now be in use, under repair, or already disposed)."));
    return true;
}

static string formatStolenHistory(const mysqlpp::StoreQueryResult& stolenHistory, const string& indent) {
    if (stolenHistory.empty()) return "";
    string text = indent + "Stolen History (" + to_string(stolenHistory.size()) + "):\n";
    size_t shownCount = (stolenHistory.size() < 5) ? stolenHistory.size() : 5;
    for (size_t index = 0; index < shownCount; ++index)
        text += indent + "  - " + string(stolenHistory[index]["StolenDate"]) + " | " + string(stolenHistory[index]["RiderName"])
              + " (" + string(stolenHistory[index]["RiderUsername"]) + ")\n";
    if (stolenHistory.size() > shownCount) text += indent + "  ... and " + to_string(stolenHistory.size() - shownCount) + " more incident(s)\n";
    return text;
}

void BikeManagement::menu(Database& db, int currentUserID, char currentRole) {
    while (true) {
        if (!Util::verifySession(db, currentUserID, currentRole)) return;
        BikeDashboardStats stats;
        if (!Util::runQuery(stats, "Failed to load fleet stats", Query::getBikeDashboardStats, db, currentUserID)) return;

        bool isAdmin = (currentRole == 'A');
        const Util::MenuItem items[] = {
            { "Manage Bikes", 1 }, { "Charge Bike", 2 },
            { stats.activeRepairBikeID > 0 ? ("Active Repair (Bike #" + to_string(stats.activeRepairBikeID) + ")") : "Repair Bike", 3 },
            { isAdmin ? "Manage Models" : "View Bike Models", 4 }, { isAdmin ? "Manage Locations" : "View Locations", 5 }, { "Return to Main Menu", 6 }
        };

        int choice = Util::selectMenu("Bike Management", items, 75,
            " Total Inventory: " + to_string(stats.totalBikes) + " Bikes across " + to_string(stats.totalLocations) + " Locations (" + to_string(stats.totalCapacity) + " Docking Slots)\n"
            + string(75, '-') + "\n  [READY TO RIDE]           [BIKE HEALTH]             [MAINTENANCE]\n"
            + "  " + formatFleetCell("Available", stats.availableCount) + formatFleetCell("Low Battery", stats.lowBatteryCount) + formatFleetCell("Damaged", stats.damagedCount, 20) + "\n"
            + "  " + formatFleetCell("In Use", stats.inUseCount) + formatFleetCell("Charging", stats.chargingCount) + formatFleetCell("Under Repair", stats.repairCount, 20) + "\n"
            + string(54, ' ') + formatFleetCell("Stolen", stats.stolenCount, 20) + "\n"
            + (stats.activeRepairBikeID > 0 ? (string(75, '-') + "\n Notice: You have an ongoing repair ticket for Bike #" + to_string(stats.activeRepairBikeID) + "!\n")
                : (stats.totalBikes + stats.stolenCount + stats.disposedCount == 0
                    ? (string(75, '-') + "\n Notice: No bikes currently in the system. Select 'Manage Bikes' and press [A] to add bikes.\n") : "")));
        if (choice == 6 || !Util::verifySession(db, currentUserID, currentRole)) return;

        switch (choice) {
            case 1: {
                mysqlpp::StoreQueryResult bikeList;
                bool listNeedsRefresh = true;
                while (true) {
                    if (!Util::verifySession(db, currentUserID, currentRole)) return;
                    Util::PageChoice page = Util::paginate(listNeedsRefresh, bikeList,
                        { "MANAGE BIKES", "Update", 4, "No bikes in the system. Press [A] to add bikes.", true, isAdmin }, Query::getBikes, db, 0, isAdmin);
                    if (page.action == Util::PAGE_CANCEL) break;
                    if (!Util::verifySession(db, currentUserID, currentRole)) return;
                    mysqlpp::StoreQueryResult detailResult;
                    if (page.action == Util::PAGE_ADD) {
                        string locationName;
                        int availableSlots = 0, locationID = selectLocation(db, locationName, "Add Bike(s) - Select Location", true, &availableSlots);
                        if (locationID <= 0) continue;
                        if (!Util::verifySession(db, currentUserID, currentRole)) return;

                        Util::PageChoice modelPage = Util::paginate(detailResult,
                            { "Add Bike(s) - Select Model", "Select Model", 4, "No bike models currently in the system.", false, false, "Add", true }, Query::getModelsWithRates, db);
                        if (modelPage.id <= 0 || modelPage.rowIndex < 0) continue;
                        if (!Util::verifySession(db, currentUserID, currentRole)) return;
                        string modelName = string(detailResult[modelPage.rowIndex]["Model Name"]);

                        Util::printHeader("Add Bike(s) - Quantity", 60, '=',
                            "Location        : " + locationName + "\nModel           : " + modelName + " (ID #" + to_string(modelPage.id)
                            + ")\nAvailable Slots : " + to_string(availableSlots) + " bike(s)\n", true);

                        int quantity = 0, firstID = 0;
                        if (!Util::promptNumber("Enter amount of bikes to add (1 - " + to_string(availableSlots) + ", or 0 to cancel): ",
                                                quantity, 1, availableSlots, "Quantity must be between 1 and " + to_string(availableSlots) + " slot(s).")) continue;
                        if (!Util::verifySession(db, currentUserID, currentRole)) return;
                        if (!Util::runQuery(firstID, "Failed to insert bikes", Query::insertBikes, db, modelPage.id, locationID, quantity)) continue;
                        if (firstID <= 0)
                            Util::showMessage(firstID == -2 ? "[ERROR] Selected location no longer exists." : ("[ERROR] Location no longer has enough free docking slots for " + to_string(quantity) + " bike(s)."));
                        else {
                            Util::showCard("Bikes Successfully Added",
                                "[SUCCESS] " + to_string(quantity) + " new bike(s) successfully added to the fleet!\n" + string(60, '-') + "\n"
                                + "Location     : " + locationName + " (ID #" + to_string(locationID) + ")\nModel        : " + modelName + " (ID #" + to_string(modelPage.id) + ")\n"
                                + "Quantity     : " + to_string(quantity) + " bike(s)\n"
                                + (quantity == 1 ? ("New Bike ID  : #" + to_string(firstID) + "\n") : ("Starting ID  : #" + to_string(firstID) + " (" + to_string(quantity) + " bikes added)\n"))
                                + "Initial State: Available (A)\n");
                            listNeedsRefresh = true;
                        }
                        continue;
                    }
                    if (page.id <= 0 || page.rowIndex < 0) continue;

                    string bikeIDText = to_string(page.id);
                    char cachedState = bikeList[page.rowIndex]["RawState"].at(0);
                    if (page.action == Util::PAGE_DELETE) {
                        if (!Util::fetchResult(detailResult, "[ERROR] Bike ID #" + bikeIDText + " no longer exists.", Query::getBikeDetails, db, page.id)) {
                            listNeedsRefresh = true;
                            continue;
                        }
                        char liveState = detailResult[0]["State"].at(0);
                        if (liveState != cachedState) listNeedsRefresh = true;
                        if (liveState != 'X' && liveState != 'I' && liveState != 'R' && !Util::runQuery(detailResult, "Failed to check repair ticket", Query::getActiveRepair, db, page.id, false)) continue;
                        if (liveState == 'X' || liveState == 'I' || liveState == 'R' || !detailResult.empty())
                            Util::showMessage(liveState == 'X' ? ("[INFO] Bike #" + bikeIDText + " is already disposed (X).")
                                : ("[ERROR] Bike #" + bikeIDText + (liveState == 'I'
                                    ? " is currently In Use ('I').\nPlease end or mark it stolen from Rental Management first."
                                    : string(liveState == 'R' ? " is currently Under Repair ('R')" : " has an open repair ticket") + ".\nPlease cancel or complete the active repair ticket first.")));
                        else if (disposeBikePrompt(db, page.id, currentUserID)) listNeedsRefresh = true;
                        continue;
                    }

                    bool needsRefresh = true;
                    mysqlpp::StoreQueryResult stolenHistory;
                    while (true) {
                        if (!Util::verifySession(db, currentUserID, currentRole)) return;
                        if (needsRefresh) {
                            if (!Util::fetchResult(detailResult, "[ERROR] Bike ID #" + bikeIDText + " no longer exists.", Query::getBikeDetails, db, page.id)) {
                                listNeedsRefresh = true;
                                break;
                            }
                            stolenHistory.clear();
                            Util::runQuery(stolenHistory, "", db,
                                "SELECT COALESCE(DATE_FORMAT(r.EndTime, '%%Y-%%m-%%d %%H:%%i'), 'N/A') AS StolenDate, u.Name AS RiderName, u.Username AS RiderUsername "
                                "FROM RENTAL r JOIN USER u ON r.UserID = u.UserID WHERE r.BikeID = %0 AND r.IsStolen = 1 ORDER BY r.EndTime DESC, r.RentalID DESC;", page.id);
                            needsRefresh = false;
                        }

                        const mysqlpp::Row& row = detailResult[0];
                        string modelName = string(row["ModelName"]), locationName = string(row["LocationName"]);
                        char currentState = row["State"].at(0);
                        if (currentState != cachedState) listNeedsRefresh = true;

                        if (currentState == 'X') {
                            Util::showCard("Deleted Bike #" + bikeIDText,
                                "Model:            " + modelName + "\nLast Location:    " + locationName + "\nState:            Disposed (X)\n"
                                "Deletion Date:    " + string(row["DeletionDate"]) + "\nDeletion Reason:  " + string(row["DeletionReason"]) + "\n"
                                + formatStolenHistory(stolenHistory, ""), 55);
                            break;
                        }

                        if (currentState == 'S') {
                            const Util::MenuItem stolenItems[] = { { "Recover Bike", 1 }, { isAdmin ? "Dispose Bike Permanently" : "", 2 }, { "Return to Bike List", 3 } };
                            int stolenAction = Util::selectMenu("Stolen Bike #" + bikeIDText, stolenItems, 55,
                                "  Model:          " + modelName + "\n  Last Location:  " + locationName + "\n  Last User:      " + string(row["LastUser"])
                                + "\n  Stolen Date:    " + string(row["DeletionDate"]) + "\n" + formatStolenHistory(stolenHistory, "  "));
                            if (stolenAction == 3) break;
                            if (!Util::verifySession(db, currentUserID, currentRole)) return;
                            if (stolenAction == 1) {
                                int stationID = selectLocation(db, locationName, "Recover Bike #" + bikeIDText + " - Select Dock Location", true), recovered = 0;
                                if (stationID <= 0) continue;
                                if (!Util::verifySession(db, currentUserID, currentRole)) return;

                                const Util::MenuItem recoveryStates[] = { { "Available (A)", 'A' }, { "Low Battery (L)", 'L' }, { "Damaged (D)", 'D' }, { "Cancel", 0 } };
                                char recoveredState = static_cast<char>(Util::selectMenu("Select Recovered Condition", recoveryStates, 55,
                                    "  Bike: #" + bikeIDText + " (" + modelName + ")\n  Dock: " + locationName + "\n"));
                                if (recoveredState == '\0') continue;
                                if (!Util::verifySession(db, currentUserID, currentRole)) return;

                                if (Util::confirm("Confirm Bike Recovery",
                                        "Bike        : #" + bikeIDText + " (" + modelName + ")\nDock Station: " + locationName
                                        + "\nNew State   : " + getStateDisplayName(recoveredState) + " (" + recoveredState + ")\n",
                                        "Recover Bike #" + bikeIDText + " to " + locationName + " as " + getStateDisplayName(recoveredState) + "? (y/n): ") &&
                                    Util::verifySession(db, currentUserID, currentRole) &&
                                    Util::runQuery(recovered, "Recovery failed", Query::moveBikeToLocation, db, page.id, stationID, recoveredState)) {
                                    Util::showMessage(recovered > 0 ? ("[SUCCESS] Bike #" + bikeIDText + " recovered to " + locationName + " (" + getStateDisplayName(recoveredState) + ")!")
                                        : (recovered < 0 ? locationSlotError(recovered, "dock location") : ("[ERROR] Bike #" + bikeIDText + " is no longer marked as Stolen.")));
                                    if (recovered < 0) continue;
                                    listNeedsRefresh = true; break;
                                }
                            } else if (disposeBikePrompt(db, page.id, currentUserID)) {
                                listNeedsRefresh = true;
                                break;
                            }
                            continue;
                        }

                        if (currentState == 'I') {
                            Util::showCard("Bike In Use #" + bikeIDText,
                                "Model:            " + modelName + "\nPick-up Location: " + locationName + "\nCurrent State:    In Use (I)\nCurrent Rider:    " + string(row["LastUser"]) + "\n"
                                + formatStolenHistory(stolenHistory, "") + "\n[INFO] To force return or mark this bike stolen, use Rental Management.\n", 62);
                            break;
                        }

                        mysqlpp::StoreQueryResult repairResult;
                        if (!Util::runQuery(repairResult, "Failed to load repair ticket", Query::getActiveRepair, db, page.id, false)) break;
                        int repairID = repairResult.empty() ? 0 : static_cast<int>(repairResult[0]["RepairID"]);
                        string bikeHeader = "  Model:            " + modelName + "\n  Current Location: " + locationName
                                          + "\n  Current State:    " + getStateDisplayName(currentState) + " (" + currentState + ")\n";

                        if (currentState == 'R' || repairID > 0) {
                            if (repairID > 0) {
                                const mysqlpp::Row& ticket = repairResult[0];
                                bikeHeader += "  Repair Ticket:    #" + to_string(repairID) + "\n  Assigned Staff:   " + string(ticket["StaffName"]) + " (" + string(ticket["StaffUsername"]) + ")\n"
                                            + "  Date Reported:    " + string(ticket["DateReported"]) + "\n  Reported Issue:   " + string(ticket["Description"]) + "\n  Repair Cost:      "
                                            + (ticket["RepairCost"].is_null() ? "Not entered yet" : ("RM " + Util::formatNumber(static_cast<double>(ticket["RepairCost"])))) + "\n";
                            } else bikeHeader += "  Assigned Staff:   Unassigned\n";
                            bikeHeader += formatStolenHistory(stolenHistory, "  ");

                            const Util::MenuItem repairItems[] = {
                                { (isAdmin || (repairID > 0 && static_cast<int>(repairResult[0]["UserID"]) == currentUserID)) ? (currentState == 'R' ? "Cancel Repair (Return to Damaged)" : "Cancel Open Repair Ticket") : "", 1 }, { "Return to Bike List", 2 }
                            };

                            if (Util::selectMenu((currentState == 'R' ? "Bike Under Repair #" : "Bike With Open Repair #") + bikeIDText, repairItems, 64, bikeHeader) != 1) break;
                            if (!Util::verifySession(db, currentUserID, currentRole)) return;
                            if (bool cancelled = false; Util::confirm("Cancel Repair Confirmation",
                                    "Bike    : #" + bikeIDText + " (" + modelName + ")\nLocation: " + locationName + "\n"
                                    + (repairID > 0 ? ("Ticket  : #" + to_string(repairID) + " (" + string(repairResult[0]["StaffName"]) + ")\n") : ""),
                                    "Cancel repair for Bike #" + bikeIDText + (currentState == 'R' ? " and return it to Damaged ('D')" : "") + "? (y/n): ") &&
                                Util::verifySession(db, currentUserID, currentRole) &&
                                Util::runQuery(cancelled, "Failed to cancel repair", Query::finishRepair, db, repairID, page.id, false)) {
                                Util::showMessage(cancelled
                                    ? (currentState == 'R' ? ("[SUCCESS] Repair cancelled. Bike #" + bikeIDText + " is now Damaged ('D').") : ("[SUCCESS] Open repair ticket cancelled for Bike #" + bikeIDText + "."))
                                    : "[ERROR] Repair ticket or bike state changed externally.");
                                needsRefresh = listNeedsRefresh = true;
                            }
                            continue;
                        }

                        const Util::MenuItem bikeItems[] = { { "Change Location", 1 }, { "Change Bike State", 2 }, { isAdmin ? "Delete Bike" : "", 3 }, { "Return to Bike List", 4 } };

                        int action = Util::selectMenu("Selected Bike #" + bikeIDText, bikeItems, 62, bikeHeader + formatStolenHistory(stolenHistory, "  "));
                        if (action == 4) break;
                        if (!Util::verifySession(db, currentUserID, currentRole)) return;

                        if (action == 1) {
                            int newLocationID = selectLocation(db, locationName, "Relocate Bike #" + bikeIDText, true), relocated = 0;
                            if (newLocationID <= 0) continue;
                            if (!Util::verifySession(db, currentUserID, currentRole)) return;
                            if (newLocationID == static_cast<int>(row["LocationID"])) {
                                Util::showMessage("[INFO] Bike #" + bikeIDText + " is already at " + locationName + ".");
                                needsRefresh = true;
                            } else if (Util::runQuery(relocated, "Location update failed", Query::moveBikeToLocation, db, page.id, newLocationID, '\0')) {
                                Util::showMessage(relocated > 0 ? ("[SUCCESS] Bike #" + bikeIDText + " relocated to " + locationName + "!")
                                    : (relocated < 0 ? locationSlotError(relocated) : ("[ERROR] Bike #" + bikeIDText + " cannot be relocated (state changed externally or open repair exists).")));
                                needsRefresh = listNeedsRefresh = true;
                            }
                        } else if (action == 2) {
                            const Util::MenuItem stateItems[] = { { "Available (A)", 'A' }, { "Low Battery (L)", 'L' }, { "Charging (C)", 'C' }, { "Damaged (D)", 'D' }, { "Stolen (S)", 'S' }, { "Cancel", 0 } };
                            char newState = static_cast<char>(Util::selectMenu("Change State - Bike #" + bikeIDText, stateItems, 55,
                                "  Current State: " + getStateDisplayName(currentState) + " (" + currentState + ")\n"));
                            if (newState == '\0' || newState == currentState) continue;
                            if (newState == 'S' && !Util::confirm("Mark Bike Stolen", "Bike    : #" + bikeIDText + " (" + modelName + ")\nLocation: " + locationName + "\n",
                                    "Are you sure you want to mark Bike #" + bikeIDText + " as Stolen (S)? (y/n): ")) continue;
                            if (!Util::verifySession(db, currentUserID, currentRole)) return;
                            if (bool updated = false; Util::runQuery(updated, "State update failed", Query::updateBikeState, db, page.id, newState, string())) {
                                Util::showMessage(updated ? ("[SUCCESS] Bike #" + bikeIDText + (newState == 'S' ? " marked as Stolen (S)." : (" state updated to " + getStateDisplayName(newState) + "!")))
                                    : ("[ERROR] Bike #" + bikeIDText + " cannot be updated (state changed externally or open repair exists)."));
                                needsRefresh = listNeedsRefresh = true;
                                if (updated && newState == 'S') break;
                            }
                        } else if (disposeBikePrompt(db, page.id, currentUserID)) {
                            listNeedsRefresh = true;
                            break;
                        }
                    }
                }
                break;
            }
            case 2: chargeBike(db, currentUserID, currentRole); break;
            case 3: repairBike(db, currentUserID, currentRole); break;
            case 4: case 5: manageCatalog(db, currentUserID, currentRole, choice == 5); break;
        }
    }
}
