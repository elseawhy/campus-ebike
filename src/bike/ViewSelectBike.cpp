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
                               const string& customHeader) {
    size_t currentPage = 0;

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
            Util::printDivider(60, '-');
            if (stateFilter == 'A') {
                cout << "No available bikes currently at this station.\n";
            } else {
                cout << "No bikes found matching the criteria.\n";
            }
            Util::printDivider(60, '-');
            Util::pause();
            return 0;
        }

        size_t totalBikes = result.size();
        size_t totalPages = (totalBikes + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;
        if (currentPage >= totalPages) currentPage = totalPages - 1;

        size_t startIndex = currentPage * Util::PAGE_SIZE;
        size_t endIndex = (startIndex + Util::PAGE_SIZE < totalBikes) ? (startIndex + Util::PAGE_SIZE) : totalBikes;

        bool isStationSpecific = (stationID > 0);

        // Dynamic column width calculation for current page
        size_t columnIdLength       = string("Bike ID").length();
        size_t columnModelLength    = string("Model Name").length();
        size_t columnLocationLength = string("Current Location").length();
        size_t columnStateLength    = string("State").length();
        size_t columnRateLength     = string("Rate (RM/hr)").length();

        for (size_t i = startIndex; i < endIndex; ++i) {
            if (result[i]["BikeID"].length() > columnIdLength) columnIdLength = result[i]["BikeID"].length();
            if (result[i]["ModelName"].length() > columnModelLength) columnModelLength = result[i]["ModelName"].length();
            if (!isStationSpecific && result[i]["LocationName"].length() > columnLocationLength) {
                columnLocationLength = result[i]["LocationName"].length();
            }
            size_t stateLength = getStateDisplayName(result[i]["State"].c_str()[0]).length();
            if (stateLength > columnStateLength) columnStateLength = stateLength;
        }

        size_t padId       = columnIdLength + 2;
        size_t padModel    = columnModelLength + 2;
        size_t padLocation = columnLocationLength + 2;
        size_t padState    = columnStateLength + 2;
        size_t padRate     = columnRateLength + 2;

        size_t tableWidth;
        if (isStationSpecific) {
            tableWidth = padId + padModel + padRate;
        } else {
            tableWidth = padId + padModel + padLocation + padState;
        }

        size_t minimumNavWidth = 68; // "[1] Previous Page | [2] Next Page | [3] Select Bike | [4] Cancel"
        int totalWidth = static_cast<int>(tableWidth > minimumNavWidth ? tableWidth : minimumNavWidth);

        string headerTitle = customHeader.empty() ? "ALL BIKES" : customHeader;
        headerTitle += " (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")";

        Util::printHeader(headerTitle, totalWidth, '=');
        if (isStationSpecific) {
            cout << left << setw(padId)    << "Bike ID"
                 << setw(padModel) << "Model Name"
                 << setw(padRate)  << "Rate (RM/hr)" << "\n";
        } else {
            cout << left << setw(padId)       << "Bike ID"
                 << setw(padModel)    << "Model Name"
                 << setw(padLocation) << "Current Location"
                 << setw(padState)    << "State" << "\n";
        }
        Util::printDivider(totalWidth, '-');

        for (size_t i = startIndex; i < endIndex; ++i) {
            if (isStationSpecific) {
                cout << left << setw(padId)    << result[i]["BikeID"]
                     << setw(padModel) << result[i]["ModelName"]
                     << "RM " << fixed << setprecision(2) << setw(padRate - 3) << static_cast<double>(result[i]["HourlyRate"]) << "\n";
            } else {
                cout << left << setw(padId)       << result[i]["BikeID"]
                     << setw(padModel)    << result[i]["ModelName"]
                     << setw(padLocation) << result[i]["LocationName"]
                     << setw(padState)    << getStateDisplayName(result[i]["State"].c_str()[0]) << "\n";
            }
        }
        Util::printDivider(totalWidth, '-');
        cout << "[1] Previous Page | [2] Next Page | [3] Select Bike | [4] Cancel\n";
        Util::printDivider(totalWidth, '=');

        switch (Util::getChoice()) {
            case 1:
                Util::clearScreen();
                if (currentPage > 0) {
                    currentPage--;
                } else {
                    cout << "Notice: You are already on the first page.\n\n";
                }
                break;
            case 2:
                Util::clearScreen();
                if (currentPage + 1 < totalPages) {
                    currentPage++;
                } else {
                    cout << "Notice: You are already on the last page.\n\n";
                }
                break;
            case 3: {
                int selectedID = Util::getChoice("Enter Bike ID to select (or 0 to cancel): ");
                if (selectedID <= 0) {
                    Util::clearScreen();
                    break;
                }

                int foundIndex = -1;
                for (size_t i = 0; i < totalBikes; ++i) {
                    if (static_cast<int>(result[i]["BikeID"]) == selectedID) {
                        foundIndex = static_cast<int>(i);
                        break;
                    }
                }

                if (foundIndex < 0) {
                    Util::clearScreen();
                    cout << "[ERROR] Bike ID #" << selectedID << " does not exist. Please select from the list.\n\n";
                    Util::pause();
                    break;
                }

                if (selectedModelName != nullptr) {
                    *selectedModelName = result[foundIndex]["ModelName"].c_str();
                }
                if (hourlyRate != nullptr) {
                    *hourlyRate = static_cast<double>(result[foundIndex]["HourlyRate"]);
                }

                Util::clearScreen();
                return selectedID;
            }
            case 4:
                Util::clearScreen();
                return 0;
            default:
                Util::invalidChoice();
        }
    }
}

void BikeManagement::viewSelectBike() {
    while (true) {
        int selectedID = selectBike(0, '\0', nullptr, nullptr, "ALL BIKES");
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
