#include "rental/RentalManagement.h"
#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

RentalManagement::RentalManagement(Database& db, int userID, char role)
    : db(db), currentUserID(userID), currentRole(role) {}

void RentalManagement::rentBike() {
    BikeManagement bikeManagement(db, currentUserID, currentRole);

    while (true) {
        Util::clearScreen();

        // 1. Select Pick-up Station
        string stationName;
        int stationID = bikeManagement.selectLocation(&stationName, nullptr, "Rent a Bike - Select Pick-up Station");
        if (stationID <= 0) {
            return; // Cancel at station level exits to Main Menu
        }

        while (true) {
            // 2. Select Available Bike at the Station
            BikeManagement::SelectedBike bike = bikeManagement.selectBike(
                stationID, 'A', "Available Bikes at " + stationName);
            if (bike.id <= 0) {
                // Cancelled or no bikes available -> Step back to Station Selection
                break;
            }

            // 3. Ride Summary & Checkout Confirmation
            Util::clearScreen();
            Util::printHeader("Rental Checkout Confirmation", 60, '=');
            cout << "Pick-up Station : " << stationName << "\n";
            cout << "Selected Bike   : #" << bike.id << " (" << bike.modelName << ")\n";
            cout << "Standard Rate   : RM " << Util::formatMoney(bike.hourlyRate) << " / hour\n";

            bool isStudent = (currentRole == 'S');
            if (isStudent) {
                double discountedRate = bike.hourlyRate * (1.0 - (Settings::discount / 100.0));
                cout << "Pricing Tier    : Student (" << static_cast<int>(Settings::discount) << "% Discount Eligible!)\n";
                cout << "Discounted Rate : RM " << Util::formatMoney(discountedRate) << " / hour\n";
            } else {
                cout << "Pricing Tier    : Standard (Non-Student)\n";
            }
            Util::printDivider(60, '-');

            if (!Util::confirm("Confirm checkout and start rental? (y/n): ")) {
                Util::clearScreen();
                cout << "Rental checkout cancelled.\n\n";
                Util::pause();
                // Step back to Bike Selection at the same station
                continue;
            }

            // 4. Create Rental record & Transition Bike State to In Use ('I')
            try {
                int rentalID = Query::createRental(db, currentUserID, bike.id);

                Util::clearScreen();
                Util::printHeader("Rental Session Started", 60, '=');
                cout << "Rental ID       : #" << rentalID << "\n";
                cout << "Bike ID         : #" << bike.id << " (" << bike.modelName << ")\n";
                cout << "Pick-up Station : " << stationName << "\n";
                cout << "Status          : In Use ('I')\n";
                Util::printDivider(60, '-');
                if (isStudent) {
                    cout << "[INFO] Student discount (" << static_cast<int>(Settings::discount)
                         << "%) will automatically apply upon return.\n";
                }
                cout << "[INFO] Enjoy your ride! When you are ready to return this bike,\n";
                cout << "       select 'Active Rental (Bike #" << bike.id << ")' from the Main Menu.\n";
                Util::printDivider(60, '=');
                Util::pause();
                return; // Rental successfully active; return to Main Menu
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Failed to start rental session: " << exception.what() << "\n\n";
                Util::pause();
                return;
            }
        }
    }
}
