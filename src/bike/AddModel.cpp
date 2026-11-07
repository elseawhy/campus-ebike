#include "bike/BikeManagement.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;
using namespace Util;

void BikeManagement::addModel() {
    clearScreen();
    printHeader("Add New Bike Model", 55, '=');
    cout << "Enter Model Name (or 0 to cancel): ";

    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    string modelName;
    getline(cin, modelName);

    if (modelName.empty() || modelName == "0") {
        clearScreen();
        cout << "Add Model cancelled.\n\n";
    } else {
        bool duplicate = false;
        try {
            mysqlpp::Query query = db.getConnection().query();
            query << "SELECT ModelID FROM MODEL WHERE ModelName = " << mysqlpp::quote << modelName << ";";
            mysqlpp::StoreQueryResult result = query.store();
            if (result && !result.empty()) {
                duplicate = true;
            }
        } catch (const mysqlpp::Exception& ex) {
            cerr << "[ERROR] Query failed: " << ex.what() << "\n\n";
            pause();
            duplicate = true;
        }

        if (duplicate) {
            clearScreen();
            cout << "[ERROR] A model named '" << modelName << "' already exists in the system.\n\n";
            pause();
        } else {
            cout << "Enter Initial Hourly Rate in RM (e.g., 3.50, or 0 to cancel): ";
            double hourlyRate;
            if (cin >> hourlyRate && hourlyRate > 0.0) {
                try {
                    mysqlpp::Query query = db.getConnection().query();
                    query << "INSERT INTO MODEL (ModelName) VALUES (" << mysqlpp::quote << modelName << ");";
                    query.execute();

                    int newModelID = static_cast<int>(query.insert_id());

                    query.reset();
                    query << "INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) "
                          << "VALUES (" << newModelID << ", " << fixed << setprecision(2) << hourlyRate
                          << ", NOW(), NULL);";
                    query.execute();

                    clearScreen();
                    printDivider(60, '-');
                    cout << "[SUCCESS] Bike Model '" << modelName << "' (ID #" << newModelID << ") added successfully!\n";
                    cout << "Initial Rate: RM " << fixed << setprecision(2) << hourlyRate << " / hour (Active)\n";
                    printDivider(60, '-');
                    pause();
                } catch (const mysqlpp::Exception& ex) {
                    cerr << "[ERROR] Failed to add model: " << ex.what() << "\n\n";
                    pause();
                }
            } else {
                cin.clear();
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                clearScreen();
                cout << "Add Model cancelled.\n\n";
            }
        }
    }
}
