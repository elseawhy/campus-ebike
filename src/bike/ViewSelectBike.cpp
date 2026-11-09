#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;

int BikeManagement::selectBike(int stationID, 
                               char stateFilter, 
                               string* selectedModelName, 
                               double* hourlyRate, 
                               const string& customHeader,
                               size_t* pageTracker) {
    size_t localPage = 0;
    size_t& currentPage = (pageTracker != nullptr) ? *pageTracker : localPage;
    string title = customHeader.empty() ? "ALL BIKES" : customHeader;
    size_t displayColumns = (stationID > 0) ? 3 : 4;

    Util::clearScreen();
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

        int selectedID = Util::paginate(result, currentPage, title, "Select Bike", "Enter Bike ID to select (or 0 to cancel): ", displayColumns);
        if (selectedID == 0) {
            return 0;
        }
        if (selectedID > 0) {
            for (size_t i = 0; i < result.size(); ++i) {
                if (static_cast<int>(result[i][0]) == selectedID) {
                    if (selectedModelName != nullptr) {
                        *selectedModelName = result[i]["Model Name"].c_str();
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
    size_t currentPage = 0;
    while (true) {
        int selectedID = selectBike(0, '\0', nullptr, nullptr, "ALL BIKES", &currentPage);
        if (selectedID <= 0) {
            break;
        }

        // Inspect and manage selected bike
        bool inBikeDetails = true;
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

            string modelName = bikeResult[0]["ModelName"].c_str();
            string locationName = bikeResult[0]["LocationName"].c_str();
            char currentState = bikeResult[0]["State"].c_str()[0];

            Util::printHeader("Selected Bike #" + to_string(selectedID), 55, '=');
            cout << "Model:            " << modelName << "\n";
            cout << "Current Location: " << locationName << "\n";
            cout << "Current State:    " << getStateDisplayName(currentState) << " (" << currentState << ")\n";
            Util::printDivider(55, '-');
            int optionNumber = 1;
            cout << optionNumber++ << ". Change Station Location\n";
            cout << optionNumber++ << ". Change Bike State\n";
            if (currentRole == 'A') {
                cout << optionNumber++ << ". Delete Bike\n";
            }
            cout << optionNumber++ << ". Return to Bike List\n";
            Util::printDivider(55, '=');

            int choice = Util::getChoice();
            int action = choice;
            if (currentRole != 'A') {
                if (choice == 3) action = 4;      // Return to Bike List
                else if (choice > 3) action = -1; // Invalid choice
            }

            switch (action) {
                case 1: {
                    // Change Location using selectLocation
                    string newLocationName;
                    int newLocationID = selectLocation(&newLocationName, nullptr, "Relocate Bike #" + to_string(selectedID));
                    if (newLocationID > 0) {
                        try {
                            Query::updateBikeLocation(db, selectedID, newLocationID);
                            Util::clearScreen();
                            cout << "[SUCCESS] Bike #" << selectedID << " relocated to " << newLocationName << "!\n\n";
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Location update failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    }
                    break;
                }
                case 2: {
                    // Change State
                    Util::clearScreen();
                    cout << "Select new State for Bike #" << selectedID << ":\n";
                    cout << "  [1] Available (A)\n";
                    cout << "  [2] Low Battery (L)\n";
                    cout << "  [3] Charging (C)\n";
                    cout << "  [4] Damaged (D)\n";
                    cout << "  [5] Cancel\n";

                    int stateChoice = Util::getChoice("Choice: ");
                    char newState = (stateChoice == 1) ? 'A' : (stateChoice == 2) ? 'L' : (stateChoice == 3) ? 'C' : (stateChoice == 4) ? 'D' : '\0';
                    if (newState != '\0') {
                        try {
                            Query::updateBikeState(db, selectedID, newState);
                            Util::clearScreen();
                            cout << "[SUCCESS] Bike #" << selectedID << " state updated to " 
                                 << getStateDisplayName(newState) << "!\n\n";
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] State update failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    } else {
                        Util::clearScreen();
                    }
                    break;
                }
                case 3: {
                    // Delete Bike (Admin Only)
                    Util::clearScreen();
                    Util::printHeader("Delete Bike: #" + to_string(selectedID), 55, '-');
                    cout << "WARNING: Deleting a bike is permanent.\n";
                    string confirmation = Util::readLine("Are you sure you want to delete Bike #" + to_string(selectedID) + "? (y/n): ");

                    if (!confirmation.empty() && (confirmation[0] == 'y' || confirmation[0] == 'Y')) {
                        try {
                            Query::deleteBike(db, selectedID);
                            Util::clearScreen();
                            cout << "[SUCCESS] Bike #" << selectedID << " deleted from system.\n\n";
                            Util::pause();
                            inBikeDetails = false; // bike deleted, return to list
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Delete failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    } else {
                        Util::clearScreen();
                        cout << "Deletion cancelled.\n\n";
                    }
                    break;
                }
                case 4:
                    Util::clearScreen();
                    inBikeDetails = false;
                    break;
                default:
                    Util::invalidChoice();
            }
        }
        Util::clearScreen();
    }
}
