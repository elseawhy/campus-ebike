#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

BikeManagement::SelectedBike BikeManagement::selectBike(Database& db,
                                                        int locationID,
                                                        char state,
                                                        const string& header) {
    mysqlpp::StoreQueryResult result;
    try {
        result = Query::getBikes(db, locationID, state);
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Failed to query bikes: " << exception.what() << "\n\n";
        Util::pause();
        return {};
    }

    if (result.empty()) {
        cout << (state == 'A' ? "No available bikes currently at this location.\n"
                              : "No bikes found matching the criteria.\n");
        Util::pause();
        return {};
    }

    int rowIndex = -1;
    int selectedID = Util::paginate(result, header.empty() ? "ALL BIKES" : header, "Select Bike",
                                    (locationID > 0) ? 3 : 4, &rowIndex);
    if (selectedID <= 0 || rowIndex < 0) {
        return {};
    }
    return {
        selectedID,
        string(result[rowIndex]["Model Name"]),
        static_cast<double>(result[rowIndex]["RawHourlyRate"])
    };
}

void BikeManagement::viewSelectBike() {
    while (true) {
        int selectedID = selectBike(db).id;
        if (selectedID <= 0) {
            break;
        }

        // Inspect and manage selected bike
        bool inBikeDetails = true;
        string statusMessage;
        while (inBikeDetails) {
            mysqlpp::StoreQueryResult bikeResult;
            try {
                bikeResult = Query::getBikeDetails(db, selectedID);
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                Util::pause();
                break;
            }

            if (bikeResult.empty()) {
                cout << "[ERROR] Bike ID #" << selectedID << " no longer exists.\n\n";
                Util::pause();
                break;
            }

            char currentState = bikeResult[0]["State"].at(0);

            string info = "  Model:            " + string(bikeResult[0]["ModelName"]) + "\n"
                        + "  Current Location: " + string(bikeResult[0]["LocationName"]) + "\n"
                        + "  Current State:    " + getStateDisplayName(currentState) + " (" + currentState + ")\n";
            if (!statusMessage.empty()) {
                info += "  " + statusMessage + "\n";
            }

            int action = 0;
            if (currentRole == 'A') {
                const string options[] = {
                    "Change Location", "Change Bike State", "Delete Bike", "Return to Bike List"
                };
                action = Util::selectMenu("Selected Bike #" + to_string(selectedID), options, 62, info);
            } else {
                const string options[] = {
                    "Change Location", "Change Bike State", "Return to Bike List"
                };
                const int staffActions[] = {0, 1, 2, 4};
                action = staffActions[Util::selectMenu("Selected Bike #" + to_string(selectedID), options, 62, info)];
            }
            statusMessage.clear();

            if (action != 4 && currentState == 'I') {
                cout << "[ERROR] Bike #" << selectedID << " is currently In Use ('I').\n"
                     << "Please end or mark it stolen from Rental Management first.\n\n";
                Util::pause();
                continue;
            }

            switch (action) {
                case 1: {
                    string newLocationName;
                    int newLocationID = selectLocation(db, &newLocationName, nullptr, "Relocate Bike #" + to_string(selectedID));
                    if (newLocationID > 0) {
                        try {
                            Query::updateBikeLocation(db, selectedID, newLocationID);
                            statusMessage = "[SUCCESS] Bike #" + to_string(selectedID) + " relocated to " + newLocationName + "!";
                        } catch (const mysqlpp::Exception& exception) {
                            Util::clearScreen();
                            cerr << "[ERROR] Location update failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    }
                    break;
                }
                case 2: {
                    // Change State
                    const string stateOptions[] = {
                        "Available (A)",
                        "Low Battery (L)",
                        "Charging (C)",
                        "Damaged (D)",
                        "Stolen (S)",
                        "Cancel"
                    };
                    int stateChoice = Util::selectMenu("Change State - Bike #" + to_string(selectedID), stateOptions, 55,
                        "  Current State: " + getStateDisplayName(currentState) + " (" + currentState + ")\n");
                    char newState = (stateChoice >= 1 && stateChoice <= 5) ? "ALCDS"[stateChoice - 1] : '\0';
                    if (newState != '\0') {
                        try {
                            Query::updateBikeState(db, selectedID, newState);
                            if (newState == 'S') {
                                Util::clearScreen();
                                cout << "[SUCCESS] Bike #" << selectedID << " marked as Stolen (S).\n\n";
                                Util::pause();
                                inBikeDetails = false;
                            } else {
                                statusMessage = "[SUCCESS] Bike #" + to_string(selectedID) + " state updated to " + getStateDisplayName(newState) + "!";
                            }
                        } catch (const mysqlpp::Exception& exception) {
                            Util::clearScreen();
                            cerr << "[ERROR] State update failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    }
                    break;
                }
                case 3: {
                    // Delete Bike (Admin Only)
                    Util::printHeader("Delete Bike: #" + to_string(selectedID), 55, '-');
                    cout << "WARNING: Deleting a bike will remove it from active service.\n\n";

                    string reason = Util::readLine("Enter reason for deletion (or 0 to cancel): ");
                    if (reason.empty() || reason == "0") {
                        statusMessage = "Deletion cancelled.";
                        break;
                    }

                    if (Util::confirm("Are you sure you want to delete Bike #" + to_string(selectedID) + "? (y/n): ")) {
                        try {
                            Query::deleteBike(db, selectedID, reason);
                            Util::clearScreen();
                            cout << "[SUCCESS] Bike #" << selectedID << " deleted from active service.\n\n";
                            Util::pause();
                            inBikeDetails = false; // bike deleted, return to list
                        } catch (const mysqlpp::Exception& exception) {
                            Util::clearScreen();
                            cerr << "[ERROR] Delete failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    } else {
                        statusMessage = "Deletion cancelled.";
                    }
                    break;
                }
                case 4:
                    inBikeDetails = false;
                    break;
            }
        }
    }
}

void BikeManagement::viewDeletedBike() {
    while (true) {
        mysqlpp::StoreQueryResult result;
        try {
            result = Query::getDeletedBikes(db);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query deleted bikes: " << exception.what() << "\n\n";
            Util::pause();
            return;
        }

        if (result.empty()) {
            Util::clearScreen();
            cout << "No deleted bikes found in the system.\n\n";
            Util::pause();
            return;
        }

        int rowIndex = -1;
        int selectedID = Util::paginate(result, "DELETED BIKES", "Select Bike", 5, &rowIndex);
        if (selectedID <= 0 || rowIndex < 0) {
            break;
        }

        const mysqlpp::Row& row = result[rowIndex];
        Util::clearScreen();
        Util::printHeader("Deleted Bike #" + to_string(selectedID), 55, '=');
        cout << "Model:            " << row["Model Name"] << "\n"
             << "Last Location:    " << row["Last Location"] << "\n"
             << "State:            Disposed (X)\n"
             << "Deletion Date:    " << row["Deletion Date"] << "\n"
             << "Deletion Reason:  " << row["Deletion Reason"] << "\n";
        Util::printDivider(55, '=');
        Util::pause();
    }
}

void BikeManagement::viewStolenBike() {
    while (true) {
        mysqlpp::StoreQueryResult result;
        try {
            result = Query::getStolenBikes(db);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query stolen bikes: " << exception.what() << "\n\n";
            Util::pause();
            return;
        }

        if (result.empty()) {
            Util::clearScreen();
            cout << "No stolen bikes found in the system.\n\n";
            Util::pause();
            return;
        }

        int rowIndex = -1;
        int selectedID = Util::paginate(result, "STOLEN BIKES", "Manage Bike", 5, &rowIndex);
        if (selectedID <= 0 || rowIndex < 0) {
            break;
        }

        const mysqlpp::Row& row = result[rowIndex];
        string modelName = string(row["Model Name"]);
        string info = "  Model:          " + modelName + "\n"
                    + "  Last Location:  " + string(row["Last Location"]) + "\n"
                    + "  Last User:      " + string(row["Last User"]) + "\n"
                    + "  Stolen Date:    " + string(row["Stolen Date"]) + "\n";

        int action = 0;
        if (currentRole == 'A') {
            const string options[] = {
                "Recover Bike", "Dispose Bike Permanently", "Return to Stolen Bikes"
            };
            action = Util::selectMenu("Stolen Bike #" + to_string(selectedID), options, 55, info);
        } else {
            const string options[] = {
                "Recover Bike", "Return to Stolen Bikes"
            };
            int staffChoice = Util::selectMenu("Stolen Bike #" + to_string(selectedID), options, 55, info);
            action = (staffChoice == 1) ? 1 : 3;
        }

        if (action == 1) {
            while (true) {
                string stationName;
                int availableSlots = 0;
                int stationID = selectLocation(db, &stationName, &availableSlots,
                    "Recover Bike #" + to_string(selectedID) + " - Select Dock Location");
                if (stationID <= 0) {
                    break;
                }
                if (availableSlots <= 0) {
                    Util::clearScreen();
                    cout << "[ERROR] Location '" << stationName << "' has no free docking slots.\n\n";
                    Util::pause();
                    continue;
                }

                const string recoveryStates[] = {
                    "Available (A)", "Low Battery (L)", "Damaged (D)", "Cancel"
                };
                int stateChoice = Util::selectMenu("Select Recovered Condition", recoveryStates, 55,
                    "  Bike: #" + to_string(selectedID) + " (" + modelName + ")\n"
                    + "  Dock: " + stationName + "\n");
                char recoveredState = (stateChoice >= 1 && stateChoice <= 3) ? "ALD"[stateChoice - 1] : '\0';
                if (recoveredState == '\0') {
                    break;
                }

                if (Util::confirm("Recover Bike #" + to_string(selectedID) + " to " + stationName
                                  + " as " + getStateDisplayName(recoveredState) + "? (y/n): ")) {
                    try {
                        Query::recoverBike(db, selectedID, stationID, recoveredState);
                        Util::clearScreen();
                        cout << "[SUCCESS] Bike #" << selectedID << " recovered to " << stationName
                             << " (" << getStateDisplayName(recoveredState) << ")!\n\n";
                        Util::pause();
                    } catch (const mysqlpp::Exception& exception) {
                        Util::clearScreen();
                        cerr << "[ERROR] Recovery failed: " << exception.what() << "\n\n";
                        Util::pause();
                    }
                }
                break;
            }
        } else if (action == 2 && currentRole == 'A') {
            Util::printHeader("Dispose Stolen Bike #" + to_string(selectedID), 55, '-');
            cout << "WARNING: Permanently disposing this bike moves it to Deleted Bikes (X).\n\n";
            string reason = Util::readLine("Enter disposal reason (or 0 to cancel): ");
            if (!reason.empty() && reason != "0" &&
                Util::confirm("Permanently dispose Bike #" + to_string(selectedID) + "? (y/n): ")) {
                try {
                    Query::deleteBike(db, selectedID, reason);
                    Util::clearScreen();
                    cout << "[SUCCESS] Bike #" << selectedID << " permanently disposed (X).\n\n";
                    Util::pause();
                } catch (const mysqlpp::Exception& exception) {
                    Util::clearScreen();
                    cerr << "[ERROR] Disposal failed: " << exception.what() << "\n\n";
                    Util::pause();
                }
            }
        }
    }
}
