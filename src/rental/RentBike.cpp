#include "rental/RentalManagement.h"
#include "Settings.h"
#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

RentalManagement::RentalManagement(Database& db, int userID, char role)
    : db(db), currentUserID(userID), currentRole(role) {}

void RentalManagement::rentBike() {
    while (true) {
        string locationName;
        int locationID = BikeManagement::selectLocation(db, &locationName, nullptr, "Rent a Bike - Select Pick-up Location");
        if (locationID <= 0) {
            return;
        }

        while (true) {
            BikeManagement::SelectedBike bike = BikeManagement::selectBike(
                db, locationID, 'A', "Available Bikes at " + locationName);
            if (bike.id <= 0) {
                break;
            }

            Util::clearScreen();
            Util::printHeader("Rental Checkout Confirmation", 60, '=');
            cout << "Pick-up Location: " << locationName << "\n"
                 << "Selected Bike   : #" << bike.id << " (" << bike.modelName << ")\n"
                 << "Standard Rate   : RM " << Util::formatMoney(bike.hourlyRate) << " / hour\n";

            bool isStudent = (currentRole == 'S');
            if (isStudent) {
                cout << "Pricing Tier    : Student (" << Util::formatNumber(Settings::discount) << "% Discount Eligible!)\n"
                     << "Discounted Rate : RM " << Util::formatMoney(Settings::applyDiscount(bike.hourlyRate, currentRole)) << " / hour\n";
            } else {
                cout << "Pricing Tier    : Standard (Non-Student)\n";
            }
            Util::printDivider(60, '-');

            if (!Util::confirm("Confirm checkout and start rental? (y/n): ")) {
                Util::clearScreen();
                cout << "Rental checkout cancelled.\n\n";
                Util::pause();
                continue;
            }

            try {
                int rentalID = Query::createRental(db, currentUserID, bike.id);

                Util::clearScreen();
                Util::printHeader("Rental Session Started", 60, '=');
                cout << "Rental ID       : #" << rentalID << "\n"
                     << "Bike ID         : #" << bike.id << " (" << bike.modelName << ")\n"
                     << "Pick-up Location: " << locationName << "\n"
                     << "Status          : In Use ('I')\n";
                Util::printDivider(60, '-');
                if (isStudent) {
                    cout << "[INFO] Student discount (" << Util::formatNumber(Settings::discount)
                         << "%) will automatically apply upon return.\n";
                }
                cout << "[INFO] Enjoy your ride! When you are ready to return this bike,\n"
                     << "       select 'Active Rental (Bike #" << bike.id << ")' from the Main Menu.\n";
                Util::printDivider(60, '=');
                Util::pause();
                return;
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Failed to start rental session: " << exception.what() << "\n\n";
                Util::pause();
                return;
            }
        }
    }
}
