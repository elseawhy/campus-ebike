#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;


void BikeManagement::addModel() {
    Util::clearScreen();
    Util::printHeader("Add New Bike Model", 55, '=');
    cout << "Enter Model Name (or 0 to cancel): ";

    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    string modelName;
    getline(cin, modelName);

    if (modelName.empty() || modelName == "0") {
        Util::clearScreen();
        cout << "Add Model cancelled.\n\n";
    } else {
        bool duplicate = false;
        try {
            duplicate = Query::modelExists(db, modelName);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
            Util::pause();
            duplicate = true;
        }

        if (duplicate) {
            Util::clearScreen();
            cout << "[ERROR] A model named '" << modelName << "' already exists in the system.\n\n";
            Util::pause();
        } else {
            cout << "Enter Initial Hourly Rate in RM (e.g., 3.50, or 0 to cancel): ";
            double hourlyRate;
            if (cin >> hourlyRate && hourlyRate > 0.0) {
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                try {
                    int newModelID = Query::addModelWithRate(db, modelName, hourlyRate);

                    Util::clearScreen();
                    Util::printDivider(60, '-');
                    cout << "[SUCCESS] Bike Model '" << modelName << "' (ID #" << newModelID << ") added successfully!\n";
                    cout << "Initial Rate: RM " << fixed << setprecision(2) << hourlyRate << " / hour (Active)\n";
                    Util::printDivider(60, '-');
                    Util::pause();
                } catch (const mysqlpp::Exception& exception) {
                    cerr << "[ERROR] Failed to add model: " << exception.what() << "\n\n";
                    Util::pause();
                }
            } else {
                cin.clear();
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                Util::clearScreen();
                cout << "Add Model cancelled.\n\n";
            }
        }
    }
}
