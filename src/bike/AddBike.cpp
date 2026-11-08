#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;


void BikeManagement::addBike() {
    Util::clearScreen();

    // 1. Select destination station (Location FIRST)
    string selectedLocationName;
    int availableSlots = 0;
    int selectedLocationID = selectLocation(&selectedLocationName, &availableSlots, "Add Bike(s) - Select Station");
    if (selectedLocationID <= 0) {
        return;
    }

    if (availableSlots <= 0) {
        Util::clearScreen();
        cout << "[ERROR] Station '" << selectedLocationName << "' is full! Cannot add more bikes.\n\n";
        Util::pause();
        return;
    }

    // 2. Select model (Model SECOND)
    string selectedModelName;
    int selectedModelID = selectModel(&selectedModelName, nullptr, "Add Bike(s) - Select Model");
    if (selectedModelID <= 0) {
        return;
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
