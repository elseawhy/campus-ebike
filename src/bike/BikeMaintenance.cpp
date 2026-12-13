#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

// --- Charging Workflow ---

static void applyChargeUpdate(Database& db, int stationID, const char* errorContext,
                              char fromState, char toState, bool& stationsNeedRefresh,
                              bool& bikesNeedRefresh, bool& hasUpdatedAny, int targetBikeID = 0) {
    int updatedRows = 0;
    if (!Util::runQuery(updatedRows, errorContext, Query::batchUpdateBikeState, db, stationID, fromState, toState, targetBikeID)) {
        return;
    }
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
            Query::getChargingStations, db);
        if (stationPage.id <= 0 || stationPage.rowIndex < 0) return;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

        int stationID = stationPage.id;
        string stationName = string(stations[stationPage.rowIndex]["Location Name"]);
        mysqlpp::StoreQueryResult bikes;
        bool bikesNeedRefresh = true;
        bool hasUpdatedAny = false;

        while (true) {
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
            if (bikesNeedRefresh) {
                if (!Util::runQuery(bikes, "Failed to load charging bikes", Query::getStationChargingBikes, db, stationID)) break;
                bikesNeedRefresh = false;
            }
            string hubTitle = "CHARGING HUB: " + stationName;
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
                applyChargeUpdate(db, stationID, "Failed to update bike state",
                                  currentState, currentState == 'L' ? 'C' : 'A',
                                  stationsNeedRefresh, bikesNeedRefresh, hasUpdatedAny, bikePage.id);
            } else if (bikePage.action == Util::PAGE_ADD) {
                int lowBatteryCount = 0;
                for (size_t index = 0; index < bikes.size(); ++index) {
                    if (bikes[index]["RawState"].at(0) == 'L') lowBatteryCount++;
                }
                int chargingCount = static_cast<int>(bikes.size()) - lowBatteryCount;

                int menuWidth = 70;
                string previewBody = Util::formatTablePreview(bikes, 3, menuWidth, "bike");
                const string batchOptions[] = {
                    "Plug In All (" + to_string(lowBatteryCount) + ")",
                    "Unplug All (" + to_string(chargingCount) + ")",
                    "Cancel"
                };

                int batchChoice = Util::selectMenu(hubTitle, batchOptions, menuWidth, previewBody, true);
                if (batchChoice == 1 || batchChoice == 2) {
                    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                    bool isPlugIn = (batchChoice == 1);
                    if ((isPlugIn ? lowBatteryCount : chargingCount) == 0) {
                        Util::showMessage(string("[NOTICE] No ") + (isPlugIn ? "low-battery" : "charging")
                                          + " bikes currently at " + stationName + ".");
                    } else {
                        applyChargeUpdate(db, stationID, isPlugIn ? "Failed to plug in bikes" : "Failed to unplug bikes",
                                          isPlugIn ? 'L' : 'C', isPlugIn ? 'C' : 'A',
                                          stationsNeedRefresh, bikesNeedRefresh, hasUpdatedAny);
                    }
                }
            }
        }
    }
}

// --- Repair Workflow ---

void BikeManagement::repairBike() {
    mysqlpp::StoreQueryResult activeRepair;
    bool needsRefresh = true;

    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
        if (needsRefresh) {
            if (!Util::runQuery(activeRepair, "Failed to query ongoing repair", Query::getActiveRepairForStaff, db, currentUserID)) return;
            needsRefresh = false;
        }

        if (!activeRepair.empty()) {
            const mysqlpp::Row& ticket = activeRepair[0];
            int repairID = static_cast<int>(ticket["RepairID"]);
            int bikeID = static_cast<int>(ticket["BikeID"]);
            string modelName = string(ticket["ModelName"]);
            string locationName = string(ticket["LocationName"]);
            bool hasRepairCost = !ticket["RepairCost"].is_null();
            double repairCost = hasRepairCost ? static_cast<double>(ticket["RepairCost"]) : 0.0;

            const string options[] = {
                hasRepairCost ? "Update Repair Cost" : "Input Repair Cost",
                "Finish Repair",
                "Cancel Repair (Return to Damaged)",
                "Go Back"
            };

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

            switch (repairChoice) {
                case 1: {
                    Util::printHeader("Enter Repair Cost", 50, '-');
                    if (hasRepairCost) cout << "Current Cost: RM " << Util::formatNumber(repairCost) << "\n\n";
                    double inputCost = 0.0;
                    if (Util::promptNumber("Enter repair cost in RM (0 - 9999.99, or negative to cancel): ",
                                           inputCost, 0.0, 9999.99, "Repair cost must be between RM 0.00 and RM 9999.99.", true)) {
                        inputCost = Util::roundTwoDecimals(inputCost);
                        if (hasRepairCost && inputCost == repairCost) break;
                        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
                        bool updated = false;
                        if (Util::runQuery(updated, "Failed to update cost", Query::updateRepairCost, db, repairID, inputCost)) {
                            if (!updated) {
                                Util::showMessage("[INFO] This repair ticket is no longer active (already completed or cancelled).");
                                return;
                            }
                            Util::showMessage("[SUCCESS] Repair cost set to RM " + Util::formatNumber(inputCost) + ".");
                            needsRefresh = true;
                        }
                    }
                    break;
                }
                case 2: {
                    if (!hasRepairCost) {
                        Util::showMessage("[ERROR] You must enter the repair cost before finishing the repair!");
                        break;
                    }
                    Util::printHeader("Finish Repair Confirmation", 55, '-');
                    cout << "Bike ID     : #" << bikeID << " (" << modelName << ")\n"
                         << "Location    : " << locationName << "\n"
                         << "Repair Cost : RM " << Util::formatNumber(repairCost) << "\n";
                    Util::printDivider(55);

                    bool completed = false;
                    if (Util::confirm("Are you sure you want to finish this repair and mark Bike #" + to_string(bikeID) + " as Available? (y/n): ") &&
                        Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole) &&
                        Util::runQuery(completed, "Failed to finish repair", Query::completeRepair, db, repairID, bikeID)) {
                        Util::showMessage(completed
                            ? ("[SUCCESS] Repair #" + to_string(repairID) + " completed successfully!\n"
                               "Bike #" + to_string(bikeID) + " is now Available ('A') at " + locationName + ".")
                            : "[INFO] This repair ticket is no longer active (already completed or cancelled).");
                        return;
                    }
                    break;
                }
                case 3: {
                    Util::printHeader("Cancel Repair Confirmation", 55, '-');
                    cout << "Bike ID  : #" << bikeID << " (" << modelName << ")\n"
                         << "Location : " << locationName << "\n";
                    Util::printDivider(55);
                    bool cancelled = false;
                    if (Util::confirm("Cancel this repair and return Bike #" + to_string(bikeID) + " to Damaged ('D')? (y/n): ") &&
                        Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole) &&
                        Util::runQuery(cancelled, "Failed to cancel repair", Query::cancelRepair, db, repairID, bikeID)) {
                        Util::showMessage(cancelled
                            ? ("[SUCCESS] Repair #" + to_string(repairID) + " cancelled.\n"
                               "Bike #" + to_string(bikeID) + " returned to Damaged ('D') at " + locationName + ".")
                            : "[INFO] This repair ticket is no longer active (already completed or cancelled).");
                        return;
                    }
                    break;
                }
            }
            continue;
        }

        mysqlpp::StoreQueryResult stations;
        Util::PageChoice stationPage = Util::paginate(
            stations,
            { "REPAIR BIKE - SELECT LOCATION", "Open Station", 4,
              "No campus locations currently configured in the system.", false, false, "Add", true },
            Query::getDamagedStations, db);
        if (stationPage.id <= 0 || stationPage.rowIndex < 0) return;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

        int stationID = stationPage.id;
        string stationName = string(stations[stationPage.rowIndex]["Location Name"]);

        mysqlpp::StoreQueryResult bikeResult;
        bool bikesNeedRefresh = true;
        string listTitle = "DAMAGED BIKES - " + stationName;
        while (true) {
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
            Util::PageChoice bikePage = Util::paginate(
                bikesNeedRefresh, bikeResult,
                { listTitle, "Start Repair on Bike", 3,
                  "No damaged bikes currently at " + stationName + "." },
                Query::getDamagedBikesByStation, db, stationID);
            if (bikePage.id <= 0 || bikePage.rowIndex < 0) { needsRefresh = true; break; }
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

            int existingRepairID = static_cast<int>(bikeResult[bikePage.rowIndex]["RawRepairID"]);
            Util::printHeader("Start Bike Repair", 55, '-');
            cout << "Bike    : #" << bikePage.id << " (" << bikeResult[bikePage.rowIndex][1] << ")\n"
                 << "Location: " << stationName << "\n";
            if (existingRepairID > 0) cout << "Issue   : " << bikeResult[bikePage.rowIndex][2] << "\n";
            Util::printDivider(55);

            if (!Util::confirm("Are you sure you want to start repairing Bike #" + to_string(bikePage.id)
                               + " (" + string(bikeResult[bikePage.rowIndex][1]) + ")? (y/n): ")) {
                continue;
            }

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
            if (Util::runQuery(startStatus, "Failed to start repair", Query::startRepair,
                               db, currentUserID, bikePage.id, existingRepairID, description)) {
                if (startStatus < 0) return;
                if (startStatus == 0) {
                    Util::showMessage("[ERROR] Bike #" + to_string(bikePage.id) + " is no longer available for repair.");
                    bikesNeedRefresh = true;
                    needsRefresh = true;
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
