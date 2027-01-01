#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"

using namespace std;

// --- Charging Workflow ---

static int applyChargeUpdate(int stationID, char currentState, int targetBikeID = 0) {
    bool isPlugIn = (currentState == 'L'), updated = false;
    if (!runQuery(updated,
            targetBikeID > 0 ? "Failed to update bike state" : (isPlugIn ? "Failed to plug in bikes" : "Failed to unplug bikes"),
            "UPDATE BIKE SET State = %0q WHERE LocationID = %1 AND State = %2q AND (%3 = 0 OR BikeID = %3);",
            isPlugIn ? 'C' : 'A', stationID, currentState, targetBikeID)) return 0;
    if (updated) return 2;
    Util::showMessage("[NOTICE] Bike state changed externally; refreshing list.");
    return 1;
}

void BikeManagement::chargeBike() {
    mysqlpp::StoreQueryResult stations, bikes;
    for (bool stationsNeedRefresh = true; verifySession(Database::currentRole); ) {
        Util::PageChoice stationPage = paginate(stationsNeedRefresh, stations,
            { "CHARGE BIKE - SELECT LOCATION", "Open Hub", 4, "No campus locations currently configured in the system." },
            R"(SELECT l.LocationID AS 'Location ID', l.LocationName AS 'Location Name', COUNT(b.State = 'L' OR NULL) AS 'Low Battery', COUNT(b.State = 'C' OR NULL) AS 'Charging'
            FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID GROUP BY l.LocationID, l.LocationName
            ORDER BY (COUNT(b.State IN ('L', 'C') OR NULL) > 0) DESC, l.LocationID ASC;)");
        if (stationPage.id <= 0 || stationPage.rowIndex < 0 || !verifySession(Database::currentRole)) return;

        string stationName = string(stations[stationPage.rowIndex]["Location Name"]), hubTitle = "CHARGING HUB: " + stationName;
        for (bool bikesNeedRefresh = true, hasUpdatedAny = false; ; ) {
            if (!verifySession(Database::currentRole)) return;
            if (bikesNeedRefresh && !runQuery(bikes, "Failed to load charging bikes",
                    R"(SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name',
                    CASE b.State WHEN 'L' THEN 'Low Battery -> Plug In' WHEN 'C' THEN 'Charging    -> Unplug' END AS 'Status',
                    b.State AS RawState FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID
                    WHERE b.LocationID = %0 AND b.State IN ('L', 'C') ORDER BY CASE b.State WHEN 'L' THEN 0 ELSE 1 END, b.BikeID ASC;)", stationPage.id)) break;
            bikesNeedRefresh = false;

            if (bikes.empty()) {
                Util::clearPageState(hubTitle);
                Util::showMessage(hasUpdatedAny ? ("[SUCCESS] All bikes at " + stationName + " are now charged and available!") : ("[NOTICE] No low-battery or charging bikes currently at " + stationName + "."));
                stationsNeedRefresh = true;
                break;
            }

            int chargeStatus = 0;
            Util::PageChoice bikePage = Util::paginate(bikes, { hubTitle, "Toggle", 3, "", "Batch" });
            if (bikePage.action == Util::PAGE_CANCEL) break;
            else if (!verifySession(Database::currentRole)) return;
            else if (bikePage.action == Util::PAGE_SELECT && bikePage.id > 0 && bikePage.rowIndex >= 0)
                chargeStatus = applyChargeUpdate(stationPage.id, bikes[bikePage.rowIndex]["RawState"].at(0), bikePage.id);
            else if (bikePage.action == Util::PAGE_ADD) {
                int lowBatteryCount = 0, chargingCount = 0, menuWidth = 70;
                for (const mysqlpp::Row& bike : bikes) ++(bike["RawState"].at(0) == 'L' ? lowBatteryCount : chargingCount);

                string previewBody = Util::formatTableBody(bikes, menuWidth);
                int batchChoice = Util::selectMenu(hubTitle, { { 1, "Plug In All (" + to_string(lowBatteryCount) + ")" }, { 2, "Unplug All (" + to_string(chargingCount) + ")" } }, -menuWidth, previewBody, "Cancel");
                if (batchChoice == 0) continue;
                else if (!verifySession(Database::currentRole)) return;

                bool isPlugIn = (batchChoice == 1);
                if ((isPlugIn ? lowBatteryCount : chargingCount) == 0) Util::showMessage(string("[NOTICE] No ") + (isPlugIn ? "low-battery" : "charging") + " bikes currently at " + stationName + ".");
                else chargeStatus = applyChargeUpdate(stationPage.id, isPlugIn ? 'L' : 'C');
            }

            if (chargeStatus > 0) {
                stationsNeedRefresh = bikesNeedRefresh = true;
                hasUpdatedAny |= (chargeStatus > 1);
            }
        }
    }
}

// --- Repair Workflow ---

static int startRepair(int bikeID, int existingRepairID, const string& description) {
    if (Database::query("SELECT UserID FROM USER WHERE UserID = %0 AND DeletionDate IS NULL AND Role IN ('E', 'A') FOR UPDATE;", Database::currentUserID).empty()) return -1;
    if (Database::execute(
            R"(UPDATE BIKE SET State = 'R' WHERE BikeID = %0 AND State = 'D'
            AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE UserID = %1 AND DateFixed IS NULL)
            AND (%2 > 0 OR NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %0 AND DateFixed IS NULL));)",
            bikeID, Database::currentUserID, existingRepairID).rows() == 0) return 0;

    if (existingRepairID > 0 && Database::execute("UPDATE REPAIR SET UserID = %0 WHERE RepairID = %1 AND BikeID = %2 AND DateFixed IS NULL;", Database::currentUserID, existingRepairID, bikeID).rows() == 0) return 0;
    if (existingRepairID <= 0) Database::execute("INSERT INTO REPAIR (UserID, BikeID, Description, DateReported) VALUES (%0, %1, %2q, NOW());",
                                          Database::currentUserID, bikeID, description.empty() ? "Damaged bike undergoing maintenance." : description);
    return 1;
}

void BikeManagement::repairBike() {
    mysqlpp::StoreQueryResult activeRepair;
    for (bool needsRefresh = true; verifySession(Database::currentRole); ) {
        if (needsRefresh && !runQuery(activeRepair, "Failed to query ongoing repair", Query::getActiveRepair, 0)) return;
        needsRefresh = false;

        if (!activeRepair.empty()) {
            const mysqlpp::Row& ticket = activeRepair[0];
            int repairID = static_cast<int>(ticket["RepairID"]), bikeID = static_cast<int>(ticket["BikeID"]);
            string modelName = string(ticket["ModelName"]), locationName = string(ticket["LocationName"]);
            bool hasRepairCost = !ticket["RepairCost"].is_null();
            double repairCost = hasRepairCost ? static_cast<double>(ticket["RepairCost"]) : 0.0;

            int repairChoice = Util::selectMenu("Ongoing Bike Repair", { { 1, hasRepairCost ? "Update Repair Cost" : "Input Repair Cost" }, { 2, "Finish Repair" }, { 3, "Cancel Repair (Return to Damaged)" } }, 58,
                "Repair ID        : #" + to_string(repairID) + "\nBike ID          : #" + to_string(bikeID) + " (" + modelName + ")\nLocation         : " + locationName
                + "\nBike State       : " + getStateDisplayName(ticket["State"].at(0)) + "\nDate Reported    : " + string(ticket["DateReported"])
                + "\nIssue Description: " + string(ticket["Description"]) + "\nRepair Cost      : " + (hasRepairCost ? ("RM " + Util::formatNumber(repairCost)) : "Not entered yet") + "\n");
            if (repairChoice == 0 || !verifySession(Database::currentRole)) return;
            else if (repairChoice == 1) {
                Util::printHeader("Enter Repair Cost", -50, hasRepairCost ? ("Current Cost: RM " + Util::formatNumber(repairCost) + "\n\n") : "");
                double inputCost = 0.0;
                bool updated = false;
                if (!Util::promptNumber("Enter repair cost in RM (0 - 9999.99, or negative to cancel): ", inputCost, 0.0, 9999.99, "Repair cost must be between RM 0.00 and RM 9999.99.") ||
                    (hasRepairCost && inputCost == repairCost)) continue;
                else if (!verifySession(Database::currentRole)) return;
                else if (runQuery(updated, "Failed to update cost", Query::updateField, "REPAIR", "RepairID", repairID, "RepairCost", inputCost)) {
                    Util::showMessage(updated ? ("[SUCCESS] Repair cost set to RM " + Util::formatNumber(inputCost) + ".") : "[INFO] This repair ticket is no longer active (already completed or cancelled).");
                    if (!updated) return;
                    needsRefresh = true;
                }
            } else if (repairChoice == 2 && !hasRepairCost) Util::showMessage("[ERROR] You must enter the repair cost before finishing the repair!");
            else {
                bool isFinish = (repairChoice == 2), succeeded = false;
                if (Util::confirm(isFinish ? "Finish Repair Confirmation" : "Cancel Repair Confirmation",
                        "Bike ID     : #" + to_string(bikeID) + " (" + modelName + ")\nLocation    : " + locationName + "\n" + (isFinish ? ("Repair Cost : RM " + Util::formatNumber(repairCost) + "\n") : ""),
                        isFinish ? ("Are you sure you want to finish this repair and mark Bike #" + to_string(bikeID) + " as Available? (y/n): ")
                                 : ("Cancel this repair and return Bike #" + to_string(bikeID) + " to Damaged ('D')? (y/n): ")) &&
                    verifySession(Database::currentRole) &&
                    runQuery<true>(succeeded, isFinish ? "Failed to finish repair" : "Failed to cancel repair", Query::finishRepair, repairID, bikeID, !isFinish)) {
                    Util::showMessage(succeeded
                        ? (isFinish ? ("[SUCCESS] Repair #" + to_string(repairID) + " completed successfully!\nBike #" + to_string(bikeID) + " is now Available ('A') at " + locationName + ".")
                                    : ("[SUCCESS] Repair #" + to_string(repairID) + " cancelled.\nBike #" + to_string(bikeID) + " returned to Damaged ('D') at " + locationName + "."))
                        : "[INFO] This repair ticket is no longer active (already completed or cancelled).");
                    return;
                }
            }
            continue;
        }

        Util::PageChoice stationPage = paginate(activeRepair,
            { "REPAIR BIKE - SELECT LOCATION", "Open Station", -4, "No campus locations currently configured in the system." },
            R"(SELECT l.LocationID AS 'Location ID', l.LocationName AS 'Location Name', COUNT(b.State = 'D' OR NULL) AS 'Damaged', COUNT(b.State = 'R' OR NULL) AS 'Under Repair'
            FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID GROUP BY l.LocationID, l.LocationName
            ORDER BY (COUNT(b.State = 'D' OR NULL) > 0) DESC, (COUNT(b.State = 'R' OR NULL) > 0) DESC, l.LocationID ASC;)");
        if (stationPage.id <= 0 || stationPage.rowIndex < 0 || !verifySession(Database::currentRole)) return;

        string stationName = string(activeRepair[stationPage.rowIndex]["Location Name"]), listTitle = "DAMAGED BIKES - " + stationName;
        needsRefresh = true;

        for (bool bikesNeedRefresh = true; ; ) {
            if (!verifySession(Database::currentRole)) return;
            Util::PageChoice bikePage = paginate(bikesNeedRefresh, activeRepair,
                { listTitle, "Start Repair on Bike", 3, "No damaged bikes currently at " + stationName + "." },
                R"(SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', COALESCE(r.Description, 'Awaiting inspection') AS 'Reported Issue', COALESCE(r.RepairID, 0) AS RawRepairID
                FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID LEFT JOIN REPAIR r ON r.RepairID = (SELECT r2.RepairID FROM REPAIR r2 WHERE r2.BikeID = b.BikeID AND r2.DateFixed IS NULL
                ORDER BY r2.DateReported DESC, r2.RepairID DESC LIMIT 1) WHERE b.LocationID = %0 AND b.State = 'D' ORDER BY b.BikeID ASC;)", stationPage.id);
            if (bikePage.id <= 0 || bikePage.rowIndex < 0) break;
            if (!verifySession(Database::currentRole)) return;

            const mysqlpp::Row& selectedBike = activeRepair[bikePage.rowIndex];
            int existingRepairID = static_cast<int>(selectedBike["RawRepairID"]), startStatus = 0;
            if (!Util::confirm("Start Bike Repair",
                    "Bike    : #" + to_string(bikePage.id) + " (" + string(selectedBike[1]) + ")\nLocation: " + stationName + "\n"
                    + (existingRepairID > 0 ? ("Issue   : " + string(selectedBike[2]) + "\n") : ""),
                    "Are you sure you want to start repairing Bike #" + to_string(bikePage.id) + " (" + string(selectedBike[1]) + ")? (y/n): ")) continue;

            string description;
            if (existingRepairID <= 0 && (description = Util::readLine("Enter reported issue (Enter for default, or 0 to cancel): ")) == "0") continue;
            else if (Util::utf8Length(description) > 255) Util::showMessage("[ERROR] Reported issue must be at most 255 characters.");
            else if (!verifySession(Database::currentRole)) return;
            else if (runQuery<true>(startStatus, "Failed to start repair", startRepair, bikePage.id, existingRepairID, description)) {
                if (startStatus < 0) return;
                if (startStatus > 0) Util::clearPageState(listTitle);
                Util::showMessage(startStatus > 0
                    ? ("[SUCCESS] Repair started for Bike #" + to_string(bikePage.id) + "!\nBike state updated to Under Repair ('R').")
                    : ("[ERROR] Bike #" + to_string(bikePage.id) + " is no longer available for repair."));
                if (startStatus > 0) break;
                bikesNeedRefresh = true;
            }
        }
    }
}
