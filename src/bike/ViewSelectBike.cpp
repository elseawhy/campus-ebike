#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

BikeManagement::SelectedBike BikeManagement::selectBike(int locationID,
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

    if (!result || result.empty()) {
        if (state == 'A') {
            cout << "No available bikes currently at this location.\n";
        } else {
            cout << "No bikes found matching the criteria.\n";
        }
        Util::pause();
        return {};
    }

    int selectedID = Util::paginate(result, header.empty() ? "ALL BIKES" : header, "Select Bike", (locationID > 0) ? 3 : 4);
    if (selectedID <= 0) {
        return {};
    }
    for (size_t i = 0; i < result.size(); ++i) {
        if (static_cast<int>(result[i][0]) == selectedID) {
            return {
                selectedID,
                string(result[i]["Model Name"]),
                static_cast<double>(result[i]["RawHourlyRate"])
            };
        }
    }
    return {};
}

void BikeManagement::viewSelectBike() {
    while (true) {
        int selectedID = selectBike().id;
        if (selectedID <= 0) {
            break;
        }

        // Inspect and manage selected bike
        bool inBikeDetails = true;
        string statusMessage = "";
        while (inBikeDetails) {
            mysqlpp::StoreQueryResult bikeResult;
            try {
                bikeResult = Query::getBikeDetails(db, selectedID);
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                Util::pause();
                break;
            }

            if (!bikeResult || bikeResult.empty()) {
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
                    "Change Location",
                    "Change Bike State",
                    "Delete Bike",
                    "Return to Bike List"
                };
                action = Util::selectMenu("Selected Bike #" + to_string(selectedID), options, 62, info);
            } else {
                const string options[] = {
                    "Change Location",
                    "Change Bike State",
                    "Return to Bike List"
                };
                action = Util::selectMenu("Selected Bike #" + to_string(selectedID), options, 62, info);
                if (action == 3) action = 4;
            }
            statusMessage = "";

            if (action != 4 && currentState == 'I') {
                cout << "[ERROR] Bike #" << selectedID << " is currently In Use ('I').\n";
                cout << "Please end or mark it stolen from Rental Management first.\n\n";
                Util::pause();
                continue;
            }

            switch (action) {
                case 1: {
                    // Change Location using selectLocation
                    string newLocationName;
                    int newLocationID = selectLocation(&newLocationName, nullptr, "Relocate Bike #" + to_string(selectedID));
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
                        "Cancel"
                    };
                    int stateChoice = Util::selectMenu("Change State - Bike #" + to_string(selectedID), stateOptions, 55,
                        "  Current State: " + getStateDisplayName(currentState) + " (" + currentState + ")\n");
                    char newState = (stateChoice >= 1 && stateChoice <= 4) ? "ALCD"[stateChoice - 1] : '\0';
                    if (newState != '\0') {
                        try {
                            Query::updateBikeState(db, selectedID, newState);
                            statusMessage = "[SUCCESS] Bike #" + to_string(selectedID) + " state updated to " + getStateDisplayName(newState) + "!";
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

        if (!result || result.empty()) {
            Util::clearScreen();
            cout << "No deleted bikes found in the system.\n\n";
            Util::pause();
            return;
        }

        int selectedID = Util::paginate(result, "DELETED BIKES", "Select Bike", 5);
        if (selectedID <= 0) {
            break;
        }

        for (size_t i = 0; i < result.size(); ++i) {
            if (static_cast<int>(result[i][0]) == selectedID) {
                Util::clearScreen();
                Util::printHeader("Deleted Bike #" + to_string(selectedID), 55, '=');
                cout << "Model:            " << result[i]["Model Name"] << "\n";
                cout << "Last Location:    " << result[i]["Last Location"] << "\n";
                cout << "State:            Disposed (X)\n";
                cout << "Deletion Date:    " << result[i]["Deletion Date"] << "\n";
                cout << "Deletion Reason:  " << result[i]["Deletion Reason"] << "\n";
                Util::printDivider(55, '=');
                Util::pause();
                break;
            }
        }
    }
}
