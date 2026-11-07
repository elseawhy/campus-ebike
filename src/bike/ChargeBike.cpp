#include "bike/BikeManagement.h"
#include "Util.h"
#include <iostream>
#include <iomanip>
#include <algorithm>

using namespace std;
using namespace Util;

void BikeManagement::chargeBike() {
    bool inChargeMenu = true;

    clearScreen();
    while (inChargeMenu) {
        mysqlpp::StoreQueryResult locRes;
        try {
            mysqlpp::Query q = db.getConnection().query();
            q << "SELECT LocationID, LocationName, Capacity FROM LOCATION ORDER BY LocationID ASC;";
            locRes = q.store();
        } catch (const mysqlpp::Exception& ex) {
            cerr << "[ERROR] Failed to query stations: " << ex.what() << "\n\n";
            pause();
            break;
        }

        if (!locRes || locRes.empty()) {
            cout << "[NOTICE] No campus stations found in database.\n";
            pause();
            break;
        }

        printHeader("Select Your Current Station", 60, '=');
        cout << "Campus Stations:\n";
        printDivider(60, '-');
        for (size_t i = 0; i < locRes.size(); ++i) {
            cout << "[" << locRes[i]["LocationID"] << "] "
                 << left << setw(30) << locRes[i]["LocationName"].c_str()
                 << " (Capacity: " << locRes[i]["Capacity"] << ")\n";
        }
        printDivider(60, '-');

        int stationID = getChoice("Enter your current Station ID (or 0 to cancel): ");
        if (stationID <= 0) {
            clearScreen();
            break;
        }

        string stationName = "";
        for (size_t i = 0; i < locRes.size(); ++i) {
            if (static_cast<int>(locRes[i]["LocationID"]) == stationID) {
                stationName = locRes[i]["LocationName"].c_str();
                break;
            }
        }

        if (stationName.empty()) {
            clearScreen();
            cout << "[ERROR] Invalid Station ID entered.\n\n";
            pause();
            continue;
        }

        // Station Charging Hub Loop
        bool stationActive = true;
        clearScreen();
        while (stationActive) {
            long long lowCount = 0;
            long long charCount = 0;

            try {
                mysqlpp::Query q = db.getConnection().query();
                q << "SELECT "
                  << "  COUNT(CASE WHEN State = 'L' THEN 1 END) AS lowCount, "
                  << "  COUNT(CASE WHEN State = 'C' THEN 1 END) AS charCount "
                  << "FROM BIKE WHERE LocationID = " << stationID << ";";
                mysqlpp::StoreQueryResult cntRes = q.store();
                if (cntRes && !cntRes.empty()) {
                    lowCount = static_cast<long long>(cntRes[0]["lowCount"]);
                    charCount = static_cast<long long>(cntRes[0]["charCount"]);
                }
            } catch (const mysqlpp::Exception& ex) {
                cerr << "[ERROR] Failed to query counts: " << ex.what() << "\n\n";
            }

            printHeader("Charging Hub: " + stationName, 60, '=');
            cout << "Station Location  : " << stationName << " (ID #" << stationID << ")\n";
            cout << "Low Battery ('L') : " << lowCount << " bike(s)\n";
            cout << "Charging    ('C') : " << charCount << " bike(s)\n";
            printDivider(60, '-');
            cout << "1. Plug In Low Battery Bikes ('L' -> 'C')\n";
            cout << "2. Unplug Full Bikes ('C' -> 'A')\n";
            cout << "3. Change Station\n";
            cout << "4. Return to Bike Management\n";
            printDivider(60, '=');

            switch (getChoice()) {
                case 1: {
                    // Plug In ('L' -> 'C')
                    size_t pageSize = 10;
                    size_t curPage = 0;
                    bool inPlugin = true;

                    clearScreen();
                    while (inPlugin) {
                        mysqlpp::StoreQueryResult bikeRes;
                        try {
                            mysqlpp::Query q = db.getConnection().query();
                            q << "SELECT b.BikeID, m.ModelName "
                              << "FROM BIKE b "
                              << "JOIN MODEL m ON b.ModelID = m.ModelID "
                              << "WHERE b.LocationID = " << stationID << " AND b.State = 'L' "
                              << "ORDER BY b.BikeID ASC;";
                            bikeRes = q.store();
                        } catch (const mysqlpp::Exception& ex) {
                            cerr << "[ERROR] Query failed: " << ex.what() << "\n\n";
                            pause();
                            break;
                        }

                        if (!bikeRes || bikeRes.empty()) {
                            printDivider(60, '-');
                            cout << "No low battery bikes found at " << stationName << ".\n";
                            printDivider(60, '-');
                            pause();
                            break;
                        }

                        size_t total = bikeRes.size();
                        size_t totalPages = (total + pageSize - 1) / pageSize;
                        if (curPage >= totalPages) curPage = totalPages - 1;

                        size_t startIdx = curPage * pageSize;
                        size_t endIdx = min(startIdx + pageSize, total);

                        printHeader("LOW BATTERY BIKES - " + stationName + " (Page " + to_string(curPage + 1) + "/" + to_string(totalPages) + ")", 68, '=');
                        cout << left << setw(10) << "Bike ID"
                             << setw(36) << "Model Name"
                             << setw(20) << "Current State" << "\n";
                        printDivider(68, '-');

                        for (size_t i = startIdx; i < endIdx; ++i) {
                            cout << left << setw(10) << bikeRes[i]["BikeID"]
                                 << setw(36) << bikeRes[i]["ModelName"].c_str()
                                 << setw(20) << "Low Battery (L)" << "\n";
                        }
                        printDivider(68, '-');
                        cout << "[1] Previous Page | [2] Next Page | [3] Plug In Bike | [4] Plug In ALL | [5] Back\n";
                        printDivider(68, '=');

                        switch (getChoice()) {
                            case 1:
                                clearScreen();
                                if (curPage > 0) curPage--;
                                else { cout << "Notice: You are on the first page.\n\n"; }
                                break;
                            case 2:
                                clearScreen();
                                if (curPage + 1 < totalPages) curPage++;
                                else { cout << "Notice: You are on the last page.\n\n"; }
                                break;
                            case 3: {
                                int bID = getChoice("Enter Bike ID to plug in (or 0 to cancel): ");
                                if (bID > 0) {
                                    try {
                                        mysqlpp::Query q = db.getConnection().query();
                                        q << "UPDATE BIKE SET State = 'C' "
                                          << "WHERE BikeID = " << bID << " AND LocationID = " << stationID << " AND State = 'L';";
                                        mysqlpp::SimpleResult sRes = q.execute();
                                        clearScreen();
                                        if (sRes.rows() > 0) {
                                            cout << "[SUCCESS] Bike #" << bID << " is now plugged in and charging (State: C)!\n\n";
                                        } else {
                                            cout << "[ERROR] Bike #" << bID << " is not at this station or not in Low Battery state.\n\n";
                                        }
                                        pause();
                                    } catch (const mysqlpp::Exception& ex) {
                                        cerr << "[ERROR] Plug-in failed: " << ex.what() << "\n\n";
                                        pause();
                                    }
                                } else {
                                    clearScreen();
                                }
                                break;
                            }
                            case 4: {
                                cout << "Are you sure you want to plug in ALL " << total << " low battery bike(s) at " << stationName << "? (y/n): ";
                                char confirm;
                                cin >> confirm;
                                if (confirm == 'y' || confirm == 'Y') {
                                    try {
                                        mysqlpp::Query q = db.getConnection().query();
                                        q << "UPDATE BIKE SET State = 'C' "
                                          << "WHERE LocationID = " << stationID << " AND State = 'L';";
                                        mysqlpp::SimpleResult sRes = q.execute();
                                        clearScreen();
                                        cout << "[SUCCESS] " << sRes.rows() << " bike(s) are now plugged in and charging!\n\n";
                                        pause();
                                    } catch (const mysqlpp::Exception& ex) {
                                        cerr << "[ERROR] Batch plug-in failed: " << ex.what() << "\n\n";
                                        pause();
                                    }
                                } else {
                                    clearScreen();
                                    cout << "Batch plug-in cancelled.\n\n";
                                }
                                break;
                            }
                            case 5:
                                clearScreen();
                                inPlugin = false;
                                break;
                            default:
                                invalidChoice();
                        }
                    }
                    clearScreen();
                    break;
                }
                case 2: {
                    // Unplug ('C' -> 'A')
                    size_t pageSize = 10;
                    size_t curPage = 0;
                    bool inUnplug = true;

                    clearScreen();
                    while (inUnplug) {
                        mysqlpp::StoreQueryResult bikeRes;
                        try {
                            mysqlpp::Query q = db.getConnection().query();
                            q << "SELECT b.BikeID, m.ModelName "
                              << "FROM BIKE b "
                              << "JOIN MODEL m ON b.ModelID = m.ModelID "
                              << "WHERE b.LocationID = " << stationID << " AND b.State = 'C' "
                              << "ORDER BY b.BikeID ASC;";
                            bikeRes = q.store();
                        } catch (const mysqlpp::Exception& ex) {
                            cerr << "[ERROR] Query failed: " << ex.what() << "\n\n";
                            pause();
                            break;
                        }

                        if (!bikeRes || bikeRes.empty()) {
                            printDivider(60, '-');
                            cout << "No charging bikes currently at " << stationName << ".\n";
                            printDivider(60, '-');
                            pause();
                            break;
                        }

                        size_t total = bikeRes.size();
                        size_t totalPages = (total + pageSize - 1) / pageSize;
                        if (curPage >= totalPages) curPage = totalPages - 1;

                        size_t startIdx = curPage * pageSize;
                        size_t endIdx = min(startIdx + pageSize, total);

                        printHeader("CHARGING BIKES - " + stationName + " (Page " + to_string(curPage + 1) + "/" + to_string(totalPages) + ")", 68, '=');
                        cout << left << setw(10) << "Bike ID"
                             << setw(36) << "Model Name"
                             << setw(20) << "Current State" << "\n";
                        printDivider(68, '-');

                        for (size_t i = startIdx; i < endIdx; ++i) {
                            cout << left << setw(10) << bikeRes[i]["BikeID"]
                                 << setw(36) << bikeRes[i]["ModelName"].c_str()
                                 << setw(20) << "Charging (C)" << "\n";
                        }
                        printDivider(68, '-');
                        cout << "[1] Previous Page | [2] Next Page | [3] Unplug Bike | [4] Unplug ALL | [5] Back\n";
                        printDivider(68, '=');

                        switch (getChoice()) {
                            case 1:
                                clearScreen();
                                if (curPage > 0) curPage--;
                                else { cout << "Notice: You are on the first page.\n\n"; }
                                break;
                            case 2:
                                clearScreen();
                                if (curPage + 1 < totalPages) curPage++;
                                else { cout << "Notice: You are on the last page.\n\n"; }
                                break;
                            case 3: {
                                int bID = getChoice("Enter Bike ID to unplug (or 0 to cancel): ");
                                if (bID > 0) {
                                    try {
                                        mysqlpp::Query q = db.getConnection().query();
                                        q << "UPDATE BIKE SET State = 'A' "
                                          << "WHERE BikeID = " << bID << " AND LocationID = " << stationID << " AND State = 'C';";
                                        mysqlpp::SimpleResult sRes = q.execute();
                                        clearScreen();
                                        if (sRes.rows() > 0) {
                                            cout << "[SUCCESS] Bike #" << bID << " unplugged and available for riders (State: Available)!\n\n";
                                        } else {
                                            cout << "[ERROR] Bike #" << bID << " is not at this station or not in Charging state.\n\n";
                                        }
                                        pause();
                                    } catch (const mysqlpp::Exception& ex) {
                                        cerr << "[ERROR] Unplug failed: " << ex.what() << "\n\n";
                                        pause();
                                    }
                                } else {
                                    clearScreen();
                                }
                                break;
                            }
                            case 4: {
                                cout << "Are you sure you want to unplug ALL " << total << " charged bike(s) at " << stationName << "? (y/n): ";
                                char confirm;
                                cin >> confirm;
                                if (confirm == 'y' || confirm == 'Y') {
                                    try {
                                        mysqlpp::Query q = db.getConnection().query();
                                        q << "UPDATE BIKE SET State = 'A' "
                                          << "WHERE LocationID = " << stationID << " AND State = 'C';";
                                        mysqlpp::SimpleResult sRes = q.execute();
                                        clearScreen();
                                        cout << "[SUCCESS] " << sRes.rows() << " bike(s) unplugged and set to Available!\n\n";
                                        pause();
                                    } catch (const mysqlpp::Exception& ex) {
                                        cerr << "[ERROR] Batch unplug failed: " << ex.what() << "\n\n";
                                        pause();
                                    }
                                } else {
                                    clearScreen();
                                    cout << "Batch unplug cancelled.\n\n";
                                }
                                break;
                            }
                            case 5:
                                clearScreen();
                                inUnplug = false;
                                break;
                            default:
                                invalidChoice();
                        }
                    }
                    clearScreen();
                    break;
                }
                case 3:
                    // Change Station
                    clearScreen();
                    stationActive = false;
                    break;
                case 4:
                    clearScreen();
                    stationActive = false;
                    inChargeMenu = false;
                    break;
                default:
                    invalidChoice();
            }
        }
    }
}
