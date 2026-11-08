#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <limits>

using namespace std;

void BikeManagement::addLocation() {
    Util::clearScreen();
    Util::printHeader("Add New Campus Location", 55, '=');
    cout << "Enter Location Name (or 0 to cancel): ";

    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    string locName;
    getline(cin, locName);

    if (locName.empty() || locName == "0") {
        Util::clearScreen();
        cout << "Add Location cancelled.\n\n";
    } else {
        bool duplicate = false;
        try {
            duplicate = Query::locationExists(db, locName);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
            Util::pause();
            duplicate = true;
        }

        if (duplicate) {
            Util::clearScreen();
            cout << "[ERROR] A location named '" << locName << "' already exists in the system.\n\n";
            Util::pause();
        } else {
            cout << "Enter Docking Capacity (e.g. 20, or 0 to cancel): ";
            int capacity;
            if (cin >> capacity && capacity > 0) {
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                try {
                    int newLocationID = Query::addLocation(db, locName, capacity);

                    Util::clearScreen();
                    Util::printDivider(60, '-');
                    cout << "[SUCCESS] Location '" << locName << "' (ID #" << newLocationID << ") added successfully!\n";
                    cout << "Docking Bay Capacity: " << capacity << " bike(s)\n";
                    Util::printDivider(60, '-');
                    Util::pause();
                } catch (const mysqlpp::Exception& exception) {
                    cerr << "[ERROR] Failed to add location: " << exception.what() << "\n\n";
                    Util::pause();
                }
            } else {
                cin.clear();
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                Util::clearScreen();
                cout << "Add Location cancelled.\n\n";
            }
        }
    }
}
