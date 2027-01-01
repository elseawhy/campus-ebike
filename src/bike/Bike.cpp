#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"

using namespace std;

static mysqlpp::StoreQueryResult getBikeDetails(int bikeID) {
    return Database::query(R"(SELECT m.ModelName, b.LocationID, l.LocationName, b.State,
              COALESCE(DATE_FORMAT(b.DeletionDate, '%%Y-%%m-%%d %%H:%%i'), 'N/A') AS DeletionDate, COALESCE(b.DeletionReason, 'N/A') AS DeletionReason,
              COALESCE((SELECT u.Name FROM RENTAL r JOIN USER u ON r.UserID = u.UserID WHERE r.BikeID = b.BikeID ORDER BY r.StartTime DESC, r.RentalID DESC LIMIT 1), 'N/A') AS LastUser
              FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID JOIN LOCATION l ON b.LocationID = l.LocationID WHERE b.BikeID = %0;)", bikeID);
}

static int insertBikes(int modelID, int locationID, int quantity) {
    int slotStatus = Query::checkLocationCapacity(locationID, quantity), firstID = 0;
    if (slotStatus < 0) return slotStatus;

    string row = "(" + to_string(modelID) + ", " + to_string(locationID) + ", 'A')";
    for (int offset = 0; offset < quantity; offset += 500) {
        string sql = "INSERT INTO BIKE (ModelID, LocationID, State) VALUES ";
        for (int index = 0; index < 500 && offset + index < quantity; ++index)
            sql += (index > 0 ? ", " : "") + row;
        int insertedID = static_cast<int>(Database::execute(sql + ";").insert_id());
        if (offset == 0) firstID = insertedID;
    }
    return firstID;
}

static int moveBikeToLocation(int bikeID, int locationID, char recoveredState) {
    int slotStatus = Query::checkLocationCapacity(locationID);
    if (slotStatus < 0) return slotStatus;
    return ((recoveredState != '\0')
            ? Database::execute("UPDATE BIKE SET State = %0q, LocationID = %1, DeletionReason = NULL, DeletionDate = NULL WHERE BikeID = %2 AND State = 'S';",
                         recoveredState, locationID, bikeID)
            : Database::execute(R"(UPDATE BIKE SET LocationID = %0 WHERE BikeID = %1 AND LocationID != %0 AND State NOT IN ('I', 'R', 'S', 'X')
                         AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %1 AND DateFixed IS NULL);)",
                         locationID, bikeID)).rows() > 0;
}

static string formatFleetCell(const string& label, int count, int width = 26) {
    return Util::pad("- " + label + ": " + to_string(count) + (count == 1 ? " bike" : " bikes"), width);
}

static bool disposeBikePrompt(int bikeID) {
    string bikeIDText = to_string(bikeID), reason = Util::promptReasonConfirm("Dispose Bike #" + bikeIDText,
        "WARNING: Disposing a bike will permanently remove it from active service (X).",
        "Are you sure you want to permanently dispose Bike #" + bikeIDText + "? (y/n): ");

    bool disposed = false;
    if (reason.empty() || !verifySession('A') || !runQuery(disposed, "Disposal failed",
            R"(UPDATE BIKE SET State = 'X', DeletionReason = %0q, DeletionDate = NOW()
            WHERE BikeID = %1 AND State NOT IN ('I', 'R', 'X')
            AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %1 AND DateFixed IS NULL);)", reason, bikeID)) return false;
    Util::showMessage(disposed ? ("[SUCCESS] Bike #" + bikeIDText + " permanently removed from active service (X).")
                               : ("[ERROR] Bike #" + bikeIDText + " could not be disposed (it may now be in use, under repair, or already disposed)."));
    return true;
}

static string formatStolenHistory(const mysqlpp::StoreQueryResult& stolenHistory, const string& indent = "  ") {
    if (stolenHistory.empty()) return "";
    string text = indent + "Stolen History (" + to_string(stolenHistory.size()) + "):\n";
    for (size_t index = 0; index < stolenHistory.size() && index < 5; ++index)
        text += indent + "  - " + string(stolenHistory[index]["StolenDate"]) + " | " + string(stolenHistory[index]["RiderName"])
              + " (" + string(stolenHistory[index]["RiderUsername"]) + ")\n";
    if (stolenHistory.size() > 5) text += indent + "  ... and " + to_string(stolenHistory.size() - 5) + " more incident(s)\n";
    return text;
}

void BikeManagement::menu() {
    while (verifySession(Database::currentRole)) {
        mysqlpp::StoreQueryResult statsResult;
        if (!runQuery(statsResult, "Failed to load fleet stats", Query::getBikeDashboardStats)) return;
        const mysqlpp::Row& stats = statsResult[0];
        int activeRepairBikeID = stats["ActiveRepairBikeID"];

        bool isAdmin = (Database::currentRole == 'A');
        int choice = Util::selectMenu("Bike Management", {
            { 1, "Manage Bikes" }, { 2, "Charge Bike" },
            { 3, activeRepairBikeID > 0 ? ("Active Repair (Bike #" + to_string(activeRepairBikeID) + ")") : "Repair Bike" },
            { 4, isAdmin ? "Manage Models" : "View Bike Models" }, { 5, isAdmin ? "Manage Locations" : "View Locations" }
        }, 75,
            " Total Inventory: " + string(stats["TotalBikes"]) + " Bikes across " + string(stats["TotalLocations"]) + " Locations (" + string(stats["TotalCapacity"]) + " Docking Slots)\n"
            + string(75, '-') + "\n  [READY TO RIDE]           [BIKE HEALTH]             [MAINTENANCE]\n"
            + "  " + formatFleetCell("Available", stats["AvailableCount"]) + formatFleetCell("Low Battery", stats["LowBatteryCount"]) + formatFleetCell("Damaged", stats["DamagedCount"], 20) + "\n"
            + "  " + formatFleetCell("In Use", stats["InUseCount"]) + formatFleetCell("Charging", stats["ChargingCount"]) + formatFleetCell("Under Repair", stats["RepairCount"], 20) + "\n"
            + string(54, ' ') + formatFleetCell("Stolen", stats["StolenCount"], 20) + "\n"
            + (activeRepairBikeID > 0 ? (string(75, '-') + "\n Notice: You have an ongoing repair ticket for Bike #" + to_string(activeRepairBikeID) + "!\n")
                : (static_cast<int>(stats["TotalBikes"]) + static_cast<int>(stats["StolenCount"]) + static_cast<int>(stats["DisposedCount"]) == 0
                    ? (string(75, '-') + "\n Notice: No bikes currently in the system. Select 'Manage Bikes' and press [A] to add bikes.\n") : "")));
        if (choice == 0) return;
        else if (choice == 2) chargeBike();
        else if (choice == 3) repairBike();
        else if (choice >= 4) manageCatalog(choice == 5);
        else {
            mysqlpp::StoreQueryResult bikeList, detailResult, stolenHistory, repairResult;
            for (bool listNeedsRefresh = true; ; ) {
                if (!verifySession(Database::currentRole)) return;
                Util::PageChoice page = paginate(listNeedsRefresh, bikeList,
                    { "MANAGE BIKES", "Update", 4, "No bikes in the system. Press [A] to add bikes.", "Add", isAdmin },
                    R"(SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', l.LocationName AS 'Current Location',
                    CASE b.State WHEN 'A' THEN 'Available' WHEN 'I' THEN 'In Use' WHEN 'L' THEN 'Low Battery' WHEN 'C' THEN 'Charging'
                    WHEN 'D' THEN 'Damaged' WHEN 'R' THEN 'Under Repair' WHEN 'S' THEN 'Stolen' WHEN 'X' THEN 'Disposed' ELSE b.State END AS 'State',
                    b.State AS RawState FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID JOIN LOCATION l ON b.LocationID = l.LocationID
                    WHERE (%0 OR b.State != 'X') ORDER BY CASE WHEN b.State = 'X' THEN 2 WHEN b.State = 'S' THEN 1 ELSE 0 END, b.BikeID ASC;)", isAdmin ? 1 : 0);
                if (page.action == Util::PAGE_CANCEL) break;
                else if (!verifySession(Database::currentRole)) return;
                else if (page.action == Util::PAGE_ADD) {
                    string locationName;
                    int availableSlots = 0, quantity = 0, firstID = 0, locationID = selectLocation(locationName, "Add Bike(s) - Select Location", &availableSlots);
                    if (locationID <= 0) continue;
                    if (!verifySession(Database::currentRole)) return;

                    Util::PageChoice modelPage = paginate(detailResult,
                        { "Add Bike(s) - Select Model", "Select Model", -4, "No bike models currently in the system." }, Query::getModelsWithRates);
                    if (modelPage.id <= 0 || modelPage.rowIndex < 0) continue;
                    if (!verifySession(Database::currentRole)) return;

                    string modelName = string(detailResult[modelPage.rowIndex]["Model Name"]);
                    Util::printHeader("Add Bike(s) - Quantity", 60,
                        "Location        : " + locationName + "\nModel           : " + modelName + " (ID #" + to_string(modelPage.id)
                        + ")\nAvailable Slots : " + to_string(availableSlots) + " bike(s)\n");
                    if (!Util::promptNumber("Enter amount of bikes to add (1 - " + to_string(availableSlots) + ", or 0 to cancel): ",
                                            quantity, 1, availableSlots, "Quantity must be between 1 and " + to_string(availableSlots) + " slot(s).")) continue;
                    if (!verifySession(Database::currentRole)) return;

                    if (!runQuery<true>(firstID, "Failed to insert bikes", insertBikes, modelPage.id, locationID, quantity)) continue;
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
                } else if (page.id > 0 && page.rowIndex >= 0) {
                    string bikeIDText = to_string(page.id);
                    char cachedState = bikeList[page.rowIndex]["RawState"].at(0);
                    if (page.action == Util::PAGE_DELETE) {
                        if (!fetchResult(detailResult, "[ERROR] Bike ID #" + bikeIDText + " no longer exists.", getBikeDetails, page.id)) {
                            listNeedsRefresh = true;
                            continue;
                        }

                        char liveState = detailResult[0]["State"].at(0);
                        if (liveState != cachedState) listNeedsRefresh = true;
                        if (liveState != 'X' && liveState != 'I' && liveState != 'R' && !runQuery(detailResult, "Failed to check repair ticket", Query::getActiveRepair, page.id)) continue;
                        if (!detailResult.empty())
                            Util::showMessage(liveState == 'X' ? ("[INFO] Bike #" + bikeIDText + " is already disposed (X).")
                                : ("[ERROR] Bike #" + bikeIDText + (liveState == 'I'
                                    ? " is currently In Use ('I').\nPlease end or mark it stolen from Rental Management first."
                                    : string(liveState == 'R' ? " is currently Under Repair ('R')" : " has an open repair ticket") + ".\nPlease cancel or complete the active repair ticket first.")));
                        else if (disposeBikePrompt(page.id)) listNeedsRefresh = true;
                    } else for (bool needsRefresh = true; ; ) {
                        if (!verifySession(Database::currentRole)) return;
                        if (needsRefresh) {
                            if (!fetchResult(detailResult, "[ERROR] Bike ID #" + bikeIDText + " no longer exists.", getBikeDetails, page.id)) {
                                listNeedsRefresh = true;
                                break;
                            }
                            stolenHistory.clear();
                            runQuery(stolenHistory, "",
                                R"(SELECT COALESCE(DATE_FORMAT(r.EndTime, '%%Y-%%m-%%d %%H:%%i'), 'N/A') AS StolenDate, u.Name AS RiderName, u.Username AS RiderUsername
                                FROM RENTAL r JOIN USER u ON r.UserID = u.UserID WHERE r.BikeID = %0 AND r.IsStolen = 1 ORDER BY r.EndTime DESC, r.RentalID DESC;)", page.id);
                            needsRefresh = false;
                        }

                        const mysqlpp::Row& row = detailResult[0];
                        string modelName = string(row["ModelName"]), locationName = string(row["LocationName"]);
                        char currentState = row["State"].at(0);
                        if (currentState != cachedState) listNeedsRefresh = true;

                        if (currentState == 'X' || currentState == 'I') {
                            Util::showCard((currentState == 'X' ? "Deleted Bike #" : "Bike In Use #") + bikeIDText,
                                "Model:            " + modelName
                                + (currentState == 'X'
                                    ? ("\nLast Location:    " + locationName + "\nState:            Disposed (X)\nDeletion Date:    " + string(row["DeletionDate"]) + "\nDeletion Reason:  " + string(row["DeletionReason"]) + "\n")
                                    : ("\nPick-up Location: " + locationName + "\nCurrent State:    In Use (I)\nCurrent Rider:    " + string(row["LastUser"]) + "\n"))
                                + formatStolenHistory(stolenHistory, "")
                                + (currentState == 'I' ? "\n[INFO] To force return or mark this bike stolen, use Rental Management.\n" : ""),
                                currentState == 'X' ? 55 : 62);
                            break;
                        }

                        if (currentState == 'S') {
                            int stolenAction = Util::selectMenu("Stolen Bike #" + bikeIDText, { { 1, "Recover Bike" }, { 2, isAdmin ? "Dispose Bike Permanently" : "" } }, 55,
                                "  Model:          " + modelName + "\n  Last Location:  " + locationName + "\n  Last User:      " + string(row["LastUser"])
                                + "\n  Stolen Date:    " + string(row["DeletionDate"]) + "\n" + formatStolenHistory(stolenHistory));
                            if (stolenAction == 0) break;
                            else if (!verifySession(Database::currentRole)) return;
                            else if (stolenAction == 1) {
                                int dockLocationID = selectLocation(locationName, "Recover Bike #" + bikeIDText + " - Select Dock Location"), recoveryStatus = 0;
                                if (dockLocationID <= 0) continue;
                                else if (!verifySession(Database::currentRole)) return;

                                char recoveredState = static_cast<char>(Util::selectMenu("Select Recovered Condition",
                                    { { 'A', "Available (A)" }, { 'L', "Low Battery (L)" }, { 'D', "Damaged (D)" } }, 55,
                                    "  Bike: #" + bikeIDText + " (" + modelName + ")\n  Dock: " + locationName + "\n", "Cancel"));
                                if (recoveredState == '\0') continue;
                                else if (!verifySession(Database::currentRole)) return;
                                else if (Util::confirm("Confirm Bike Recovery",
                                        "Bike        : #" + bikeIDText + " (" + modelName + ")\nDock Station: " + locationName
                                        + "\nNew State   : " + getStateDisplayName(recoveredState) + " (" + recoveredState + ")\n",
                                        "Recover Bike #" + bikeIDText + " to " + locationName + " as " + getStateDisplayName(recoveredState) + "? (y/n): ") &&
                                    verifySession(Database::currentRole) &&
                                    runQuery<true>(recoveryStatus, "Recovery failed", moveBikeToLocation, page.id, dockLocationID, recoveredState)) {
                                    Util::showMessage(recoveryStatus > 0 ? ("[SUCCESS] Bike #" + bikeIDText + " recovered to " + locationName + " (" + getStateDisplayName(recoveredState) + ")!")
                                        : (recoveryStatus < 0 ? locationSlotError(recoveryStatus, "dock location") : ("[ERROR] Bike #" + bikeIDText + " is no longer marked as Stolen.")));
                                    if (recoveryStatus < 0) continue;
                                    listNeedsRefresh = true;
                                    break;
                                }
                            } else if (disposeBikePrompt(page.id)) {
                                listNeedsRefresh = true;
                                break;
                            }
                            continue;
                        }

                        if (!runQuery(repairResult, "Failed to load repair ticket", Query::getActiveRepair, page.id)) break;
                        int repairID = repairResult.empty() ? 0 : static_cast<int>(repairResult[0]["RepairID"]);
                        string bikeHeader = "  Model:            " + modelName + "\n  Current Location: " + locationName
                                          + "\n  Current State:    " + getStateDisplayName(currentState) + " (" + currentState + ")\n";

                        if (currentState == 'R' || repairID > 0) {
                            if (repairID > 0) {
                                const mysqlpp::Row& ticket = repairResult[0];
                                bikeHeader += "  Repair Ticket:    #" + to_string(repairID) + "\n  Assigned Staff:   " + string(ticket["StaffName"]) + " (" + string(ticket["StaffUsername"]) + ")\n"
                                            + "  Date Reported:    " + string(ticket["DateReported"]).substr(0, 16) + "\n  Reported Issue:   " + string(ticket["Description"]) + "\n  Repair Cost:      "
                                            + (ticket["RepairCost"].is_null() ? "Not entered yet" : ("RM " + Util::formatNumber(static_cast<double>(ticket["RepairCost"])))) + "\n";
                            } else bikeHeader += "  Assigned Staff:   Unassigned\n";
                            bikeHeader += formatStolenHistory(stolenHistory);

                            string repairTitle = (currentState == 'R' ? "Bike Under Repair #" : "Bike With Open Repair #") + bikeIDText;
                            if (!(isAdmin || (repairID > 0 && static_cast<int>(repairResult[0]["UserID"]) == Database::currentUserID))) {
                                Util::showCard(repairTitle, bikeHeader, 64);
                                break;
                            }
                            if (Util::selectMenu(repairTitle, { { 1, currentState == 'R' ? "Cancel Repair (Return to Damaged)" : "Cancel Open Repair Ticket" } }, 64, bikeHeader) != 1) break;
                            if (!verifySession(Database::currentRole)) return;

                            bool cancelled = false;
                            if (Util::confirm("Cancel Repair Confirmation",
                                    "Bike    : #" + bikeIDText + " (" + modelName + ")\nLocation: " + locationName + "\n"
                                    + (repairID > 0 ? ("Ticket  : #" + to_string(repairID) + " (" + string(repairResult[0]["StaffName"]) + ")\n") : ""),
                                    "Cancel repair for Bike #" + bikeIDText + (currentState == 'R' ? " and return it to Damaged ('D')" : "") + "? (y/n): ") &&
                                verifySession(Database::currentRole) &&
                                runQuery<true>(cancelled, "Failed to cancel repair", Query::finishRepair, repairID, page.id, true)) {
                                Util::showMessage(cancelled
                                    ? (currentState == 'R' ? ("[SUCCESS] Repair cancelled. Bike #" + bikeIDText + " is now Damaged ('D').") : ("[SUCCESS] Open repair ticket cancelled for Bike #" + bikeIDText + "."))
                                    : "[ERROR] Repair ticket or bike state changed externally.");
                                needsRefresh = listNeedsRefresh = true;
                            }
                            continue;
                        }

                        int action = Util::selectMenu("Selected Bike #" + bikeIDText, { { 1, "Change Location" }, { 2, "Change Bike State" }, { 3, isAdmin ? "Delete Bike" : "" } }, 62, bikeHeader + formatStolenHistory(stolenHistory));
                        if (action == 0) break;
                        else if (!verifySession(Database::currentRole)) return;
                        else if (action == 1) {
                            int targetLocationID = selectLocation(locationName, "Relocate Bike #" + bikeIDText), moveStatus = 0;
                            if (targetLocationID <= 0) continue;
                            if (!verifySession(Database::currentRole)) return;

                            if (targetLocationID == static_cast<int>(row["LocationID"])) {
                                Util::showMessage("[INFO] Bike #" + bikeIDText + " is already at " + locationName + ".");
                                needsRefresh = true;
                            } else if (runQuery<true>(moveStatus, "Location update failed", moveBikeToLocation, page.id, targetLocationID, '\0')) {
                                Util::showMessage(moveStatus > 0 ? ("[SUCCESS] Bike #" + bikeIDText + " relocated to " + locationName + "!")
                                    : (moveStatus < 0 ? locationSlotError(moveStatus) : ("[ERROR] Bike #" + bikeIDText + " cannot be relocated (state changed externally or open repair exists).")));
                                needsRefresh = listNeedsRefresh = true;
                            }
                        } else if (action == 2) {
                            char newState = static_cast<char>(Util::selectMenu("Change State - Bike #" + bikeIDText,
                                { { 'A', "Available (A)" }, { 'L', "Low Battery (L)" }, { 'C', "Charging (C)" }, { 'D', "Damaged (D)" }, { 'S', "Stolen (S)" } }, 55,
                                "  Current State: " + getStateDisplayName(currentState) + " (" + currentState + ")\n", "Cancel"));
                            bool updated = false;
                            if (newState == '\0' || newState == currentState) continue;
                            else if (newState == 'S' && !Util::confirm("Mark Bike Stolen", "Bike    : #" + bikeIDText + " (" + modelName + ")\nLocation: " + locationName + "\n",
                                    "Are you sure you want to mark Bike #" + bikeIDText + " as Stolen (S)? (y/n): ")) continue;
                            else if (!verifySession(Database::currentRole)) return;
                            else if (runQuery(updated, "State update failed",
                                    R"(UPDATE BIKE SET State = %0q, DeletionReason = CASE WHEN %0q = 'S' THEN NULL ELSE DeletionReason END,
                                    DeletionDate = CASE WHEN %0q = 'S' THEN NOW() ELSE DeletionDate END
                                    WHERE BikeID = %1 AND State NOT IN ('I', 'R', 'S', 'X')
                                    AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %1 AND DateFixed IS NULL);)", newState, page.id)) {
                                Util::showMessage(updated ? ("[SUCCESS] Bike #" + bikeIDText + (newState == 'S' ? " marked as Stolen (S)." : (" state updated to " + getStateDisplayName(newState) + "!")))
                                    : ("[ERROR] Bike #" + bikeIDText + " cannot be updated (state changed externally or open repair exists)."));
                                needsRefresh = listNeedsRefresh = true;
                                if (updated && newState == 'S') break;
                            }
                        } else if (disposeBikePrompt(page.id)) {
                            listNeedsRefresh = true;
                            break;
                        }
                    }
                }
            }
        }
    }
}
