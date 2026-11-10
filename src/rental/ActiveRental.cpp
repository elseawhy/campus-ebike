#include "rental/RentalManagement.h"
#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;

RentalManagement::RentalCost RentalManagement::calculateCost(long long elapsedSeconds, double hourlyRate) const {
    int billableMinutes = static_cast<int>((elapsedSeconds + 59) / 60);
    if (billableMinutes < 1) billableMinutes = 1;

    double standardFee = (billableMinutes / 60.0) * hourlyRate;
    double discount = (currentRole == 'S') ? (standardFee * (Settings::discount / 100.0)) : 0.0;
    double totalPayable = standardFee - discount;

    return { billableMinutes, standardFee, discount, totalPayable };
}

void RentalManagement::activeRental() {
    while (true) {
        Util::clearScreen();

        mysqlpp::StoreQueryResult activeResult;
        try {
            activeResult = Query::getActiveRentalForUser(db, currentUserID);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query active rental: " << exception.what() << "\n\n";
            Util::pause();
            return;
        }

        int rentalID = static_cast<int>(activeResult[0]["RentalID"]);
        int bikeID = static_cast<int>(activeResult[0]["BikeID"]);
        string modelName = activeResult[0]["ModelName"].c_str();
        string pickUpStationName = activeResult[0]["LocationName"].c_str();
        string startTime = activeResult[0]["StartTime"].c_str();
        long long elapsedSeconds = static_cast<long long>(activeResult[0]["ElapsedSeconds"]);
        double hourlyRate = static_cast<double>(activeResult[0]["HourlyRate"]);

        long long hours = elapsedSeconds / 3600;
        long long minutes = (elapsedSeconds % 3600) / 60;
        long long seconds = elapsedSeconds % 60;

        RentalCost cost = calculateCost(elapsedSeconds, hourlyRate);
        bool isStudent = (currentRole == 'S');

        Util::printHeader("Ongoing Bike Rental", 60, '=');
        cout << "Rental ID       : #" << rentalID << "\n";
        cout << "Bike ID         : #" << bikeID << " (" << modelName << ")\n";
        cout << "Pick-up Station : " << pickUpStationName << "\n";
        cout << "Start Time      : " << startTime << "\n";
        cout << "Elapsed Time    : " << hours << "h " << minutes << "m " << seconds << "s ("
             << cost.billableMinutes << " minute(s) billable)\n";
        cout << "Hourly Rate     : RM " << fixed << setprecision(2) << hourlyRate << " / hour\n";
        if (isStudent) {
            cout << "Pricing Tier    : Student (" << static_cast<int>(Settings::discount) << "% Discount Applied)\n";
            cout << "Estimated Cost  : RM " << fixed << setprecision(2) << cost.totalPayable
                 << " (Standard: RM " << cost.standardFee << ", Discount: -RM " << cost.discount << ")\n";
        } else {
            cout << "Pricing Tier    : Standard (Non-Student)\n";
            cout << "Estimated Cost  : RM " << fixed << setprecision(2) << cost.totalPayable << "\n";
        }
        Util::printDivider(60, '-');
        cout << "1. Return Bike & End Trip\n";
        cout << "2. Return to Main Menu\n";
        Util::printDivider(60, '=');

        switch (Util::getInput()) {
            case 1: {
                bool tripCompleted = false;
                BikeManagement bikeManagement(db, currentUserID, currentRole);
                while (true) {
                    string dropOffStationName;
                    int availableSlots = 0;
                    int dropOffStationID = bikeManagement.selectLocation(&dropOffStationName, &availableSlots, "Return Bike - Select Drop-off Station");
                    if (dropOffStationID <= 0) {
                        break; // User cancelled drop-off selection, return to ongoing rental menu
                    }

                    if (availableSlots <= 0) {
                        Util::clearScreen();
                        cout << "[ERROR] Station '" << dropOffStationName << "' has no free docking slots!\n";
                        cout << "Please return your bike to a station with available capacity.\n\n";
                        Util::pause();
                        continue; // Loop back to select another station
                    }

                    // Recalculate final duration and fee up to the exact moment of return
                    long long finalSeconds = elapsedSeconds;
                    try {
                        mysqlpp::StoreQueryResult finalQuery = Query::getActiveRentalForUser(db, currentUserID);
                        if (finalQuery && !finalQuery.empty()) {
                            finalSeconds = static_cast<long long>(finalQuery[0]["ElapsedSeconds"]);
                        }
                    } catch (const mysqlpp::Exception&) {
                        // Fallback to elapsedSeconds
                    }

                    RentalCost finalCost = calculateCost(finalSeconds, hourlyRate);

                    Util::clearScreen();
                    Util::printHeader("Confirm Trip Return", 60, '=');
                    cout << "Drop-off Station : " << dropOffStationName << "\n";
                    cout << "Total Duration   : " << finalCost.billableMinutes << " minute(s)\n";
                    cout << "Standard Charge  : RM " << fixed << setprecision(2) << finalCost.standardFee << "\n";
                    if (isStudent) {
                        cout << "Student Discount : -RM " << fixed << setprecision(2) << finalCost.discount
                             << " (" << static_cast<int>(Settings::discount) << "% off)\n";
                    }
                    cout << "Total Payable    : RM " << fixed << setprecision(2) << finalCost.totalPayable << "\n";
                    Util::printDivider(60, '-');

                    if (!Util::confirm("Confirm return and complete payment? (y/n): ")) {
                        Util::clearScreen();
                        cout << "Bike return cancelled. Ride session remains active.\n\n";
                        Util::pause();
                        break; // Return cancelled, return to ongoing rental menu
                    }

                    // End rental & transition bike to Low Battery ('L') at drop-off station
                    try {
                        Query::returnBike(db, rentalID, bikeID, dropOffStationID, 'L');

                        Util::clearScreen();
                        Util::printHeader("Trip Completed - Rental Receipt", 60, '=');
                        cout << "Rental ID        : #" << rentalID << "\n";
                        cout << "Bike ID          : #" << bikeID << " (" << modelName << ")\n";
                        cout << "Pick-up Station  : " << pickUpStationName << "\n";
                        cout << "Drop-off Station : " << dropOffStationName << "\n";
                        cout << "Start Time       : " << startTime << "\n";
                        cout << "Total Duration   : " << finalCost.billableMinutes << " minute(s)\n";
                        Util::printDivider(60, '-');
                        cout << "Standard Rate    : RM " << fixed << setprecision(2) << hourlyRate << " / hour\n";
                        cout << "Standard Charge  : RM " << fixed << setprecision(2) << finalCost.standardFee << "\n";
                        if (isStudent) {
                            cout << "Student Discount : -RM " << fixed << setprecision(2) << finalCost.discount
                                 << " (" << static_cast<int>(Settings::discount) << "% off)\n";
                        }
                        Util::printDivider(60, '-');
                        cout << "TOTAL AMOUNT PAID: RM " << fixed << setprecision(2) << finalCost.totalPayable << "\n";
                        Util::printDivider(60, '=');
                        cout << "Bike #" << bikeID << " docked at " << dropOffStationName
                             << " and state set to Low Battery ('L').\n\n";
                        Util::pause();
                        tripCompleted = true;
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] Failed to complete rental: " << exception.what() << "\n\n";
                        Util::pause();
                    }
                    break;
                }
                if (tripCompleted) return;
                break;
            }
            case 2:
                Util::clearScreen();
                return;
            default:
                Util::invalidChoice();
        }
    }
}
