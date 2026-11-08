#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>
#include <limits>

using namespace std;

void BikeManagement::addModel() {
    Util::clearScreen();
    Util::printHeader("Add New Bike Model", 55, '=');

    string modelName = Util::readLine("Enter Model Name (or 0 to cancel): ");

    if (modelName.empty() || modelName == "0") {
        Util::clearScreen();
        cout << "Add Model cancelled.\n\n";
        return;
    }

    try {
        if (Query::modelExists(db, modelName)) {
            Util::clearScreen();
            cout << "[ERROR] A model named '" << modelName << "' already exists in the system.\n\n";
            Util::pause();
            return;
        }
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
        Util::pause();
        return;
    }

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
