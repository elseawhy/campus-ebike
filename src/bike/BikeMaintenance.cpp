#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"

using namespace std;

// --- Charging Workflow ---

static int applyChargeUpdate(Database& db, int stationID, char fromState, int targetBikeID = 0) {
    if (mysqlpp::SimpleResult updateResult; !Util::runQuery(updateResult,
            targetBikeID > 0 ? "Failed to update bike state" : (fromState == 'L' ? "Failed to plug in bikes" : "Failed to unplug bikes"), db,
            "UPDATE BIKE SET State = %0q WHERE LocationID = %1 AND State = %2q AND (%3 = 0 OR BikeID = %3);",
            fromState == 'L' ? 'C' : 'A', stationID, fromState, targetBikeID)) return 0;
    else if (updateResult.rows() > 0) return 2;
    Util::showMessage("[NOTICE] Bike state changed externally; refreshing list.");
    return 1;
}

void BikeManagement::chargeBike(Database& db, int currentUserID, char currentRole) {
    mysqlpp::StoreQueryResult stations, bikes;
    for (bool stationsNeedRefresh = true; Util::verifySession(db, currentUserID, currentRole); ) {
        Util::PageChoice stationPage = Util::paginate(stationsNeedRefresh, stations,
            { "CHARGE BIKE - SELECT LOCATION", "Open Hub", 4, "No campus locations currently configured in the system." }, db,
            R"(SELECT l.LocationID AS 'Location ID', l.LocationName AS 'Location Name', COUNT(b.State = 'L' OR NULL) AS 'Low Battery', COUNT(b.State = 'C' OR NULL) AS 'Charging'
            FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID GROUP BY l.LocationID, l.LocationName
            ORDER BY (COUNT(b.State IN ('L', 'C') OR NULL) > 0) DESC, l.LocationID ASC;)");
        if (stationPage.id <= 0 || stationPage.rowIndex < 0 || !Util::verifySession(db, currentUserID, currentRole)) return;

        string stationName = string(stations[stationPage.rowIndex]["Location Name"]), hubTitle = "CHARGING HUB: " + stationName;
        for (bool bikesNeedRefresh = true, hasUpdatedAny = false; ; ) {
            if (!Util::verifySession(db, currentUserID, currentRole)) return;
            if (bikesNeedRefresh && !Util::runQuery(bikes, "Failed to load charging bikes", db,
                    R"(SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name',
                    CASE b.State WHEN 'L' THEN 'Low Battery -> Plug In' WHEN 'C' THEN 'Charging    -> Unplug' END AS 'Status',
                    b.State AS RawState FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID
                    WHERE b.LocationID = %0 AND b.State IN ('L', 'C') ORDER BY CASE b.State WHEN 'L' THEN 0 ELSE 1 END, b.BikeID ASC;)", stationPage.id)) break;
            bikesNeedRefresh = false;
            if (bikes.empty()) {
                Util::clearPageState(hubTitle);
                Util::showMessage(hasUpdatedAny ? ("[SUCCESS] All bikes at " + stationName + " are now charged and available!") : ("[NOTICE] No low-battery or charging bikes currently at " + stationName + "."));
                stationsNeedRefresh = true; break;
            }

            Util::PageChoice bikePage = Util::paginate(bikes, { hubTitle, "Toggle", 3, "", true, false, "Batch" });
            if (bikePage.action == Util::PAGE_CANCEL) break;
            if (!Util::verifySession(db, currentUserID, currentRole)) return;

            int chargeStatus = 0;
            if (bikePage.action == Util::PAGE_SELECT && bikePage.id > 0 && bikePage.rowIndex >= 0)
                chargeStatus = applyChargeUpdate(db, stationPage.id, bikes[bikePage.rowIndex]["RawState"].at(0), bikePage.id);
            else if (bikePage.action == Util::PAGE_ADD) {
                int lowBatteryCount = 0, chargingCount = 0, menuWidth = 70;
                for (const mysqlpp::Row& bike : bikes) ++(bike["RawState"].at(0) == 'L' ? lowBatteryCount : chargingCount);
                string previewBody = Util::formatTableBody(bikes, menuWidth);
                if (int batchChoice = Util::selectMenu(hubTitle, { "Plug In All (" + to_string(lowBatteryCount) + ")", "Unplug All (" + to_string(chargingCount) + ")", "Cancel" }, -menuWidth, previewBody); batchChoice != 3) {
                    if (!Util::verifySession(db, currentUserID, currentRole)) return;
                    bool isPlugIn = (batchChoice == 1);
                    if ((isPlugIn ? lowBatteryCount : chargingCount) == 0) Util::showMessage(string("[NOTICE] No ") + (isPlugIn ? "low-battery" : "charging") + " bikes currently at " + stationName + ".");
                    else chargeStatus = applyChargeUpdate(db, stationPage.id, isPlugIn ? 'L' : 'C');
                }
            }
            if (chargeStatus > 0) {
                stationsNeedRefresh = bikesNeedRefresh = true;
                hasUpdatedAny |= (chargeStatus > 1);
            }
        }
    }
}

// --- Repair Workflow ---

static int startRepair(Database& db, int staffID, int bikeID, int existingRepairID, const string& description) {
    mysqlpp::Transaction transaction(db.conn);
    if (db("SELECT UserID FROM USER WHERE UserID = %0 AND DeletionDate IS NULL AND Role IN ('E', 'A') FOR UPDATE;", staffID).empty()) return -1;
    if (db.execute(
            R"(UPDATE BIKE SET State = 'R' WHERE BikeID = %0 AND State = 'D'
            AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE UserID = %1 AND DateFixed IS NULL)
            AND (%2 > 0 OR NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %0 AND DateFixed IS NULL));)",
            bikeID, staffID, existingRepairID).rows() == 0) return 0;
    if (existingRepairID > 0 && db.execute("UPDATE REPAIR SET UserID = %0 WHERE RepairID = %1 AND BikeID = %2 AND DateFixed IS NULL;", staffID, existingRepairID, bikeID).rows() == 0) return 0;
    if (existingRepairID <= 0) db.execute("INSERT INTO REPAIR (UserID, BikeID, Description, DateReported) VALUES (%0, %1, %2q, NOW());",
                                          staffID, bikeID, description.empty() ? "Damaged bike undergoing maintenance." : description);
    transaction.commit();
    return 1;
}

void BikeManagement::repairBike(Database& db, int currentUserID, char currentRole) {
    mysqlpp::StoreQueryResult activeRepair;
    for (bool needsRefresh = true; Util::verifySession(db, currentUserID, currentRole); ) {
        if (needsRefresh && !Util::runQuery(activeRepair, "Failed to query ongoing repair", Query::getActiveRepair, db, -currentUserID)) return;
        needsRefresh = false;

        if (!activeRepair.empty()) {
            const mysqlpp::Row& ticket = activeRepair[0];
            int repairID = static_cast<int>(ticket["RepairID"]), bikeID = static_cast<int>(ticket["BikeID"]);
            string modelName = string(ticket["ModelName"]), locationName = string(ticket["LocationName"]);
            bool hasRepairCost = !ticket["RepairCost"].is_null();
            double repairCost = hasRepairCost ? static_cast<double>(ticket["RepairCost"]) : 0.0;
            int repairChoice = Util::selectMenu("Ongoing Bike Repair", { hasRepairCost ? "Update Repair Cost" : "Input Repair Cost", "Finish Repair", "Cancel Repair (Return to Damaged)", "Go Back" }, 58,
                "Repair ID        : #" + to_string(repairID) + "\nBike ID          : #" + to_string(bikeID) + " (" + modelName + ")\nLocation         : " + locationName
                + "\nBike State       : " + getStateDisplayName(ticket["State"].at(0)) + "\nDate Reported    : " + string(ticket["DateReported"])
                + "\nIssue Description: " + string(ticket["Description"]) + "\nRepair Cost      : " + (hasRepairCost ? ("RM " + Util::formatNumber(repairCost)) : "Not entered yet") + "\n");
            if (repairChoice == 4 || !Util::verifySession(db, currentUserID, currentRole)) return;

            if (repairChoice == 1) {
                Util::printHeader("Enter Repair Cost", -50, hasRepairCost ? ("Current Cost: RM " + Util::formatNumber(repairCost) + "\n\n") : "");
                if (double inputCost = 0.0; !Util::promptNumber("Enter repair cost in RM (0 - 9999.99, or negative to cancel): ", inputCost, 0.0, 9999.99, "Repair cost must be between RM 0.00 and RM 9999.99.") ||
                    (hasRepairCost && inputCost == repairCost)) continue;
                else if (!Util::verifySession(db, currentUserID, currentRole)) return;
                else if (bool succeeded = false; Util::runQuery(succeeded, "Failed to update cost", Query::updateField, db, "REPAIR", repairID, "RepairCost", inputCost)) {
                    Util::showMessage(succeeded ? ("[SUCCESS] Repair cost set to RM " + Util::formatNumber(inputCost) + ".") : "[INFO] This repair ticket is no longer active (already completed or cancelled).");
                    if (!succeeded) return;
                    needsRefresh = true;
                }
            } else if (repairChoice == 2 && !hasRepairCost) Util::showMessage("[ERROR] You must enter the repair cost before finishing the repair!");
            else if (bool isFinish = (repairChoice == 2), succeeded = false; Util::confirm(isFinish ? "Finish Repair Confirmation" : "Cancel Repair Confirmation",
                    "Bike ID     : #" + to_string(bikeID) + " (" + modelName + ")\nLocation    : " + locationName + "\n" + (isFinish ? ("Repair Cost : RM " + Util::formatNumber(repairCost) + "\n") : ""),
                    isFinish ? ("Are you sure you want to finish this repair and mark Bike #" + to_string(bikeID) + " as Available? (y/n): ")
                             : ("Cancel this repair and return Bike #" + to_string(bikeID) + " to Damaged ('D')? (y/n): ")) &&
                Util::verifySession(db, currentUserID, currentRole) &&
                Util::runQuery(succeeded, isFinish ? "Failed to finish repair" : "Failed to cancel repair", Query::finishRepair, db, isFinish ? repairID : -repairID, bikeID)) {
                Util::showMessage(succeeded
                    ? (isFinish ? ("[SUCCESS] Repair #" + to_string(repairID) + " completed successfully!\nBike #" + to_string(bikeID) + " is now Available ('A') at " + locationName + ".")
                                : ("[SUCCESS] Repair #" + to_string(repairID) + " cancelled.\nBike #" + to_string(bikeID) + " returned to Damaged ('D') at " + locationName + "."))
                    : "[INFO] This repair ticket is no longer active (already completed or cancelled).");
                return;
            }
            continue;
        }

        Util::PageChoice stationPage = Util::paginate(activeRepair,
            { "REPAIR BIKE - SELECT LOCATION", "Open Station", 4, "No campus locations currently configured in the system.", false, false, "Add", true }, db,
            R"(SELECT l.LocationID AS 'Location ID', l.LocationName AS 'Location Name', COUNT(b.State = 'D' OR NULL) AS 'Damaged', COUNT(b.State = 'R' OR NULL) AS 'Under Repair'
            FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID GROUP BY l.LocationID, l.LocationName
            ORDER BY (COUNT(b.State = 'D' OR NULL) > 0) DESC, (COUNT(b.State = 'R' OR NULL) > 0) DESC, l.LocationID ASC;)");
        if (stationPage.id <= 0 || stationPage.rowIndex < 0 || !Util::verifySession(db, currentUserID, currentRole)) return;

        string stationName = string(activeRepair[stationPage.rowIndex]["Location Name"]), listTitle = "DAMAGED BIKES - " + stationName;
        needsRefresh = true;
        for (bool bikesNeedRefresh = true; ; ) {
            if (!Util::verifySession(db, currentUserID, currentRole)) return;
            Util::PageChoice bikePage = Util::paginate(bikesNeedRefresh, activeRepair,
                { listTitle, "Start Repair on Bike", 3, "No damaged bikes currently at " + stationName + "." }, db,
                R"(SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', COALESCE(r.Description, 'Awaiting inspection') AS 'Reported Issue', COALESCE(r.RepairID, 0) AS RawRepairID
                FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID LEFT JOIN REPAIR r ON r.RepairID = (SELECT r2.RepairID FROM REPAIR r2 WHERE r2.BikeID = b.BikeID AND r2.DateFixed IS NULL
                ORDER BY r2.DateReported DESC, r2.RepairID DESC LIMIT 1) WHERE b.LocationID = %0 AND b.State = 'D' ORDER BY b.BikeID ASC;)", stationPage.id);
            if (bikePage.id <= 0 || bikePage.rowIndex < 0) break;
            if (!Util::verifySession(db, currentUserID, currentRole)) return;

            const mysqlpp::Row& selectedBike = activeRepair[bikePage.rowIndex];
            int existingRepairID = static_cast<int>(selectedBike["RawRepairID"]);
            if (!Util::confirm("Start Bike Repair",
                    "Bike    : #" + to_string(bikePage.id) + " (" + string(selectedBike[1]) + ")\nLocation: " + stationName + "\n"
                    + (existingRepairID > 0 ? ("Issue   : " + string(selectedBike[2]) + "\n") : ""),
                    "Are you sure you want to start repairing Bike #" + to_string(bikePage.id) + " (" + string(selectedBike[1]) + ")? (y/n): ")) continue;

            string description;
            if (existingRepairID <= 0 && (description = Util::readLine("Enter reported issue (Enter for default, or 0 to cancel): ")) == "0") continue;
            if (Util::utf8Length(description) > 255) {
                Util::showMessage("[ERROR] Reported issue must be at most 255 characters.");
                continue;
            }

            if (!Util::verifySession(db, currentUserID, currentRole)) return;
            if (Util::runQuery(existingRepairID, "Failed to start repair", startRepair, db, currentUserID, bikePage.id, existingRepairID, description)) {
                if (existingRepairID < 0) return;
                if (existingRepairID > 0) Util::clearPageState(listTitle);
                Util::showMessage(existingRepairID > 0
                    ? ("[SUCCESS] Repair started for Bike #" + to_string(bikePage.id) + "!\nBike state updated to Under Repair ('R').")
                    : ("[ERROR] Bike #" + to_string(bikePage.id) + " is no longer available for repair."));
                if (existingRepairID > 0) break;
                bikesNeedRefresh = true;
            }
        }
    }
}
