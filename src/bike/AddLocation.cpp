#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

void BikeManagement::addLocation() {
    Util::clearScreen();
    Util::printHeader("Add New Campus Location", 55, '=');

    string locationName = Util::readLine("Enter Location Name (or 0 to cancel): ");
    if (locationName.empty() || locationName == "0") {
        Util::clearScreen();
        cout << "Add Location cancelled.\n\n";
        return;
    }

    try {
        if (Query::locationExists(db, locationName)) {
            Util::clearScreen();
            cout << "[ERROR] A location named '" << locationName << "' already exists in the system.\n\n";
            Util::pause();
            return;
        }
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
        Util::pause();
        return;
    }

    int capacity = Util::getInput("Enter Docking Capacity (e.g. 20, or 0 to cancel): ");
    if (capacity <= 0) {
        Util::clearScreen();
        cout << "Add Location cancelled.\n\n";
        return;
    }

    try {
        int newLocationID = Query::addLocation(db, locationName, capacity);

        Util::clearScreen();
        Util::printDivider(60, '-');
        cout << "[SUCCESS] Location '" << locationName << "' (ID #" << newLocationID << ") added successfully!\n";
        cout << "Docking Bay Capacity: " << capacity << " bike(s)\n";
        Util::printDivider(60, '-');
        Util::pause();
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Failed to add location: " << exception.what() << "\n\n";
        Util::pause();
    }
}
