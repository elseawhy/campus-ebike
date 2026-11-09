#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

void BikeManagement::chargeBike() {
    bool inChargeMenu = true;

    Util::clearScreen();
    while (inChargeMenu) {
        string stationName;
        int stationID = selectLocation(&stationName, nullptr, "Select Station to Charge Bikes");
        if (stationID <= 0) {
            break;
        }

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
            cout << "1. Plug In a Bike (Select from list)\n";
            cout << "2. Plug In ALL Low Battery Bikes\n";
            cout << "3. Unplug a Bike (Select from list)\n";
            cout << "4. Unplug ALL Full Bikes\n";
            cout << "5. Change Station\n";
            cout << "6. Return to Bike Management\n";
            Util::printDivider(60, '=');

            switch (Util::getChoice()) {
                case 1: {
                    // Plug In Individual Bike ('L' -> 'C')
                    while (true) {
                        string selectedModelName;
                        int selectedBikeID = selectBike(stationID, 'L', &selectedModelName, nullptr, "Low Battery Bikes at " + stationName);
                        if (selectedBikeID <= 0) {
                            break;
                        }

                        try {
                            int rows = Query::batchUpdateBikeState(db, stationID, 'L', 'C', selectedBikeID);
                            Util::clearScreen();
                            if (rows > 0) {
                                cout << "[SUCCESS] Bike #" << selectedBikeID << " (" << selectedModelName
                                     << ") is now plugged in and charging (State: C)!\n\n";
                            } else {
                                cout << "[ERROR] Bike #" << selectedBikeID << " could not be updated.\n\n";
                            }
                            Util::pause();
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Plug-in failed: " << exception.what() << "\n\n";
                            Util::pause();
                            break;
                        }
                    }
                    Util::clearScreen();
                    break;
                }
                case 2: {
                    // Plug In ALL ('L' -> 'C')
                    if (lowCount == 0) {
                        Util::clearScreen();
                        cout << "[NOTICE] No low battery bikes currently at " << stationName << ".\n\n";
                        Util::pause();
                        break;
                    }

                    Util::clearScreen();
                    Util::printHeader("Plug In ALL Low Battery Bikes - " + stationName, 65, '=');
                    try {
                        mysqlpp::StoreQueryResult lowBikes = Query::getBikesByStationAndState(db, stationID, 'L');
                        if (!lowBikes || lowBikes.empty()) {
                            cout << "No low battery bikes found at " << stationName << ".\n\n";
                            Util::pause();
                            break;
                        }

                        cout << "Found " << lowBikes.size() << " low battery bike(s) to plug in:\n";
                        for (size_t i = 0; i < lowBikes.size(); ++i) {
                            cout << "  - Bike #" << lowBikes[i]["BikeID"] 
                                 << " (" << lowBikes[i]["ModelName"] << ")\n";
                        }
                        Util::printDivider(65, '-');

                        string confirmation = Util::readLine("Are you sure you want to plug in ALL " + to_string(lowBikes.size()) + " bike(s)? (y/n): ");
                        if (!confirmation.empty() && (confirmation[0] == 'y' || confirmation[0] == 'Y')) {
                            int rows = Query::batchUpdateBikeState(db, stationID, 'L', 'C');
                            Util::clearScreen();
                            cout << "[SUCCESS] " << rows << " bike(s) are now plugged in and charging (State: C)!\n\n";
                            Util::pause();
                        } else {
                            Util::clearScreen();
                            cout << "Batch plug-in cancelled.\n\n";
                            Util::pause();
                        }
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] Batch plug-in failed: " << exception.what() << "\n\n";
                        Util::pause();
                    }
                    Util::clearScreen();
                    break;
                }
                case 3: {
                    // Unplug Individual Bike ('C' -> 'A')
                    while (true) {
                        string selectedModelName;
                        int selectedBikeID = selectBike(stationID, 'C', &selectedModelName, nullptr, "Charging Bikes at " + stationName);
                        if (selectedBikeID <= 0) {
                            break;
                        }

                        try {
                            int rows = Query::batchUpdateBikeState(db, stationID, 'C', 'A', selectedBikeID);
                            Util::clearScreen();
                            if (rows > 0) {
                                cout << "[SUCCESS] Bike #" << selectedBikeID << " (" << selectedModelName
                                     << ") unplugged and is now Available (State: A)!\n\n";
                            } else {
                                cout << "[ERROR] Bike #" << selectedBikeID << " could not be updated.\n\n";
                            }
                            Util::pause();
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Unplug failed: " << exception.what() << "\n\n";
                            Util::pause();
                            break;
                        }
                    }
                    Util::clearScreen();
                    break;
                }
                case 4: {
                    // Unplug ALL ('C' -> 'A')
                    if (charCount == 0) {
                        Util::clearScreen();
                        cout << "[NOTICE] No charging bikes currently at " << stationName << ".\n\n";
                        Util::pause();
                        break;
                    }

                    Util::clearScreen();
                    Util::printHeader("Unplug ALL Full Bikes - " + stationName, 65, '=');
                    try {
                        mysqlpp::StoreQueryResult charBikes = Query::getBikesByStationAndState(db, stationID, 'C');
                        if (!charBikes || charBikes.empty()) {
                            cout << "No charging bikes found at " << stationName << ".\n\n";
                            Util::pause();
                            break;
                        }

                        cout << "Found " << charBikes.size() << " charging bike(s) to unplug:\n";
                        for (size_t i = 0; i < charBikes.size(); ++i) {
                            cout << "  - Bike #" << charBikes[i]["BikeID"] 
                                 << " (" << charBikes[i]["ModelName"] << ")\n";
                        }
                        Util::printDivider(65, '-');

                        string confirmation = Util::readLine("Are you sure you want to unplug ALL " + to_string(charBikes.size()) + " bike(s)? (y/n): ");
                        if (!confirmation.empty() && (confirmation[0] == 'y' || confirmation[0] == 'Y')) {
                            int rows = Query::batchUpdateBikeState(db, stationID, 'C', 'A');
                            Util::clearScreen();
                            cout << "[SUCCESS] " << rows << " bike(s) unplugged and set to Available (State: A)!\n\n";
                            Util::pause();
                        } else {
                            Util::clearScreen();
                            cout << "Batch unplug cancelled.\n\n";
                            Util::pause();
                        }
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] Batch unplug failed: " << exception.what() << "\n\n";
                        Util::pause();
                    }
                    Util::clearScreen();
                    break;
                }
                case 5:
                    // Change Station
                    Util::clearScreen();
                    stationActive = false;
                    break;
                case 6:
                    // Return to Bike Management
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
