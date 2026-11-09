#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;

void BikeManagement::addBike() {
    Util::clearScreen();

    // 1. Select destination station (Location FIRST)
    string stationName;
    int availableSlots = 0;
    int stationID = selectLocation(&stationName, &availableSlots, "Add Bike(s) - Select Station");
    if (stationID <= 0) {
        return;
    }

    if (availableSlots <= 0) {
        Util::clearScreen();
        cout << "[ERROR] Station '" << stationName << "' is full! Cannot add more bikes.\n\n";
        Util::pause();
        return;
    }

    // 2. Select model (Model SECOND)
    string modelName;
    int modelID = selectModel(&modelName, "Add Bike(s) - Select Model");
    if (modelID <= 0) {
        return;
    }

    // 3. Amount / Quantity (Bulk addition)
    Util::clearScreen();
    Util::printHeader("Add Bike(s) - Quantity", 60, '=');
    cout << "Station         : " << stationName << "\n";
    cout << "Model           : " << modelName << " (ID #" << modelID << ")\n";
    cout << "Available Slots : " << availableSlots << " bike(s)\n";
    Util::printDivider(60, '-');

    int quantity = Util::getInput("Enter amount of bikes to add (1 - " + to_string(availableSlots) + ", or 0 to cancel): ");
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
            int firstID = Query::insertBikes(db, modelID, stationID, quantity);

            Util::clearScreen();
            Util::printHeader("Bikes Successfully Added", 60, '=');
            cout << "[SUCCESS] " << quantity << " new bike(s) successfully added to the fleet!\n";
            Util::printDivider(60, '-');
            cout << "Station      : " << stationName << " (ID #" << stationID << ")\n";
            cout << "Model        : " << modelName << " (ID #" << modelID << ")\n";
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
