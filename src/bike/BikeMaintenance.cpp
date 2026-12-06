#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

// --- Charging Workflow ---

struct ChargeMode {
    char oldState;
    char newState;
    const char* listPrefix;
    const char* batchPrefix;
    const char* stateLabel;
    const char* actionVerb;
    const char* resultSuffix;
};

static const ChargeMode& getChargeMode(bool plugIn) {
    static const ChargeMode plugInMode = {
        'L', 'C', "Low Battery Bikes at ", "Plug In ALL Low Battery Bikes - ",
        "low battery", "plug in", "plugged in and charging (State: C)!"
    };
    static const ChargeMode unplugMode = {
        'C', 'A', "Charging Bikes at ", "Unplug ALL Full Bikes - ",
        "charging", "unplug", "unplugged and set to Available (State: A)!"
    };
    return plugIn ? plugInMode : unplugMode;
}

static void chargeSingleBike(Database& db, int stationID, const string& stationName, bool plugIn) {
    const ChargeMode& mode = getChargeMode(plugIn);
    string emptyNotice = string("[NOTICE] No ") + mode.stateLabel + " bikes currently at " + stationName + ".";

    while (true) {
        BikeManagement::SelectedBike bike = BikeManagement::selectBike(
            db, stationID, mode.oldState, mode.listPrefix + stationName, false, emptyNotice);
        if (bike.id <= 0) return;

        int updatedRows = 0;
        if (!Util::runQueryResult(updatedRows, string("Failed to ") + mode.actionVerb + " bike",
                                  Query::batchUpdateBikeState, db, stationID, mode.oldState, mode.newState, bike.id)) {
            return;
        }
        Util::showMessage(updatedRows > 0
            ? ("[SUCCESS] Bike #" + to_string(bike.id) + " (" + bike.modelName + ") is now " + mode.resultSuffix)
            : ("[ERROR] Bike #" + to_string(bike.id) + " could not be updated."));
    }
}

static void chargeBatchBikes(Database& db, int stationID, const string& stationName, bool plugIn) {
    const ChargeMode& mode = getChargeMode(plugIn);
    mysqlpp::StoreQueryResult bikes;
    if (!Util::fetchResult(
            bikes,
            string("Failed to ") + mode.actionVerb + " bikes",
            string("[NOTICE] No ") + mode.stateLabel + " bikes currently at " + stationName + ".",
            Query::getBikes, db, stationID, mode.oldState, false, false)) {
        return;
    }

    Util::printHeader(mode.batchPrefix + stationName, 65, '=');
    cout << "Found " << bikes.size() << " " << mode.stateLabel << " bike(s) to " << mode.actionVerb << ":\n";
    for (size_t i = 0; i < bikes.size(); ++i) {
        cout << "  - Bike #" << bikes[i]["Bike ID"] << " (" << bikes[i]["Model Name"] << ")\n";
    }
    Util::printDivider(65, '-');

    if (!Util::confirm(string("Are you sure you want to ") + mode.actionVerb + " ALL " + to_string(bikes.size()) + " bike(s)? (y/n): ")) {
        Util::showMessage("Batch operation cancelled.");
        return;
    }

    int updatedRows = 0;
    if (Util::runQueryResult(updatedRows, string("Failed to ") + mode.actionVerb + " bikes",
                             Query::batchUpdateBikeState, db, stationID, mode.oldState, mode.newState, 0)) {
        Util::showMessage("[SUCCESS] " + to_string(updatedRows) + " bike(s) " + mode.resultSuffix);
    }
}

void BikeManagement::chargeBike() {
    while (true) {
        string stationName;
        int stationID = selectLocation(db, stationName, "Select Location to Charge Bikes");
        if (stationID <= 0) return;

        while (true) {
            long long lowBattery = 0, charging = 0;
            Util::runQuery("Failed to query counts", Query::getStationBatteryCounts, db, stationID, lowBattery, charging);

            string info = "Location          : " + stationName + " (ID #" + to_string(stationID) + ")\n"
                        + "Low Battery ('L') : " + to_string(lowBattery) + " bike(s)\n"
                        + "Charging    ('C') : " + to_string(charging) + " bike(s)\n";

            const string options[] = {
                "Plug In a Bike (Select from list)",
                "Plug In ALL Low Battery Bikes",
                "Unplug a Bike (Select from list)",
                "Unplug ALL Full Bikes",
                "Change Location",
                "Return to Bike Management"
            };

            int choice = Util::selectMenu("Charging Hub: " + stationName, options, 60, info);
            if (choice == 5) break;
            if (choice == 6) return;
            if (choice == 1 || choice == 3) chargeSingleBike(db, stationID, stationName, choice == 1);
            else chargeBatchBikes(db, stationID, stationName, choice == 2);
        }
    }
}

// --- Repair Workflow ---

void BikeManagement::repairBike() {
    while (true) {
        mysqlpp::StoreQueryResult activeRepair;
        if (!Util::runQueryResult(activeRepair, "Failed to query ongoing repair", Query::getActiveRepairForStaff, db, currentUserID)) {
            return;
        }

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
                        + "Repair Cost      : " + (hasRepairCost ? ("RM " + Util::formatMoney(repairCost)) : "Not entered yet") + "\n";

            const string options[] = {
                hasRepairCost ? "Update Repair Cost" : "Input Repair Cost",
                "Finish Repair",
                "Go Back"
            };

            switch (Util::selectMenu("Ongoing Bike Repair", options, 58, info)) {
                case 1: {
                    Util::printHeader("Enter Repair Cost", 50, '-');
                    if (hasRepairCost) cout << "Current Cost: RM " << Util::formatMoney(repairCost) << "\n\n";
                    double inputCost = Util::getInput<double>("Enter repair cost in RM (e.g. 15.50 or 0 for free): ");
                    if (inputCost < 0.0) {
                        Util::showMessage("[ERROR] Invalid amount entered.");
                    } else if (Util::runQuery("Failed to update cost", Query::updateField<double>, db, "REPAIR", "RepairID", repairID, "RepairCost", inputCost)) {
                        Util::showMessage("[SUCCESS] Repair cost set to RM " + Util::formatMoney(inputCost) + ".");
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
                         << "Repair Cost : RM " << Util::formatMoney(repairCost) << "\n";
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
            int rowIndex = -1;
            int bikeID = Util::fetchAndPaginate(
                bikeResult, "Query failed", "No damaged bikes currently at " + stationName + ".",
                "DAMAGED BIKES - " + stationName, "Start Repair on Bike", 3, &rowIndex,
                Query::getDamagedBikesByStation, db, stationID);
            if (bikeID <= 0 || rowIndex < 0) break;

            int existingRepairID = static_cast<int>(bikeResult[rowIndex]["RawRepairID"]);
            if (existingRepairID > 0) cout << "Reported Issue: " << bikeResult[rowIndex][2] << "\n";

            if (Util::confirm("Are you sure you want to start repairing Bike #" + to_string(bikeID)
                              + " (" + string(bikeResult[rowIndex][1]) + ")? (y/n): ")) {
                string description = (existingRepairID > 0) ? "" : Util::readLine("Enter reported issue (what went wrong): ");
                if (Util::runQuery("Failed to start repair", Query::startRepair, db, currentUserID, bikeID, existingRepairID, description)) {
                    Util::showMessage("[SUCCESS] Repair started for Bike #" + to_string(bikeID)
                                      + "!\nBike state updated to Under Repair ('R').");
                    break;
                }
            }
        }
    }
}
