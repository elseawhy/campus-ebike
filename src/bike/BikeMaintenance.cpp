#include "bike/BikeManagement.h"
#include "Query.h"
#include "Settings.h"
#include "Util.h"
#include <iostream>

using namespace std;

// --- Charging Workflow ---

static string buildChargingPreview(const mysqlpp::StoreQueryResult& bikes, int& outWidth) {
    int columnWidths[3] = { 7, 10, 6 };
    int totalRows = static_cast<int>(bikes.size());
    int maxPreviewRows = (Settings::pageSize > 0) ? Settings::pageSize : 15;
    int shownRows = (totalRows < maxPreviewRows) ? totalRows : maxPreviewRows;

    for (int row = 0; row < shownRows; ++row) {
        for (int column = 0; column < 3; ++column) {
            int cellWidth = static_cast<int>(bikes[row][column].length());
            if (cellWidth > columnWidths[column]) columnWidths[column] = cellWidth;
        }
    }

    int tableWidth = 2 + (columnWidths[0] + 2) + (columnWidths[1] + 2) + (columnWidths[2] + 2);
    outWidth = (tableWidth > 70) ? tableWidth : 70;

    string body = "  " + Util::padRight("Bike ID", columnWidths[0] + 2)
                + Util::padRight("Model Name", columnWidths[1] + 2)
                + Util::padRight("Status", columnWidths[2] + 2) + "\n"
                + string(outWidth, '-') + "\n";
    for (int row = 0; row < shownRows; ++row) {
        body += "  " + Util::padRight(string(bikes[row][0]), columnWidths[0] + 2)
              + Util::padRight(string(bikes[row][1]), columnWidths[1] + 2)
              + Util::padRight(string(bikes[row][2]), columnWidths[2] + 2) + "\n";
    }
    if (shownRows < totalRows) {
        body += "  ... and " + to_string(totalRows - shownRows) + " more bike(s)\n";
    }
    return body;
}

void BikeManagement::chargeBike() {
    while (true) {
        mysqlpp::StoreQueryResult stations;
        Util::PageChoice stationPage = Util::paginate(
            stations, { "CHARGE BIKE - SELECT LOCATION", "Open Hub", 4,
                        "No campus locations currently configured in the system." },
            Query::getChargingStations, db);
        if (stationPage.id <= 0 || stationPage.rowIndex < 0) return;

        int stationID = stationPage.id;
        string stationName = string(stations[stationPage.rowIndex]["Location Name"]);
        bool hasUpdatedAny = false;

        while (true) {
            mysqlpp::StoreQueryResult bikes;
            if (!Util::runQuery(bikes, "Failed to load charging bikes", Query::getStationChargingBikes, db, stationID)) break;
            if (bikes.empty()) {
                Util::showMessage(hasUpdatedAny
                    ? ("[SUCCESS] All bikes at " + stationName + " are now charged and available!")
                    : ("[NOTICE] No low-battery or charging bikes currently at " + stationName + "."));
                break;
            }

            string hubTitle = "CHARGING HUB: " + stationName;
            Util::PageChoice bikePage = Util::paginate(
                bikes, { hubTitle, "Toggle", 3, "", true, false, "Batch" });
            if (bikePage.action == Util::PAGE_CANCEL) break;

            if (bikePage.action == Util::PAGE_SELECT && bikePage.id > 0 && bikePage.rowIndex >= 0) {
                char currentState = bikes[bikePage.rowIndex]["RawState"].at(0);
                char nextState = (currentState == 'L') ? 'C' : 'A';
                int updatedRows = 0;
                if (Util::runQuery(updatedRows, "Failed to update bike state",
                                   Query::batchUpdateBikeState, db, stationID, currentState, nextState, bikePage.id) &&
                    updatedRows > 0) {
                    hasUpdatedAny = true;
                }
            } else if (bikePage.action == Util::PAGE_ADD) {
                int lowBatteryCount = 0;
                int chargingCount = 0;
                for (size_t i = 0; i < bikes.size(); ++i) {
                    if (bikes[i]["RawState"].at(0) == 'L') lowBatteryCount++;
                    else chargingCount++;
                }

                int menuWidth = 70;
                string previewBody = buildChargingPreview(bikes, menuWidth);
                const string batchOptions[] = {
                    "Plug In All (" + to_string(lowBatteryCount) + ")",
                    "Unplug All (" + to_string(chargingCount) + ")",
                    "Cancel"
                };

                int batchChoice = Util::selectMenu(hubTitle, batchOptions, menuWidth, previewBody, true);
                if (batchChoice == 1) {
                    if (lowBatteryCount == 0) {
                        Util::showMessage("[NOTICE] No low-battery bikes currently at " + stationName + ".");
                    } else {
                        int updatedRows = 0;
                        if (Util::runQuery(updatedRows, "Failed to plug in bikes",
                                           Query::batchUpdateBikeState, db, stationID, 'L', 'C', 0) &&
                            updatedRows > 0) {
                            hasUpdatedAny = true;
                        }
                    }
                } else if (batchChoice == 2) {
                    if (chargingCount == 0) {
                        Util::showMessage("[NOTICE] No charging bikes currently at " + stationName + ".");
                    } else {
                        int updatedRows = 0;
                        if (Util::runQuery(updatedRows, "Failed to unplug bikes",
                                           Query::batchUpdateBikeState, db, stationID, 'C', 'A', 0) &&
                            updatedRows > 0) {
                            hasUpdatedAny = true;
                        }
                    }
                }
            }
        }
    }
}

// --- Repair Workflow ---

void BikeManagement::repairBike() {
    while (true) {
        mysqlpp::StoreQueryResult activeRepair;
        if (!Util::runQuery(activeRepair, "Failed to query ongoing repair", Query::getActiveRepairForStaff, db, currentUserID)) return;

        if (!activeRepair.empty()) {
            const mysqlpp::Row& ticket = activeRepair[0];
            int repairID = static_cast<int>(ticket["RepairID"]);
            int bikeID = static_cast<int>(ticket["BikeID"]);
            string modelName = string(ticket["ModelName"]);
            string locationName = string(ticket["LocationName"]);
            bool hasRepairCost = !ticket["RepairCost"].is_null();
            double repairCost = hasRepairCost ? static_cast<double>(ticket["RepairCost"]) : 0.0;

            string info = "Repair ID        : #" + to_string(repairID) + "\n"
                        + "Bike ID          : #" + to_string(bikeID) + " (" + modelName + ")\n"
                        + "Location         : " + locationName + "\n"
                        + "Bike State       : " + getStateDisplayName(ticket["State"].at(0)) + "\n"
                        + "Date Reported    : " + string(ticket["DateReported"]) + "\n"
                        + "Issue Description: " + string(ticket["Description"]) + "\n"
                        + "Repair Cost      : " + (hasRepairCost ? ("RM " + Util::formatNumber(repairCost)) : "Not entered yet") + "\n";

            const string options[] = {
                hasRepairCost ? "Update Repair Cost" : "Input Repair Cost",
                "Finish Repair",
                "Go Back"
            };

            switch (Util::selectMenu("Ongoing Bike Repair", options, 58, info)) {
                case 1: {
                    Util::printHeader("Enter Repair Cost", 50, '-');
                    if (hasRepairCost) cout << "Current Cost: RM " << Util::formatNumber(repairCost) << "\n\n";
                    double inputCost = Util::getInput<double>("Enter repair cost in RM (e.g. 15.50 or 0 for free): ");
                    if (inputCost < 0.0) {
                        Util::showMessage("[ERROR] Invalid amount entered.");
                    } else if (Util::runQuery("Failed to update cost", Query::updateField<double>, db, "REPAIR", "RepairID", repairID, "RepairCost", inputCost)) {
                        Util::showMessage("[SUCCESS] Repair cost set to RM " + Util::formatNumber(inputCost) + ".");
                    }
                    break;
                }
                case 2:
                    if (!hasRepairCost) {
                        Util::showMessage("[ERROR] You must enter the repair cost before finishing the repair!");
                        break;
                    }
                    Util::printHeader("Finish Repair Confirmation", 55, '-');
                    cout << "Bike ID     : #" << bikeID << " (" << modelName << ")\n"
                         << "Location    : " << locationName << "\n"
                         << "Repair Cost : RM " << Util::formatNumber(repairCost) << "\n";
                    Util::printDivider(55, '-');

                    if (Util::confirm("Are you sure you want to finish this repair and mark Bike #" + to_string(bikeID) + " as Available? (y/n): ") &&
                        Util::runQuery("Failed to finish repair", Query::completeRepair, db, repairID, bikeID)) {
                        Util::showMessage("[SUCCESS] Repair #" + to_string(repairID) + " completed successfully!\n"
                                          "Bike #" + to_string(bikeID) + " is now Available ('A') at " + locationName + ".");
                        return;
                    }
                    break;
                case 3:
                    return;
            }
            continue;
        }

        string stationName;
        int stationID = selectLocation(db, stationName, "Select Location with Damaged Bikes");
        if (stationID <= 0) return;

        while (true) {
            mysqlpp::StoreQueryResult bikeResult;
            Util::PageChoice bikePage = Util::paginate(
                bikeResult, { "DAMAGED BIKES - " + stationName, "Start Repair on Bike", 3,
                              "No damaged bikes currently at " + stationName + "." },
                Query::getDamagedBikesByStation, db, stationID);
            if (bikePage.id <= 0 || bikePage.rowIndex < 0) break;

            int existingRepairID = static_cast<int>(bikeResult[bikePage.rowIndex]["RawRepairID"]);
            if (existingRepairID > 0) cout << "Reported Issue: " << bikeResult[bikePage.rowIndex][2] << "\n";

            if (Util::confirm("Are you sure you want to start repairing Bike #" + to_string(bikePage.id)
                              + " (" + string(bikeResult[bikePage.rowIndex][1]) + ")? (y/n): ")) {
                string description = (existingRepairID > 0) ? "" : Util::readLine("Enter reported issue (what went wrong): ");
                if (Util::runQuery("Failed to start repair", Query::startRepair, db, currentUserID, bikePage.id, existingRepairID, description)) {
                    Util::showMessage("[SUCCESS] Repair started for Bike #" + to_string(bikePage.id)
                                      + "!\nBike state updated to Under Repair ('R').");
                    break;
                }
            }
        }
    }
}
