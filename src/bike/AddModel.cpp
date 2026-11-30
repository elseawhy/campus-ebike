#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

void BikeManagement::addModel() {
    string modelName;
    if (!promptUniqueName("Add New Bike Model", "Model", Query::modelExists, modelName)) {
        return;
    }

    double hourlyRate = Util::getInput<double>("Enter Initial Hourly Rate in RM (e.g., 3.50, or 0 to cancel): ");
    if (hourlyRate <= 0.0) {
        return;
    }

    try {
        int newModelID = Query::addModelWithRate(db, modelName, hourlyRate);

        Util::clearScreen();
        Util::printDivider(60, '-');
        cout << "[SUCCESS] Bike Model '" << modelName << "' (ID #" << newModelID << ") added successfully!\n";
        cout << "Initial Rate: RM " << Util::formatMoney(hourlyRate) << " / hour (Active)\n";
        Util::printDivider(60, '-');
        Util::pause();
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Failed to add model: " << exception.what() << "\n\n";
        Util::pause();
    }
}
