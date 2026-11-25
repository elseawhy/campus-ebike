#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

int BikeManagement::selectBike(int stationID, 
                               char stateFilter, 
                               string* modelName, 
                               double* hourlyRate, 
                               const string& header,
                               int* page) {
    int localPage = 0;
    int& currentPage = (page != nullptr) ? *page : localPage;
    string title = header.empty() ? "ALL BIKES" : header;
    int displayCols = (stationID > 0) ? 3 : 4;

    while (true) {
        mysqlpp::StoreQueryResult result;
        try {
            result = Query::getBikes(db, stationID, stateFilter);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query bikes: " << exception.what() << "\n\n";
            Util::pause();
            return 0;
        }

        if (!result || result.empty()) {
            if (stateFilter == 'A') {
                cout << "No available bikes currently at this station.\n";
            } else {
                cout << "No bikes found matching the criteria.\n";
            }
            Util::pause();
            return 0;
        }

        int selectedID = Util::paginate(result, currentPage, title, "Select Bike", displayCols);
        if (selectedID == 0) {
            return 0;
        }
        if (selectedID > 0) {
            for (size_t i = 0; i < result.size(); ++i) {
                if (static_cast<int>(result[i][0]) == selectedID) {
                    if (modelName != nullptr) {
                        *modelName = result[i]["Model Name"].c_str();
                    }
                    if (hourlyRate != nullptr) {
                        *hourlyRate = static_cast<double>(result[i]["RawHourlyRate"]);
                    }
                    return selectedID;
                }
            }
        }
    }
}

void BikeManagement::viewSelectBike() {
    int currentPage = 0;
    while (true) {
        int selectedID = selectBike(0, '\0', nullptr, nullptr, "ALL BIKES", &currentPage);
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

            char currentState = bikeResult[0]["State"].c_str()[0];

            string info = "  Model:            " + string(bikeResult[0]["ModelName"].c_str()) + "\n"
                        + "  Current Location: " + string(bikeResult[0]["LocationName"].c_str()) + "\n"
                        + "  Current State:    " + getStateDisplayName(currentState) + " (" + currentState + ")\n";
            if (!statusMessage.empty()) {
                info += "  " + statusMessage + "\n";
            }

            int action = 0;
            if (currentRole == 'A') {
                const string options[] = {
                    "Change Station Location",
                    "Change Bike State",
                    "Delete Bike",
                    "Return to Bike List"
                };
                action = Util::selectMenu("Selected Bike #" + to_string(selectedID), options, 62, info);
            } else {
                const string options[] = {
                    "Change Station Location",
                    "Change Bike State",
                    "Return to Bike List"
                };
                action = Util::selectMenu("Selected Bike #" + to_string(selectedID), options, 62, info);
                if (action == 3) action = 4;
            }
            statusMessage = "";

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
                    string stateInfo = "  Current State: " + getStateDisplayName(currentState) + " (" + currentState + ")\n";
                    int stateChoice = Util::selectMenu("Change State - Bike #" + to_string(selectedID), stateOptions, 55, stateInfo);
                    char newState = (stateChoice == 1) ? 'A' : (stateChoice == 2) ? 'L' : (stateChoice == 3) ? 'C' : (stateChoice == 4) ? 'D' : '\0';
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
    int currentPage = 0;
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

        int selectedID = Util::paginate(result, currentPage, "DELETED BIKES", "Select Bike", 5);
        if (selectedID <= 0) {
            break;
        }

        try {
            mysqlpp::StoreQueryResult details = Query::getBikeDetails(db, selectedID);
            if (details && !details.empty()) {
                Util::clearScreen();
                Util::printHeader("Deleted Bike #" + to_string(selectedID), 55, '=');
                cout << "Model:            " << details[0]["ModelName"] << "\n";
                cout << "Last Location:    " << details[0]["LocationName"] << "\n";
                cout << "State:            Disposed (X)\n";
                cout << "Deletion Date:    " << (details[0]["DeletionDate"].is_null() ? "N/A" : details[0]["DeletionDate"].c_str()) << "\n";
                cout << "Deletion Reason:  " << (details[0]["DeletionReason"].is_null() ? "N/A" : details[0]["DeletionReason"].c_str()) << "\n";
                Util::printDivider(55, '=');
                Util::pause();
            }
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
            Util::pause();
        }
    }
}
