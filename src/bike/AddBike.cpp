#include "bike/BikeManagement.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;
using namespace Util;

void BikeManagement::addBike() {
    clearScreen();
    printHeader("Add Bike(s) to Fleet", 65, '=');

    // 1. Fetch available stations with capacity & bike counts (Location FIRST)
    mysqlpp::StoreQueryResult locResult;
    try {
        mysqlpp::Query query = db.getConnection().query();
        query << "SELECT l.LocationID, l.LocationName, l.Capacity, "
              << "       COUNT(b.BikeID) AS CurrentBikes "
              << "FROM LOCATION l "
              << "LEFT JOIN BIKE b ON l.LocationID = b.LocationID "
              << "GROUP BY l.LocationID, l.LocationName, l.Capacity "
              << "ORDER BY l.LocationID ASC;";
        locResult = query.store();
    } catch (const mysqlpp::Exception& ex) {
        cerr << "[ERROR] Failed to query stations: " << ex.what() << "\n\n";
        pause();
    }

    if (!locResult || locResult.empty()) {
        cout << "[NOTICE] No campus stations found in the database.\n";
        cout << "Please add a station first in System Management.\n\n";
        pause();
    } else {
        cout << "Campus Stations:\n";
        printDivider(65, '-');
        for (size_t i = 0; i < locResult.size(); ++i) {
            int cap = static_cast<int>(locResult[i]["Capacity"]);
            int used = static_cast<int>(locResult[i]["CurrentBikes"]);
            int freeSlots = max(0, cap - used);
            cout << "[" << locResult[i]["LocationID"] << "] "
                 << left << setw(28) << locResult[i]["LocationName"].c_str()
                 << "Cap: " << setw(3) << cap
                 << "(" << used << " used, " << freeSlots << " free)\n";
        }
        printDivider(65, '-');

        int selectedLocationID = getChoice("Select Station ID (or 0 to cancel): ");
        if (selectedLocationID <= 0) {
            clearScreen();
            cout << "Add Bike cancelled.\n\n";
        } else {
            bool locFound = false;
            string selectedLocName = "";
            int availableSlots = 0;
            for (size_t i = 0; i < locResult.size(); ++i) {
                if (static_cast<int>(locResult[i]["LocationID"]) == selectedLocationID) {
                    locFound = true;
                    selectedLocName = locResult[i]["LocationName"].c_str();
                    int cap = static_cast<int>(locResult[i]["Capacity"]);
                    int used = static_cast<int>(locResult[i]["CurrentBikes"]);
                    availableSlots = max(0, cap - used);
                    break;
                }
            }

            if (!locFound) {
                clearScreen();
                cout << "[ERROR] Invalid Station ID selected.\n\n";
                pause();
            } else if (availableSlots <= 0) {
                clearScreen();
                cout << "[ERROR] Station '" << selectedLocName << "' is full! Cannot add more bikes.\n\n";
                pause();
            } else {
                // 2. Fetch available models (Model SECOND)
                clearScreen();
                printHeader("Add Bike(s) - " + selectedLocName, 60, '=');
                cout << "Station: " << selectedLocName << " (Available Slots: " << availableSlots << ")\n\n";

                mysqlpp::StoreQueryResult modelResult;
                try {
                    mysqlpp::Query query = db.getConnection().query();
                    query << "SELECT m.ModelID, m.ModelName, COALESCE(r.HourlyRate, 0.00) AS HourlyRate "
                          << "FROM MODEL m "
                          << "LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL "
                          << "ORDER BY m.ModelID ASC;";
                    modelResult = query.store();
                } catch (const mysqlpp::Exception& ex) {
                    cerr << "[ERROR] Failed to query models: " << ex.what() << "\n\n";
                    pause();
                }

                if (!modelResult || modelResult.empty()) {
                    cout << "[NOTICE] No bike models found in the system.\n";
                    cout << "Please add a bike model first (Option 6 in Bike Management).\n\n";
                    pause();
                } else {
                    cout << "Available Bike Models:\n";
                    printDivider(60, '-');
                    for (size_t i = 0; i < modelResult.size(); ++i) {
                        cout << "[" << modelResult[i]["ModelID"] << "] "
                             << left << setw(26) << modelResult[i]["ModelName"].c_str()
                             << " (RM " << fixed << setprecision(2) << static_cast<double>(modelResult[i]["HourlyRate"]) << "/hr)\n";
                    }
                    printDivider(60, '-');

                    int selectedModelID = getChoice("Select Model ID (or 0 to cancel): ");
                    if (selectedModelID <= 0) {
                        clearScreen();
                        cout << "Add Bike cancelled.\n\n";
                    } else {
                        bool modelFound = false;
                        string selectedModelName = "";
                        for (size_t i = 0; i < modelResult.size(); ++i) {
                            if (static_cast<int>(modelResult[i]["ModelID"]) == selectedModelID) {
                                modelFound = true;
                                selectedModelName = modelResult[i]["ModelName"].c_str();
                                break;
                            }
                        }

                        if (!modelFound) {
                            clearScreen();
                            cout << "[ERROR] Invalid Model ID selected.\n\n";
                            pause();
                        } else {
                            // 3. Amount / Quantity (Bulk addition)
                            clearScreen();
                            printHeader("Add Bike(s) - Quantity", 60, '=');
                            cout << "Station         : " << selectedLocName << "\n";
                            cout << "Model           : " << selectedModelName << " (ID #" << selectedModelID << ")\n";
                            cout << "Available Slots : " << availableSlots << " bike(s)\n";
                            printDivider(60, '-');

                            int quantity = getChoice("Enter amount of bikes to add (1 - " + to_string(availableSlots) + ", or 0 to cancel): ");
                            if (quantity <= 0) {
                                clearScreen();
                                cout << "Add Bike cancelled.\n\n";
                            } else if (quantity > availableSlots) {
                                clearScreen();
                                cout << "[ERROR] Cannot add " << quantity << " bike(s). Station only has "
                                     << availableSlots << " slot(s) remaining.\n\n";
                                pause();
                            } else {
                                // 4. Insert bikes in bulk
                                try {
                                    mysqlpp::Query query = db.getConnection().query();
                                    query << "INSERT INTO BIKE (ModelID, LocationID, State) VALUES ";
                                    for (int i = 0; i < quantity; ++i) {
                                        if (i > 0) query << ", ";
                                        query << "(" << selectedModelID << ", " << selectedLocationID << ", 'A')";
                                    }
                                    query << ";";
                                    query.execute();

                                    int firstID = static_cast<int>(query.insert_id());
                                    int lastID = firstID + quantity - 1;

                                    clearScreen();
                                    printHeader("Bikes Successfully Added", 60, '=');
                                    cout << "[SUCCESS] " << quantity << " new bike(s) successfully added to the fleet!\n";
                                    printDivider(60, '-');
                                    cout << "Station      : " << selectedLocName << " (ID #" << selectedLocationID << ")\n";
                                    cout << "Model        : " << selectedModelName << " (ID #" << selectedModelID << ")\n";
                                    cout << "Quantity     : " << quantity << " bike(s)\n";
                                    if (quantity == 1) {
                                        cout << "New Bike ID  : #" << firstID << "\n";
                                    } else {
                                        cout << "New Bike IDs : #" << firstID << " to #" << lastID << "\n";
                                    }
                                    cout << "Initial State: Available (A)\n";
                                    printDivider(60, '=');
                                    pause();
                                } catch (const mysqlpp::Exception& ex) {
                                    cerr << "[ERROR] Failed to insert bikes: " << ex.what() << "\n\n";
                                    pause();
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
