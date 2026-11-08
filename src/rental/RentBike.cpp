#include "rental/RentalManagement.h"
#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;

RentalManagement::RentalManagement(Database& db, int userID, char role)
    : db(db), currentUserID(userID), currentRole(role) {}

void RentalManagement::rentBike() {
    Util::clearScreen();

    // 1. Select Pick-up Station
    BikeManagement bikeManagement(db, currentUserID, currentRole);
    string stationName;
    int stationID = bikeManagement.selectLocation(&stationName, nullptr, "Rent a Bike - Select Pick-up Station");
    if (stationID <= 0) {
        return; // User cancelled
    }

    // 2. Select Available Bike at the Station
    string modelName;
    double hourlyRate = 0.0;
    int bikeID = bikeManagement.selectBike(stationID, 'A', &modelName, &hourlyRate, "Available Bikes at " + stationName);
    if (bikeID <= 0) {
        return; // User cancelled or no bikes available
    }

    // 3. Ride Summary & Checkout Confirmation
    Util::clearScreen();
    Util::printHeader("Rental Checkout Confirmation", 60, '=');
    cout << "Pick-up Station : " << stationName << "\n";
    cout << "Selected Bike   : #" << bikeID << " (" << modelName << ")\n";
    cout << "Standard Rate   : RM " << fixed << setprecision(2) << hourlyRate << " / hour\n";

    bool isStudent = (currentRole == 'S');
    if (isStudent) {
        double discountedRate = hourlyRate * (1.0 - (RentalManagement::STUDENT_DISCOUNT_PERCENT / 100.0));
        cout << "Pricing Tier    : Student (" << static_cast<int>(RentalManagement::STUDENT_DISCOUNT_PERCENT) << "% Discount Eligible!)\n";
        cout << "Discounted Rate : RM " << fixed << setprecision(2) << discountedRate << " / hour\n";
    } else {
        cout << "Pricing Tier    : Standard (Non-Student)\n";
    }
    Util::printDivider(60, '-');

    string confirmation = Util::readLine("Confirm checkout and start rental? (y/n): ");
    if (confirmation.empty() || (confirmation[0] != 'y' && confirmation[0] != 'Y')) {
        Util::clearScreen();
        cout << "Rental checkout cancelled.\n\n";
        Util::pause();
        return;
    }

    // 4. Create Rental record & Transition Bike State to In Use ('I')
    try {
        int rentalID = Query::createRental(db, currentUserID, bikeID);

        Util::clearScreen();
        Util::printHeader("Rental Session Started", 60, '=');
        cout << "Rental ID       : #" << rentalID << "\n";
        cout << "Bike ID         : #" << bikeID << " (" << modelName << ")\n";
        cout << "Pick-up Station : " << stationName << "\n";
        cout << "Status          : In Use ('I')\n";
        Util::printDivider(60, '-');
        if (isStudent) {
            cout << "[INFO] Student discount (" << static_cast<int>(RentalManagement::STUDENT_DISCOUNT_PERCENT)
                 << "%) will automatically apply upon return.\n";
        }
        cout << "[INFO] Enjoy your ride! When you are ready to return this bike,\n";
        cout << "       select 'Active Rental (Bike #" << bikeID << ")' from the Main Menu.\n";
        Util::printDivider(60, '=');
        Util::pause();
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Failed to start rental session: " << exception.what() << "\n\n";
        Util::pause();
    }
}
