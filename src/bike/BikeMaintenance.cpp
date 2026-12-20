#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"

using namespace std;

// --- Charging Workflow ---

static void applyChargeUpdate(Database& db, int stationID, const char* errorContext,
                              char fromState, char toState, bool& stationsNeedRefresh,
                              bool& bikesNeedRefresh, bool& hasUpdatedAny, int targetBikeID = 0) {
    int updatedRows = 0;
    if (!Util::runQuery(updatedRows, errorContext, Query::batchUpdateBikeState, db, stationID, fromState, toState, targetBikeID)) return;
    stationsNeedRefresh = bikesNeedRefresh = true;
    if (updatedRows > 0) hasUpdatedAny = true;
    else Util::showMessage("[NOTICE] Bike state changed externally; refreshing list.");
}

void BikeManagement::chargeBike() {
    mysqlpp::StoreQueryResult stations;
    bool stationsNeedRefresh = true;

    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
        Util::PageChoice stationPage = Util::paginate(
            stationsNeedRefresh, stations,
            { "CHARGE BIKE - SELECT LOCATION", "Open Hub", 4,
              "No campus locations currently configured in the system." },
            Query::getMaintenanceStations, db, false);
        if (stationPage.id <= 0 || stationPage.rowIndex < 0) return;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

        string stationName = string(stations[stationPage.rowIndex]["Location Name"]), hubTitle = "CHARGING HUB: " + stationName;
        mysqlpp::StoreQueryResult bikes;
        bool bikesNeedRefresh = true, hasUpdatedAny = false;

        while (true) {
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
            if (bikesNeedRefresh) {
                if (!Util::runQuery(bikes, "Failed to load charging bikes", db,
                        "SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', "
                        "CASE b.State WHEN 'L' THEN 'Low Battery -> Plug In' WHEN 'C' THEN 'Charging    -> Unplug' END AS 'Status', "
                        "b.State AS RawState FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
                        "WHERE b.LocationID = %0 AND b.State IN ('L', 'C') "
                        "ORDER BY CASE b.State WHEN 'L' THEN 0 ELSE 1 END, b.BikeID ASC;",
                        stationPage.id)) break;
                bikesNeedRefresh = false;
            }
            if (bikes.empty()) {
                Util::clearPageState(hubTitle);
                Util::showMessage(hasUpdatedAny
                    ? ("[SUCCESS] All bikes at " + stationName + " are now charged and available!")
                    : ("[NOTICE] No low-battery or charging bikes currently at " + stationName + "."));
                stationsNeedRefresh = true;
                break;
            }

            Util::PageChoice bikePage = Util::paginate(
                bikes, { hubTitle, "Toggle", 3, "", true, false, "Batch" });
            if (bikePage.action == Util::PAGE_CANCEL) break;
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

            if (bikePage.action == Util::PAGE_SELECT && bikePage.id > 0 && bikePage.rowIndex >= 0) {
                char currentState = bikes[bikePage.rowIndex]["RawState"].at(0);
                applyChargeUpdate(db, stationPage.id, "Failed to update bike state",
                                  currentState, currentState == 'L' ? 'C' : 'A',
                                  stationsNeedRefresh, bikesNeedRefresh, hasUpdatedAny, bikePage.id);
            } else if (bikePage.action == Util::PAGE_ADD) {
                int lowBatteryCount = 0;
                for (const mysqlpp::Row& bike : bikes) if (bike["RawState"].at(0) == 'L') ++lowBatteryCount;
                int chargingCount = static_cast<int>(bikes.size()) - lowBatteryCount;

                int menuWidth = 70;
                string previewBody = Util::formatTablePreview(bikes, 3, menuWidth, "bike");
                const string batchOptions[] = { "Plug In All (" + to_string(lowBatteryCount) + ")", "Unplug All (" + to_string(chargingCount) + ")", "Cancel" };

                int batchChoice = Util::selectMenu(hubTitle, batchOptions, menuWidth, previewBody, true);
                if (batchChoice == 3) continue;
                if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                bool isPlugIn = (batchChoice == 1);
                if ((isPlugIn ? lowBatteryCount : chargingCount) == 0) {
                    Util::showMessage(string("[NOTICE] No ") + (isPlugIn ? "low-battery" : "charging")
                                      + " bikes currently at " + stationName + ".");
                } else {
                    applyChargeUpdate(db, stationPage.id, isPlugIn ? "Failed to plug in bikes" : "Failed to unplug bikes",
                                      isPlugIn ? 'L' : 'C', isPlugIn ? 'C' : 'A',
                                      stationsNeedRefresh, bikesNeedRefresh, hasUpdatedAny);
                }
            }
        }
    }
}

// --- Repair Workflow ---

static int startRepair(Database& db, int staffID, int bikeID, int existingRepairID, const string& description) {
    mysqlpp::Transaction transaction(db.getConnection());
    if (db.store("SELECT UserID FROM USER WHERE UserID = %0 AND DeletionDate IS NULL AND Role IN ('E', 'A') FOR UPDATE;", staffID).empty()) return -1;
    if (db.execute(
            string("UPDATE BIKE SET State = 'R' WHERE BikeID = %0 AND State = 'D' "
                   "AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE UserID = %1 AND DateFixed IS NULL)")
            + (existingRepairID <= 0 ? " AND NOT EXISTS (SELECT 1 FROM REPAIR WHERE BikeID = %0 AND DateFixed IS NULL);" : ";"),
            bikeID, staffID).rows() == 0) return 0;
    if (existingRepairID > 0) {
        if (db.execute("UPDATE REPAIR SET UserID = %0 WHERE RepairID = %1 AND BikeID = %2 AND DateFixed IS NULL;",
                       staffID, existingRepairID, bikeID).rows() == 0) return 0;
    } else {
        db.execute("INSERT INTO REPAIR (UserID, BikeID, Description, DateReported) VALUES (%0, %1, %2q, NOW());",
                   staffID, bikeID, description.empty() ? "Damaged bike undergoing maintenance." : description);
    }
    transaction.commit();
    return 1;
}

void BikeManagement::repairBike() {
    mysqlpp::StoreQueryResult activeRepair;
    bool needsRefresh = true;

    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
        if (needsRefresh) {
            if (!Util::runQuery(activeRepair, "Failed to query ongoing repair", db,
                    "SELECT r.RepairID, r.BikeID, m.ModelName, l.LocationName, b.State, "
                    "r.DateReported, r.Description, r.RepairCost "
                    "FROM REPAIR r JOIN BIKE b ON r.BikeID = b.BikeID "
                    "JOIN MODEL m ON b.ModelID = m.ModelID JOIN LOCATION l ON b.LocationID = l.LocationID "
                    "WHERE r.UserID = %0 AND r.DateFixed IS NULL "
                    "ORDER BY r.DateReported DESC, r.RepairID DESC LIMIT 1;",
                    currentUserID)) return;
            needsRefresh = false;
        }

        if (!activeRepair.empty()) {
            const mysqlpp::Row& ticket = activeRepair[0];
            int repairID = static_cast<int>(ticket["RepairID"]), bikeID = static_cast<int>(ticket["BikeID"]);
            string modelName = string(ticket["ModelName"]), locationName = string(ticket["LocationName"]);
            bool hasRepairCost = !ticket["RepairCost"].is_null();
            double repairCost = hasRepairCost ? static_cast<double>(ticket["RepairCost"]) : 0.0;
            const string options[] = { hasRepairCost ? "Update Repair Cost" : "Input Repair Cost", "Finish Repair", "Cancel Repair (Return to Damaged)", "Go Back" };

            int repairChoice = Util::selectMenu("Ongoing Bike Repair", options, 58,
                "Repair ID        : #" + to_string(repairID) + "\n"
                "Bike ID          : #" + to_string(bikeID) + " (" + modelName + ")\n"
                "Location         : " + locationName + "\n"
                "Bike State       : " + getStateDisplayName(ticket["State"].at(0)) + "\n"
                "Date Reported    : " + string(ticket["DateReported"]) + "\n"
                "Issue Description: " + string(ticket["Description"]) + "\n"
                "Repair Cost      : " + (hasRepairCost ? ("RM " + Util::formatNumber(repairCost)) : "Not entered yet") + "\n");
            if (repairChoice == 4) return;
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

            bool succeeded = false;
            if (repairChoice == 1) {
                Util::printHeader("Enter Repair Cost", 50, '-',
                    hasRepairCost ? ("Current Cost: RM " + Util::formatNumber(repairCost) + "\n\n") : "");
                double inputCost = 0.0;
                if (!Util::promptNumber("Enter repair cost in RM (0 - 9999.99, or negative to cancel): ",
                                        inputCost, 0.0, 9999.99, "Repair cost must be between RM 0.00 and RM 9999.99.", true) ||
                    (hasRepairCost && inputCost == repairCost)) continue;
                if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                if (Util::runQuery(succeeded, "Failed to update cost", Query::updateField,
                                   db, "REPAIR", repairID, "RepairCost", inputCost, " AND DateFixed IS NULL")) {
                    Util::showMessage(succeeded
                        ? ("[SUCCESS] Repair cost set to RM " + Util::formatNumber(inputCost) + ".")
                        : "[INFO] This repair ticket is no longer active (already completed or cancelled).");
                    if (!succeeded) return;
                    needsRefresh = true;
                }
            } else {
                bool isFinish = (repairChoice == 2);
                if (isFinish && !hasRepairCost) {
                    Util::showMessage("[ERROR] You must enter the repair cost before finishing the repair!");
                    continue;
                }
                if (Util::confirm(isFinish ? "Finish Repair Confirmation" : "Cancel Repair Confirmation",
                        "Bike ID     : #" + to_string(bikeID) + " (" + modelName + ")\n"
                        "Location    : " + locationName + "\n"
                        + (isFinish ? ("Repair Cost : RM " + Util::formatNumber(repairCost) + "\n") : ""),
                        isFinish
                            ? ("Are you sure you want to finish this repair and mark Bike #" + to_string(bikeID) + " as Available? (y/n): ")
                            : ("Cancel this repair and return Bike #" + to_string(bikeID) + " to Damaged ('D')? (y/n): ")) &&
                    Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole) &&
                    Util::runQuery(succeeded, isFinish ? "Failed to finish repair" : "Failed to cancel repair",
                                   Query::finishRepair, db, repairID, bikeID, isFinish)) {
                    Util::showMessage(succeeded
                        ? (isFinish
                            ? ("[SUCCESS] Repair #" + to_string(repairID) + " completed successfully!\n"
                               "Bike #" + to_string(bikeID) + " is now Available ('A') at " + locationName + ".")
                            : ("[SUCCESS] Repair #" + to_string(repairID) + " cancelled.\n"
                               "Bike #" + to_string(bikeID) + " returned to Damaged ('D') at " + locationName + "."))
                        : "[INFO] This repair ticket is no longer active (already completed or cancelled).");
                    return;
                }
            }
            continue;
        }

        Util::PageChoice stationPage = Util::paginate(
            activeRepair,
            { "REPAIR BIKE - SELECT LOCATION", "Open Station", 4,
              "No campus locations currently configured in the system.", false, false, "Add", true },
            Query::getMaintenanceStations, db, true);
        if (stationPage.id <= 0 || stationPage.rowIndex < 0) return;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

        string stationName = string(activeRepair[stationPage.rowIndex]["Location Name"]);
        bool bikesNeedRefresh = true;
        string listTitle = "DAMAGED BIKES - " + stationName;
        while (true) {
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
            Util::PageChoice bikePage = Util::paginate(
                bikesNeedRefresh, activeRepair,
                { listTitle, "Start Repair on Bike", 3,
                  "No damaged bikes currently at " + stationName + "." },
                db,
                "SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name', "
                "COALESCE(r.Description, 'Awaiting inspection') AS 'Reported Issue', "
                "COALESCE(r.RepairID, 0) AS RawRepairID "
                "FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID "
                "LEFT JOIN REPAIR r ON r.RepairID = (SELECT r2.RepairID FROM REPAIR r2 "
                "WHERE r2.BikeID = b.BikeID AND r2.DateFixed IS NULL "
                "ORDER BY r2.DateReported DESC, r2.RepairID DESC LIMIT 1) "
                "WHERE b.LocationID = %0 AND b.State = 'D' ORDER BY b.BikeID ASC;",
                stationPage.id);
            if (bikePage.id <= 0 || bikePage.rowIndex < 0) { needsRefresh = true; break; }
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

            int existingRepairID = static_cast<int>(activeRepair[bikePage.rowIndex]["RawRepairID"]);
            if (!Util::confirm("Start Bike Repair",
                    "Bike    : #" + to_string(bikePage.id) + " (" + string(activeRepair[bikePage.rowIndex][1]) + ")\n"
                    "Location: " + stationName + "\n"
                    + (existingRepairID > 0 ? ("Issue   : " + string(activeRepair[bikePage.rowIndex][2]) + "\n") : ""),
                    "Are you sure you want to start repairing Bike #" + to_string(bikePage.id)
                    + " (" + string(activeRepair[bikePage.rowIndex][1]) + ")? (y/n): ")) continue;

            string description;
            if (existingRepairID <= 0) {
                description = Util::readLine("Enter reported issue (Enter for default, or 0 to cancel): ");
                if (description == "0") continue;
                if (Util::utf8Length(description) > 255) {
                    Util::showMessage("[ERROR] Reported issue must be at most 255 characters.");
                    continue;
                }
            }

            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
            int startStatus = 0;
            if (Util::runQuery(startStatus, "Failed to start repair", startRepair,
                               db, currentUserID, bikePage.id, existingRepairID, description)) {
                if (startStatus < 0) return;
                if (startStatus == 0) {
                    Util::showMessage("[ERROR] Bike #" + to_string(bikePage.id) + " is no longer available for repair.");
                    bikesNeedRefresh = needsRefresh = true;
                    continue;
                }
                Util::clearPageState(listTitle);
                Util::showMessage("[SUCCESS] Repair started for Bike #" + to_string(bikePage.id)
                                  + "!\nBike state updated to Under Repair ('R').");
                needsRefresh = true;
                break;
            }
        }
    }
}
