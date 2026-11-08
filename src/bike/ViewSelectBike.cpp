#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;


void BikeManagement::viewSelectBike() {
    size_t currentPage = 0;
    bool running = true;

    Util::clearScreen();
    while (running) {
        mysqlpp::StoreQueryResult result;

        try {
            result = Query::getAllBikes(db);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query bikes: " << exception.what() << "\n\n";
            Util::pause();
            break;
        }

        if (!result || result.empty()) {
            Util::printDivider(60, '-');
            cout << "No bikes currently in the system.\n";
            Util::printDivider(60, '-');
            Util::pause();
            break;
        }

        size_t totalBikes = result.size();
        size_t totalPages = (totalBikes + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;
        if (currentPage >= totalPages) currentPage = totalPages - 1;

        size_t startIndex = currentPage * Util::PAGE_SIZE;
        size_t endIndex = (startIndex + Util::PAGE_SIZE < totalBikes) ? (startIndex + Util::PAGE_SIZE) : totalBikes;

        // Dynamic column width calculation for current page
        size_t colId    = string("Bike ID").length();
        size_t colModel = string("Model Name").length();
        size_t colLoc   = string("Current Location").length();
        size_t colState = string("State").length();

        for (size_t i = startIndex; i < endIndex; ++i) {
            if (result[i]["BikeID"].length() > colId) colId = result[i]["BikeID"].length();
            if (result[i]["ModelName"].length() > colModel) colModel = result[i]["ModelName"].length();
            if (result[i]["LocationName"].length() > colLoc) colLoc = result[i]["LocationName"].length();
            size_t stateLength = getStateDisplayName(result[i]["State"].c_str()[0]).length();
            if (stateLength > colState) colState = stateLength;
        }

        size_t padId    = colId + 2;
        size_t padModel = colModel + 2;
        size_t padLoc   = colLoc + 2;
        size_t padState = colState;

        size_t tableWidth = padId + padModel + padLoc + padState;
        size_t minNavWidth = 68; // "[1] Previous Page | [2] Next Page | [3] Select Bike | [4] Go Back"
        int totalWidth = static_cast<int>(tableWidth > minNavWidth ? tableWidth : minNavWidth);

        Util::printHeader("ALL BIKES (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")", totalWidth, '=');
        cout << left << setw(padId)    << "Bike ID"
             << setw(padModel) << "Model Name"
             << setw(padLoc)   << "Current Location"
             << setw(padState) << "State" << "\n";
        Util::printDivider(totalWidth, '-');

        for (size_t i = startIndex; i < endIndex; ++i) {
            cout << left << setw(padId)    << result[i]["BikeID"]
                 << setw(padModel) << result[i]["ModelName"]
                 << setw(padLoc)   << result[i]["LocationName"]
                 << setw(padState) << getStateDisplayName(result[i]["State"].c_str()[0]) << "\n";
        }
        Util::printDivider(totalWidth, '-');
        cout << "[1] Previous Page | [2] Next Page | [3] Select Bike | [4] Go Back\n";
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

                // Inspect and manage selected bike
                Util::clearScreen();
                bool bikeSelected = true;
                while (bikeSelected) {
                    mysqlpp::StoreQueryResult bikeResult;
                    try {
                        bikeResult = Query::getBikeDetails(db, selectedID);
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                        Util::pause();
                        break;
                    }

                    if (!bikeResult || bikeResult.empty()) {
                        cout << "[ERROR] Bike ID #" << selectedID << " does not exist.\n\n";
                        Util::pause();
                        break;
                    }

                    Util::printHeader("Selected Bike #" + to_string(selectedID), 55, '=');
                    cout << "Model:    " << bikeResult[0]["ModelName"] << "\n";
                    cout << "Location: " << bikeResult[0]["LocationName"] << "\n";
                    cout << "State:    " << getStateDisplayName(bikeResult[0]["State"].c_str()[0]) << "\n";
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
                            // Change Location
                            Util::clearScreen();
                        try {
                            mysqlpp::StoreQueryResult locationResult = Query::getAllStations(db);

                            if (!locationResult || locationResult.empty()) {
                                cout << "[ERROR] No locations configured.\n\n";
                                Util::pause();
                                break;
                            }

                            size_t locationCurrentPage = 0;
                            size_t locationTotal = locationResult.size();
                            size_t locationTotalPages = (locationTotal + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;

                            int newLocation = -1;
                            while (newLocation < 0) {
                                Util::clearScreen();
                                string header = "Change Station Location";
                                if (locationTotalPages > 1) {
                                    header += " (Page " + to_string(locationCurrentPage + 1) + "/" + to_string(locationTotalPages) + ")";
                                }
                                Util::printHeader(header, 55, '-');
                                cout << "Available Stations:\n";
                                Util::printDivider(55, '-');

                                size_t startIndex = locationCurrentPage * Util::PAGE_SIZE;
                                size_t endIndex = (startIndex + Util::PAGE_SIZE < locationTotal) ? (startIndex + Util::PAGE_SIZE) : locationTotal;

                                for (size_t i = startIndex; i < endIndex; ++i) {
                                    cout << "  [" << locationResult[i]["LocationID"] << "] "
                                         << left << setw(28) << locationResult[i]["LocationName"]
                                         << " (Capacity: " << locationResult[i]["Capacity"] << ")\n";
                                }
                                Util::printDivider(55, '-');
                                cout << "[1] Previous Page | [2] Next Page | [3] Select Station | [4] Cancel\n";
                                Util::printDivider(55, '=');

                                switch (Util::getChoice()) {
                                    case 1:
                                        Util::clearScreen();
                                        if (locationCurrentPage > 0) {
                                            locationCurrentPage--;
                                        } else {
                                            cout << "Notice: You are already on the first page.\n\n";
                                        }
                                        break;
                                    case 2:
                                        Util::clearScreen();
                                        if (locationCurrentPage + 1 < locationTotalPages) {
                                            locationCurrentPage++;
                                        } else {
                                            cout << "Notice: You are already on the last page.\n\n";
                                        }
                                        break;
                                    case 3: {
                                        int selectedStationID = Util::getChoice("Enter Station ID to select (or 0 to cancel): ");
                                        if (selectedStationID <= 0) {
                                            Util::clearScreen();
                                            break;
                                        }
                                        bool found = false;
                                        for (size_t i = 0; i < locationTotal; ++i) {
                                            if (static_cast<int>(locationResult[i]["LocationID"]) == selectedStationID) {
                                                found = true;
                                                newLocation = selectedStationID;
                                                break;
                                            }
                                        }
                                        if (!found) {
                                            Util::clearScreen();
                                            cout << "[ERROR] Invalid Station ID. Please select an ID from the list.\n\n";
                                            Util::pause();
                                        }
                                        break;
                                    }
                                    case 4:
                                        Util::clearScreen();
                                        newLocation = 0; // Cancel
                                        break;
                                    default:
                                        Util::invalidChoice();
                                }
                            }

                            if (newLocation > 0) {
                                Query::updateBikeLocation(db, selectedID, newLocation);
                                Util::clearScreen();
                                cout << "[SUCCESS] Bike #" << selectedID << " location updated!\n\n";
                            } else {
                                Util::clearScreen();
                            }
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Location update failed: " << exception.what() << "\n\n";
                            Util::pause();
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
                        Util::printHeader("Delete Bike #" + to_string(selectedID), 55, '-');
                        cout << "WARNING: Deleting a bike is permanent.\n";
                        cout << "Are you sure you want to delete Bike #" << selectedID << "? (y/n): ";
                        char confirm;
                        cin >> confirm;
                        cin.ignore(numeric_limits<streamsize>::max(), '\n');

                        if (confirm == 'y' || confirm == 'Y') {
                            try {
                                Query::deleteBike(db, selectedID);
                                Util::clearScreen();
                                cout << "[SUCCESS] Bike #" << selectedID << " deleted from system.\n\n";
                                Util::pause();
                                bikeSelected = false; // bike deleted, return to list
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
                        bikeSelected = false;
                        break;
                    default:
                        Util::invalidChoice();
                }
                }
                Util::clearScreen();
                break;
            }
            case 4:
                Util::clearScreen();
                running = false;
                break;
            default:
                Util::invalidChoice();
        }
    }
}
