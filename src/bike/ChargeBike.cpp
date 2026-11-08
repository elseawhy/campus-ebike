#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;


void BikeManagement::chargeBike() {
    bool inChargeMenu = true;

    Util::clearScreen();
    while (inChargeMenu) {
        mysqlpp::StoreQueryResult locRes;
        try {
            locRes = Query::getAllStations(db);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query stations: " << exception.what() << "\n\n";
            Util::pause();
            break;
        }

        if (!locRes || locRes.empty()) {
            cout << "[NOTICE] No campus stations found in database.\n";
            Util::pause();
            break;
        }

        size_t locationCurrentPage = 0;
        size_t locationTotal = locRes.size();
        size_t locationTotalPages = (locationTotal + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;

        int stationID = -1;
        string stationName = "";

        while (stationID < 0) {
            Util::clearScreen();
            string header = "Select Your Current Station";
            if (locationTotalPages > 1) {
                header += " (Page " + to_string(locationCurrentPage + 1) + "/" + to_string(locationTotalPages) + ")";
            }
            Util::printHeader(header, 60, '=');
            cout << "Campus Stations:\n";
            Util::printDivider(60, '-');

            size_t startIndex = locationCurrentPage * Util::PAGE_SIZE;
            size_t endIndex = (startIndex + Util::PAGE_SIZE < locationTotal) ? (startIndex + Util::PAGE_SIZE) : locationTotal;

            for (size_t i = startIndex; i < endIndex; ++i) {
                cout << "[" << locRes[i]["LocationID"] << "] "
                     << left << setw(30) << locRes[i]["LocationName"]
                     << " (Capacity: " << locRes[i]["Capacity"] << ")\n";
            }
            Util::printDivider(60, '-');
            cout << "[1] Previous Page | [2] Next Page | [3] Select Station | [4] Cancel\n";
            Util::printDivider(60, '=');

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
                    int selectedID = Util::getChoice("Enter Station ID to select (or 0 to cancel): ");
                    if (selectedID <= 0) {
                        Util::clearScreen();
                        break;
                    }
                    bool found = false;
                    for (size_t i = 0; i < locationTotal; ++i) {
                        if (static_cast<int>(locRes[i]["LocationID"]) == selectedID) {
                            found = true;
                            stationID = selectedID;
                            stationName = locRes[i]["LocationName"].c_str();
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
                    stationID = 0; // Cancel
                    break;
                default:
                    Util::invalidChoice();
            }
        }

        if (stationID <= 0) break;

        // Station Charging Hub Loop
        bool stationActive = true;
        Util::clearScreen();
        while (stationActive) {
            long long lowCount = 0;
            long long charCount = 0;

            try {
                Query::getStationBatteryCounts(db, stationID, lowCount, charCount);
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Failed to query counts: " << exception.what() << "\n\n";
            }

            Util::printHeader("Charging Hub: " + stationName, 60, '=');
            cout << "Station Location  : " << stationName << " (ID #" << stationID << ")\n";
            cout << "Low Battery ('L') : " << lowCount << " bike(s)\n";
            cout << "Charging    ('C') : " << charCount << " bike(s)\n";
            Util::printDivider(60, '-');
            cout << "1. Plug In Low Battery Bikes ('L' -> 'C')\n";
            cout << "2. Unplug Full Bikes ('C' -> 'A')\n";
            cout << "3. Change Station\n";
            cout << "4. Return to Bike Management\n";
            Util::printDivider(60, '=');

            switch (Util::getChoice()) {
                case 1: {
                    // Plug In ('L' -> 'C')
                    size_t curPage = 0;
                    bool inPlugin = true;

                    Util::clearScreen();
                    while (inPlugin) {
                        mysqlpp::StoreQueryResult bikeRes;
                        try {
                            bikeRes = Query::getBikesByStationAndState(db, stationID, 'L');
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                            Util::pause();
                            break;
                        }

                        if (!bikeRes || bikeRes.empty()) {
                            Util::printDivider(60, '-');
                            cout << "No low battery bikes found at " << stationName << ".\n";
                            Util::printDivider(60, '-');
                            Util::pause();
                            break;
                        }

                        size_t total = bikeRes.size();
                        size_t totalPages = (total + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;
                        if (curPage >= totalPages) curPage = totalPages - 1;

                        size_t startIdx = curPage * Util::PAGE_SIZE;
                        size_t endIdx = (startIdx + Util::PAGE_SIZE < total) ? (startIdx + Util::PAGE_SIZE) : total;

                        Util::printHeader("LOW BATTERY BIKES - " + stationName + " (Page " + to_string(curPage + 1) + "/" + to_string(totalPages) + ")", 68, '=');
                        cout << left << setw(10) << "Bike ID"
                             << setw(36) << "Model Name"
                             << setw(20) << "Current State" << "\n";
                        Util::printDivider(68, '-');

                        for (size_t i = startIdx; i < endIdx; ++i) {
                            cout << left << setw(10) << bikeRes[i]["BikeID"]
                                 << setw(36) << bikeRes[i]["ModelName"]
                                 << setw(20) << "Low Battery (L)" << "\n";
                        }
                        Util::printDivider(68, '-');
                        cout << "[1] Previous Page | [2] Next Page | [3] Plug In Bike | [4] Plug In ALL | [5] Back\n";
                        Util::printDivider(68, '=');

                        switch (Util::getChoice()) {
                            case 1:
                                Util::clearScreen();
                                if (curPage > 0) curPage--;
                                else { cout << "Notice: You are on the first page.\n\n"; }
                                break;
                            case 2:
                                Util::clearScreen();
                                if (curPage + 1 < totalPages) curPage++;
                                else { cout << "Notice: You are on the last page.\n\n"; }
                                break;
                            case 3: {
                                int bID = Util::getChoice("Enter Bike ID to plug in (or 0 to cancel): ");
                                if (bID > 0) {
                                    try {
                                        int rows = Query::batchUpdateBikeState(db, stationID, 'L', 'C', bID);
                                        Util::clearScreen();
                                        if (rows > 0) {
                                            cout << "[SUCCESS] Bike #" << bID << " is now plugged in and charging (State: C)!\n\n";
                                        } else {
                                            cout << "[ERROR] Bike #" << bID << " is not at this station or not in Low Battery state.\n\n";
                                        }
                                        Util::pause();
                                    } catch (const mysqlpp::Exception& exception) {
                                        cerr << "[ERROR] Plug-in failed: " << exception.what() << "\n\n";
                                        Util::pause();
                                    }
                                } else {
                                    Util::clearScreen();
                                }
                                break;
                            }
                            case 4: {
                                cout << "Are you sure you want to plug in ALL " << total << " low battery bike(s) at " << stationName << "? (y/n): ";
                                char confirm;
                                cin >> confirm;
                                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                                if (confirm == 'y' || confirm == 'Y') {
                                    try {
                                        int rows = Query::batchUpdateBikeState(db, stationID, 'L', 'C');
                                        Util::clearScreen();
                                        cout << "[SUCCESS] " << rows << " bike(s) are now plugged in and charging!\n\n";
                                        Util::pause();
                                    } catch (const mysqlpp::Exception& exception) {
                                        cerr << "[ERROR] Batch plug-in failed: " << exception.what() << "\n\n";
                                        Util::pause();
                                    }
                                } else {
                                    Util::clearScreen();
                                    cout << "Batch plug-in cancelled.\n\n";
                                }
                                break;
                            }
                            case 5:
                                Util::clearScreen();
                                inPlugin = false;
                                break;
                            default:
                                Util::invalidChoice();
                        }
                    }
                    Util::clearScreen();
                    break;
                }
                case 2: {
                    // Unplug ('C' -> 'A')
                    size_t curPage = 0;
                    bool inUnplug = true;

                    Util::clearScreen();
                    while (inUnplug) {
                        mysqlpp::StoreQueryResult bikeRes;
                        try {
                            bikeRes = Query::getBikesByStationAndState(db, stationID, 'C');
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                            Util::pause();
                            break;
                        }

                        if (!bikeRes || bikeRes.empty()) {
                            Util::printDivider(60, '-');
                            cout << "No charging bikes currently at " << stationName << ".\n";
                            Util::printDivider(60, '-');
                            Util::pause();
                            break;
                        }

                        size_t total = bikeRes.size();
                        size_t totalPages = (total + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;
                        if (curPage >= totalPages) curPage = totalPages - 1;

                        size_t startIdx = curPage * Util::PAGE_SIZE;
                        size_t endIdx = (startIdx + Util::PAGE_SIZE < total) ? (startIdx + Util::PAGE_SIZE) : total;

                        Util::printHeader("CHARGING BIKES - " + stationName + " (Page " + to_string(curPage + 1) + "/" + to_string(totalPages) + ")", 68, '=');
                        cout << left << setw(10) << "Bike ID"
                             << setw(36) << "Model Name"
                             << setw(20) << "Current State" << "\n";
                        Util::printDivider(68, '-');

                        for (size_t i = startIdx; i < endIdx; ++i) {
                            cout << left << setw(10) << bikeRes[i]["BikeID"]
                                 << setw(36) << bikeRes[i]["ModelName"]
                                 << setw(20) << "Charging (C)" << "\n";
                        }
                        Util::printDivider(68, '-');
                        cout << "[1] Previous Page | [2] Next Page | [3] Unplug Bike | [4] Unplug ALL | [5] Back\n";
                        Util::printDivider(68, '=');

                        switch (Util::getChoice()) {
                            case 1:
                                Util::clearScreen();
                                if (curPage > 0) curPage--;
                                else { cout << "Notice: You are on the first page.\n\n"; }
                                break;
                            case 2:
                                Util::clearScreen();
                                if (curPage + 1 < totalPages) curPage++;
                                else { cout << "Notice: You are on the last page.\n\n"; }
                                break;
                            case 3: {
                                int bID = Util::getChoice("Enter Bike ID to unplug (or 0 to cancel): ");
                                if (bID > 0) {
                                    try {
                                        int rows = Query::batchUpdateBikeState(db, stationID, 'C', 'A', bID);
                                        Util::clearScreen();
                                        if (rows > 0) {
                                            cout << "[SUCCESS] Bike #" << bID << " unplugged and available for riders (State: Available)!\n\n";
                                        } else {
                                            cout << "[ERROR] Bike #" << bID << " is not at this station or not in Charging state.\n\n";
                                        }
                                        Util::pause();
                                    } catch (const mysqlpp::Exception& exception) {
                                        cerr << "[ERROR] Unplug failed: " << exception.what() << "\n\n";
                                        Util::pause();
                                    }
                                } else {
                                    Util::clearScreen();
                                }
                                break;
                            }
                            case 4: {
                                cout << "Are you sure you want to unplug ALL " << total << " charged bike(s) at " << stationName << "? (y/n): ";
                                char confirm;
                                cin >> confirm;
                                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                                if (confirm == 'y' || confirm == 'Y') {
                                    try {
                                        int rows = Query::batchUpdateBikeState(db, stationID, 'C', 'A');
                                        Util::clearScreen();
                                        cout << "[SUCCESS] " << rows << " bike(s) unplugged and set to Available!\n\n";
                                        Util::pause();
                                    } catch (const mysqlpp::Exception& exception) {
                                        cerr << "[ERROR] Batch unplug failed: " << exception.what() << "\n\n";
                                        Util::pause();
                                    }
                                } else {
                                    Util::clearScreen();
                                    cout << "Batch unplug cancelled.\n\n";
                                }
                                break;
                            }
                            case 5:
                                Util::clearScreen();
                                inUnplug = false;
                                break;
                            default:
                                Util::invalidChoice();
                        }
                    }
                    Util::clearScreen();
                    break;
                }
                case 3:
                    // Change Station
                    Util::clearScreen();
                    stationActive = false;
                    break;
                case 4:
                    Util::clearScreen();
                    stationActive = false;
                    inChargeMenu = false;
                    break;
                default:
                    Util::invalidChoice();
            }
        }
    }
}
