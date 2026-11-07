#include "bike/BikeManagement.h"
#include "Util.h"
#include <iostream>
#include <iomanip>
#include <algorithm>

using namespace std;
using namespace Util;

void BikeManagement::viewSelectBike() {
    size_t pageSize = 10;
    size_t currentPage = 0;
    bool running = true;

    clearScreen();
    while (running) {
        mysqlpp::StoreQueryResult result;

        try {
            mysqlpp::Query query = db.getConnection().query();
            query << "SELECT b.BikeID, m.ModelName, l.LocationName, b.State "
                  << "FROM BIKE b "
                  << "JOIN MODEL m ON b.ModelID = m.ModelID "
                  << "JOIN LOCATION l ON b.LocationID = l.LocationID "
                  << "ORDER BY b.BikeID ASC;";
            result = query.store();
        } catch (const mysqlpp::Exception& ex) {
            cerr << "[ERROR] Failed to query bikes: " << ex.what() << "\n\n";
            pause();
            break;
        }

        if (!result || result.empty()) {
            printDivider(60, '-');
            cout << "No bikes currently in the system.\n";
            printDivider(60, '-');
            pause();
            break;
        }

        size_t totalBikes = result.size();
        size_t totalPages = (totalBikes + pageSize - 1) / pageSize;
        if (currentPage >= totalPages) currentPage = totalPages - 1;

        size_t startIndex = currentPage * pageSize;
        size_t endIndex = min(startIndex + pageSize, totalBikes);

        printHeader("ALL BIKES (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")", 78, '=');
        cout << left << setw(10) << "Bike ID"
             << setw(26) << "Model Name"
             << setw(24) << "Current Location"
             << setw(18) << "State" << "\n";
        printDivider(78, '-');

        for (size_t i = startIndex; i < endIndex; ++i) {
            cout << left << setw(10) << result[i]["BikeID"]
                 << setw(26) << result[i]["ModelName"].c_str()
                 << setw(24) << result[i]["LocationName"].c_str()
                 << setw(18) << getStateDisplayName(result[i]["State"].c_str()) << "\n";
        }
        printDivider(78, '-');
        cout << "[1] Previous Page | [2] Next Page | [3] Select Bike | [4] Go Back\n";
        printDivider(78, '=');

        switch (getChoice()) {
            case 1:
                clearScreen();
                if (currentPage > 0) {
                    currentPage--;
                } else {
                    cout << "Notice: You are already on the first page.\n\n";
                }
                break;
            case 2:
                clearScreen();
                if (currentPage + 1 < totalPages) {
                    currentPage++;
                } else {
                    cout << "Notice: You are already on the last page.\n\n";
                }
                break;
            case 3: {
                int selectedID = getChoice("Enter Bike ID to select (or 0 to cancel): ");
                if (selectedID <= 0) {
                    clearScreen();
                    break;
                }

                // Inspect and manage selected bike
                clearScreen();
                bool bikeSelected = true;
                while (bikeSelected) {
                    mysqlpp::StoreQueryResult bikeRes;
                    try {
                        mysqlpp::Query q = db.getConnection().query();
                        q << "SELECT b.BikeID, m.ModelName, l.LocationName, b.State "
                          << "FROM BIKE b "
                          << "JOIN MODEL m ON b.ModelID = m.ModelID "
                          << "JOIN LOCATION l ON b.LocationID = l.LocationID "
                          << "WHERE b.BikeID = " << selectedID << ";";
                        bikeRes = q.store();
                    } catch (const mysqlpp::Exception& ex) {
                        cerr << "[ERROR] Query failed: " << ex.what() << "\n\n";
                        pause();
                        break;
                    }

                    if (!bikeRes || bikeRes.empty()) {
                        cout << "[ERROR] Bike ID #" << selectedID << " does not exist.\n\n";
                        pause();
                        break;
                    }

                    printHeader("Selected Bike #" + to_string(selectedID), 55, '=');
                    cout << "Model:    " << bikeRes[0]["ModelName"] << "\n";
                    cout << "Location: " << bikeRes[0]["LocationName"] << "\n";
                    cout << "State:    " << getStateDisplayName(bikeRes[0]["State"].c_str()) << "\n";
                    printDivider(55, '-');
                    cout << "1. Change Station Location\n";
                    cout << "2. Change Bike State\n";
                    if (currentRole == "A") {
                        cout << "3. Delete Bike\n";
                        cout << "4. Return to Bike List\n";
                    } else {
                        cout << "3. Return to Bike List\n";
                    }
                    printDivider(55, '=');

                    int bikeChoice = getChoice();
                    if (bikeChoice == 1) {
                        // Change Location
                        clearScreen();
                        try {
                            mysqlpp::Query q = db.getConnection().query();
                            q << "SELECT LocationID, LocationName, Capacity FROM LOCATION ORDER BY LocationID ASC;";
                            mysqlpp::StoreQueryResult locRes = q.store();

                            if (!locRes || locRes.empty()) {
                                cout << "[ERROR] No locations configured.\n\n";
                                pause();
                                continue;
                            }

                            cout << "Available Stations:\n";
                            printDivider(55, '-');
                            for (size_t i = 0; i < locRes.size(); ++i) {
                                cout << "  [" << locRes[i]["LocationID"] << "] "
                                     << locRes[i]["LocationName"] << " (Capacity: " << locRes[i]["Capacity"] << ")\n";
                            }
                            printDivider(55, '-');

                            int newLoc = getChoice("Enter new Station ID (or 0 to cancel): ");
                            if (newLoc > 0) {
                                q.reset();
                                q << "UPDATE BIKE SET LocationID = " << newLoc << " WHERE BikeID = " << selectedID << ";";
                                q.execute();
                                clearScreen();
                                cout << "[SUCCESS] Bike #" << selectedID << " location updated!\n\n";
                            } else {
                                clearScreen();
                            }
                        } catch (const mysqlpp::Exception& ex) {
                            cerr << "[ERROR] Location update failed: " << ex.what() << "\n\n";
                            pause();
                        }
                    } else if (bikeChoice == 2) {
                        // Change State
                        clearScreen();
                        cout << "Select new State for Bike #" << selectedID << ":\n";
                        cout << "  [1] Available (A)\n";
                        cout << "  [2] Low Battery (L)\n";
                        cout << "  [3] Charging (C)\n";
                        cout << "  [4] Damaged (D)\n";
                        cout << "  [5] Cancel\n";

                        int st = getChoice("Choice: ");
                        string newState = (st == 1) ? "A" : (st == 2) ? "L" : (st == 3) ? "C" : (st == 4) ? "D" : "";
                        if (!newState.empty()) {
                            try {
                                mysqlpp::Query q = db.getConnection().query();
                                q << "UPDATE BIKE SET State = " << mysqlpp::quote << newState
                                  << " WHERE BikeID = " << selectedID << ";";
                                q.execute();
                                clearScreen();
                                cout << "[SUCCESS] Bike #" << selectedID << " state updated to " 
                                     << getStateDisplayName(newState) << "!\n\n";
                            } catch (const mysqlpp::Exception& ex) {
                                cerr << "[ERROR] State update failed: " << ex.what() << "\n\n";
                                pause();
                            }
                        } else {
                            clearScreen();
                        }
                    } else if (currentRole == "A" && bikeChoice == 3) {
                        // Delete Bike (Admin Only)
                        clearScreen();
                        printHeader("Delete Bike #" + to_string(selectedID), 55, '-');
                        cout << "WARNING: Deleting a bike is permanent.\n";
                        cout << "Are you sure you want to delete Bike #" << selectedID << "? (y/n): ";
                        char confirm;
                        cin >> confirm;

                        if (confirm == 'y' || confirm == 'Y') {
                            try {
                                mysqlpp::Query q = db.getConnection().query();
                                q << "DELETE FROM BIKE WHERE BikeID = " << selectedID << ";";
                                q.execute();
                                clearScreen();
                                cout << "[SUCCESS] Bike #" << selectedID << " deleted from system.\n\n";
                                pause();
                                bikeSelected = false; // bike deleted, return to list
                            } catch (const mysqlpp::Exception& ex) {
                                cerr << "[ERROR] Delete failed: " << ex.what() << "\n\n";
                                pause();
                            }
                        } else {
                            clearScreen();
                            cout << "Deletion cancelled.\n\n";
                        }
                    } else if ((currentRole == "A" && bikeChoice == 4) || (currentRole != "A" && bikeChoice == 3)) {
                        clearScreen();
                        bikeSelected = false;
                    } else {
                        invalidChoice();
                    }
                }
                clearScreen();
                break;
            }
            case 4:
                clearScreen();
                running = false;
                break;
            default:
                invalidChoice();
        }
    }
}
