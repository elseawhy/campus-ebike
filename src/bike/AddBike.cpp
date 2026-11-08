#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;


void BikeManagement::addBike() {
    Util::clearScreen();

    // 1. Fetch available stations with capacity & bike counts (Location FIRST)
    mysqlpp::StoreQueryResult locationResult;
    try {
        locationResult = Query::getStationsWithCounts(db);
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Failed to query stations: " << exception.what() << "\n\n";
        Util::pause();
        return;
    }

    if (!locationResult || locationResult.empty()) {
        cout << "[NOTICE] No campus stations found in the database.\n";
        cout << "Please add a campus location first in Bike Management.\n\n";
        Util::pause();
        return;
    }

    size_t locationCurrentPage = 0;
    size_t locationTotal = locationResult.size();
    size_t locationTotalPages = (locationTotal + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;

    int selectedLocationID = -1;
    string selectedLocationName = "";
    int availableSlots = 0;

    while (selectedLocationID < 0) {
        Util::clearScreen();
        Util::printHeader("Add Bike(s) - Select Station (Page " + to_string(locationCurrentPage + 1) + "/" + to_string(locationTotalPages) + ")", 65, '=');
        cout << "Campus Stations:\n";
        Util::printDivider(65, '-');

        size_t startIndex = locationCurrentPage * Util::PAGE_SIZE;
        size_t endIndex = (startIndex + Util::PAGE_SIZE < locationTotal) ? (startIndex + Util::PAGE_SIZE) : locationTotal;

        for (size_t i = startIndex; i < endIndex; ++i) {
            int capacity = static_cast<int>(locationResult[i]["Capacity"]);
            int usedBikes = static_cast<int>(locationResult[i]["CurrentBikes"]);
            int freeSlots = (capacity > usedBikes) ? (capacity - usedBikes) : 0;
            cout << "[" << locationResult[i]["LocationID"] << "] "
                 << left << setw(28) << locationResult[i]["LocationName"]
                 << "Cap: " << setw(3) << capacity
                 << "(" << usedBikes << " used, " << freeSlots << " free)\n";
        }
        Util::printDivider(65, '-');
        cout << "[1] Previous Page | [2] Next Page | [3] Select Station | [4] Cancel\n";
        Util::printDivider(65, '=');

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
                    if (static_cast<int>(locationResult[i]["LocationID"]) == selectedID) {
                        found = true;
                        int capacity = static_cast<int>(locationResult[i]["Capacity"]);
                        int usedBikes = static_cast<int>(locationResult[i]["CurrentBikes"]);
                        if (capacity <= usedBikes) {
                            Util::clearScreen();
                            cout << "[ERROR] Station '" << locationResult[i]["LocationName"] << "' is full! Cannot add more bikes.\n\n";
                            Util::pause();
                        } else {
                            selectedLocationID = selectedID;
                            selectedLocationName = locationResult[i]["LocationName"].c_str();
                            availableSlots = capacity - usedBikes;
                        }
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
                cout << "Add Bike cancelled.\n\n";
                return;
            default:
                Util::invalidChoice();
        }
    }

    // 2. Fetch available models (Model SECOND)
    mysqlpp::StoreQueryResult modelResult;
    try {
        modelResult = Query::getAllModelsWithRates(db);
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Failed to query models: " << exception.what() << "\n\n";
        Util::pause();
        return;
    }

    if (!modelResult || modelResult.empty()) {
        Util::clearScreen();
        cout << "[NOTICE] No bike models found in the system.\n";
        cout << "Please add a bike model first (Option 6 in Bike Management).\n\n";
        Util::pause();
        return;
    }

    size_t modelCurrentPage = 0;
    size_t modelTotal = modelResult.size();
    size_t modelTotalPages = (modelTotal + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;

    int selectedModelID = -1;
    string selectedModelName = "";

    while (selectedModelID < 0) {
        Util::clearScreen();
        Util::printHeader("Add Bike(s) - Select Model (Page " + to_string(modelCurrentPage + 1) + "/" + to_string(modelTotalPages) + ")", 60, '=');
        cout << "Station: " << selectedLocationName << " (Available Slots: " << availableSlots << ")\n\n";
        cout << "Available Bike Models:\n";
        Util::printDivider(60, '-');

        size_t startIndex = modelCurrentPage * Util::PAGE_SIZE;
        size_t endIndex = (startIndex + Util::PAGE_SIZE < modelTotal) ? (startIndex + Util::PAGE_SIZE) : modelTotal;

        for (size_t i = startIndex; i < endIndex; ++i) {
            cout << "[" << modelResult[i]["ModelID"] << "] "
                 << left << setw(26) << modelResult[i]["ModelName"]
                 << " (RM " << fixed << setprecision(2) << static_cast<double>(modelResult[i]["HourlyRate"]) << "/hr)\n";
        }
        Util::printDivider(60, '-');
        cout << "[1] Previous Page | [2] Next Page | [3] Select Model | [4] Cancel\n";
        Util::printDivider(60, '=');

        switch (Util::getChoice()) {
            case 1:
                Util::clearScreen();
                if (modelCurrentPage > 0) {
                    modelCurrentPage--;
                } else {
                    cout << "Notice: You are already on the first page.\n\n";
                }
                break;
            case 2:
                Util::clearScreen();
                if (modelCurrentPage + 1 < modelTotalPages) {
                    modelCurrentPage++;
                } else {
                    cout << "Notice: You are already on the last page.\n\n";
                }
                break;
            case 3: {
                int selectedID = Util::getChoice("Enter Model ID to select (or 0 to cancel): ");
                if (selectedID <= 0) {
                    Util::clearScreen();
                    break;
                }
                bool found = false;
                for (size_t i = 0; i < modelTotal; ++i) {
                    if (static_cast<int>(modelResult[i]["ModelID"]) == selectedID) {
                        found = true;
                        selectedModelID = selectedID;
                        selectedModelName = modelResult[i]["ModelName"].c_str();
                        break;
                    }
                }
                if (!found) {
                    Util::clearScreen();
                    cout << "[ERROR] Invalid Model ID. Please select an ID from the list.\n\n";
                    Util::pause();
                }
                break;
            }
            case 4:
                Util::clearScreen();
                cout << "Add Bike cancelled.\n\n";
                return;
            default:
                Util::invalidChoice();
        }
    }

    // 3. Amount / Quantity (Bulk addition)
    Util::clearScreen();
    Util::printHeader("Add Bike(s) - Quantity", 60, '=');
    cout << "Station         : " << selectedLocationName << "\n";
    cout << "Model           : " << selectedModelName << " (ID #" << selectedModelID << ")\n";
    cout << "Available Slots : " << availableSlots << " bike(s)\n";
    Util::printDivider(60, '-');

    int quantity = Util::getChoice("Enter amount of bikes to add (1 - " + to_string(availableSlots) + ", or 0 to cancel): ");
    if (quantity <= 0) {
        Util::clearScreen();
        cout << "Add Bike cancelled.\n\n";
    } else if (quantity > availableSlots) {
        Util::clearScreen();
        cout << "[ERROR] Cannot add " << quantity << " bike(s). Station only has "
             << availableSlots << " slot(s) remaining.\n\n";
        Util::pause();
    } else {
        // 4. Insert bikes in bulk
        try {
            int firstID = Query::insertBikes(db, selectedModelID, selectedLocationID, quantity);

            Util::clearScreen();
            Util::printHeader("Bikes Successfully Added", 60, '=');
            cout << "[SUCCESS] " << quantity << " new bike(s) successfully added to the fleet!\n";
            Util::printDivider(60, '-');
            cout << "Station      : " << selectedLocationName << " (ID #" << selectedLocationID << ")\n";
            cout << "Model        : " << selectedModelName << " (ID #" << selectedModelID << ")\n";
            cout << "Quantity     : " << quantity << " bike(s)\n";
            if (quantity == 1) {
                cout << "New Bike ID  : #" << firstID << "\n";
            } else {
                cout << "New Bike IDs : #" << firstID << " to #" << (firstID + quantity - 1) << "\n";
            }
            cout << "Initial State: Available (A)\n";
            Util::printDivider(60, '=');
            Util::pause();
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to insert bikes: " << exception.what() << "\n\n";
            Util::pause();
        }
    }
}
