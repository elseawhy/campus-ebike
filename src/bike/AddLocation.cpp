#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

bool BikeManagement::promptUniqueName(const string& headerTitle,
                                      const string& label,
                                      bool (*existsCheck)(Database&, const string&),
                                      string& outName) {
    Util::clearScreen();
    Util::printHeader(headerTitle, 55, '=');

    outName = Util::readLine("Enter " + label + " Name (or 0 to cancel): ");
    if (outName.empty() || outName == "0") {
        return false;
    }

    try {
        if (existsCheck(db, outName)) {
            Util::clearScreen();
            cout << "[ERROR] A " << label << " named '" << outName << "' already exists in the system.\n\n";
            Util::pause();
            return false;
        }
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
        Util::pause();
        return false;
    }
    return true;
}

void BikeManagement::addLocation() {
    string locationName;
    if (!promptUniqueName("Add New Campus Location", "Location", Query::locationExists, locationName)) {
        return;
    }

    int capacity = Util::getInput("Enter Docking Capacity (e.g. 20, or 0 to cancel): ");
    if (capacity <= 0) {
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
