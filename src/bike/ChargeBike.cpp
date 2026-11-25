#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

void BikeManagement::chargeBike() {
    bool inChargeMenu = true;

    while (inChargeMenu) {
        string stationName;
        int stationID = selectLocation(&stationName, nullptr, "Select Station to Charge Bikes");
        if (stationID <= 0) {
            break;
        }

        // Station Charging Hub Loop
        bool stationActive = true;
        while (stationActive) {
            long long lowCount = 0;
            long long charCount = 0;

            try {
                Query::getStationBatteryCounts(db, stationID, lowCount, charCount);
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Failed to query counts: " << exception.what() << "\n\n";
            }

            string info = "Station Location  : " + stationName + " (ID #" + to_string(stationID) + ")\n"
                        + "Low Battery ('L') : " + to_string(lowCount) + " bike(s)\n"
                        + "Charging    ('C') : " + to_string(charCount) + " bike(s)\n";

            const string options[] = {
                "Plug In a Bike (Select from list)",
                "Plug In ALL Low Battery Bikes",
                "Unplug a Bike (Select from list)",
                "Unplug ALL Full Bikes",
                "Change Station",
                "Return to Bike Management"
            };

            auto handleSingle = [&](bool plugIn) {
                char oldState = plugIn ? 'L' : 'C';
                char newState = plugIn ? 'C' : 'A';
                string listTitle = (plugIn ? "Low Battery Bikes at " : "Charging Bikes at ") + stationName;

                while (true) {
                    string modelName;
                    int bikeID = selectBike(stationID, oldState, &modelName, nullptr, listTitle);
                    if (bikeID <= 0) {
                        break;
                    }

                    try {
                        int rows = Query::batchUpdateBikeState(db, stationID, oldState, newState, bikeID);
                        Util::clearScreen();
                        if (rows > 0) {
                            cout << "[SUCCESS] Bike #" << bikeID << " (" << modelName << ") "
                                 << (plugIn ? "is now plugged in and charging (State: C)!\n\n"
                                            : "unplugged and is now Available (State: A)!\n\n");
                        } else {
                            cout << "[ERROR] Bike #" << bikeID << " could not be updated.\n\n";
                        }
                        Util::pause();
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] " << (plugIn ? "Plug-in" : "Unplug") << " failed: " << exception.what() << "\n\n";
                        Util::pause();
                        break;
                    }
                }
            };

            auto handleBatch = [&](bool plugIn) {
                long long count = plugIn ? lowCount : charCount;
                char oldState = plugIn ? 'L' : 'C';
                char newState = plugIn ? 'C' : 'A';
                string stateWord = plugIn ? "low battery" : "charging";

                if (count == 0) {
                    Util::clearScreen();
                    cout << "[NOTICE] No " << stateWord << " bikes currently at " << stationName << ".\n\n";
                    Util::pause();
                    return;
                }

                Util::clearScreen();
                Util::printHeader((plugIn ? "Plug In ALL Low Battery Bikes - " : "Unplug ALL Full Bikes - ") + stationName, 65, '=');
                try {
                    mysqlpp::StoreQueryResult bikes = Query::getBikesByStationAndState(db, stationID, oldState);
                    if (!bikes || bikes.empty()) {
                        cout << "No " << stateWord << " bikes found at " << stationName << ".\n\n";
                        Util::pause();
                        return;
                    }

                    cout << "Found " << bikes.size() << " " << stateWord << " bike(s) to "
                         << (plugIn ? "plug in" : "unplug") << ":\n";
                    for (size_t i = 0; i < bikes.size(); ++i) {
                        cout << "  - Bike #" << bikes[i]["BikeID"]
                             << " (" << bikes[i]["ModelName"] << ")\n";
                    }
                    Util::printDivider(65, '-');

                    string actionVerb = plugIn ? "plug in" : "unplug";
                    if (Util::confirm("Are you sure you want to " + actionVerb + " ALL " + to_string(bikes.size()) + " bike(s)? (y/n): ")) {
                        int rows = Query::batchUpdateBikeState(db, stationID, oldState, newState);
                        Util::clearScreen();
                        cout << "[SUCCESS] " << rows
                             << (plugIn ? " bike(s) are now plugged in and charging (State: C)!\n\n"
                                        : " bike(s) unplugged and set to Available (State: A)!\n\n");
                        Util::pause();
                    } else {
                        Util::clearScreen();
                        cout << "Batch " << (plugIn ? "plug-in" : "unplug") << " cancelled.\n\n";
                        Util::pause();
                    }
                } catch (const mysqlpp::Exception& exception) {
                    cerr << "[ERROR] Batch " << (plugIn ? "plug-in" : "unplug") << " failed: " << exception.what() << "\n\n";
                    Util::pause();
                }
            };

            switch (Util::selectMenu("Charging Hub: " + stationName, options, 60, info)) {
                case 1:
                    handleSingle(true);
                    break;
                case 2:
                    handleBatch(true);
                    break;
                case 3:
                    handleSingle(false);
                    break;
                case 4:
                    handleBatch(false);
                    break;
                case 5:
                    stationActive = false;
                    break;
                case 6:
                    stationActive = false;
                    inChargeMenu = false;
                    break;
            }
        }
    }
}
