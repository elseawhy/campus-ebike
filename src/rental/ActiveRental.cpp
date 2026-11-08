#include "rental/RentalManagement.h"
#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;

void RentalManagement::activeRental() {
    Util::clearScreen();

    mysqlpp::StoreQueryResult activeResult;
    try {
        activeResult = Query::getActiveRentalForUser(db, currentUserID);
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Failed to query active rental: " << exception.what() << "\n\n";
        Util::pause();
        return;
    }

    if (!activeResult || activeResult.empty()) {
        Util::printHeader("Active Rental", 60, '=');
        cout << "[NOTICE] You have no active rental sessions.\n\n";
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

    int billableMinutes = static_cast<int>((elapsedSeconds + 59) / 60);
    if (billableMinutes < 1) billableMinutes = 1;

    double standardFee = (billableMinutes / 60.0) * hourlyRate;
    bool isStudent = (currentRole == 'S');
    double discountAmount = isStudent ? (standardFee * (RentalManagement::STUDENT_DISCOUNT_PERCENT / 100.0)) : 0.0;
    double estimatedFee = standardFee - discountAmount;

    Util::printHeader("Ongoing Bike Rental", 60, '=');
    cout << "Rental ID       : #" << rentalID << "\n";
    cout << "Bike ID         : #" << bikeID << " (" << modelName << ")\n";
    cout << "Pick-up Station : " << pickUpStationName << "\n";
    cout << "Start Time      : " << startTime << "\n";
    cout << "Elapsed Time    : " << hours << "h " << minutes << "m " << seconds << "s ("
         << billableMinutes << " minute(s) billable)\n";
    cout << "Hourly Rate     : RM " << fixed << setprecision(2) << hourlyRate << " / hour\n";
    if (isStudent) {
        cout << "Pricing Tier    : Student (" << static_cast<int>(RentalManagement::STUDENT_DISCOUNT_PERCENT) << "% Discount Applied)\n";
        cout << "Estimated Cost  : RM " << fixed << setprecision(2) << estimatedFee
             << " (Standard: RM " << standardFee << ", Discount: -RM " << discountAmount << ")\n";
    } else {
        cout << "Pricing Tier    : Standard (Non-Student)\n";
        cout << "Estimated Cost  : RM " << fixed << setprecision(2) << estimatedFee << "\n";
    }
    Util::printDivider(60, '-');
    cout << "1. Return Bike & End Trip\n";
    cout << "2. Return to Main Menu\n";
    Util::printDivider(60, '=');

    switch (Util::getChoice()) {
        case 1: {
            // Select Drop-off Station
            BikeManagement bikeManagement(db, currentUserID, currentRole);
            string dropOffStationName;
            int availableSlots = 0;
            int dropOffStationID = bikeManagement.selectLocation(&dropOffStationName, &availableSlots, "Return Bike - Select Drop-off Station");
            if (dropOffStationID <= 0) {
                return; // User cancelled
            }

            if (availableSlots <= 0) {
                Util::clearScreen();
                cout << "[ERROR] Station '" << dropOffStationName << "' has no free docking slots!\n";
                cout << "Please return your bike to a station with available capacity.\n\n";
                Util::pause();
                return;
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

            int finalMinutes = static_cast<int>((finalSeconds + 59) / 60);
            if (finalMinutes < 1) finalMinutes = 1;

            double finalStandardFee = (finalMinutes / 60.0) * hourlyRate;
            double finalDiscount = isStudent ? (finalStandardFee * (RentalManagement::STUDENT_DISCOUNT_PERCENT / 100.0)) : 0.0;
            double finalPayable = finalStandardFee - finalDiscount;

            Util::clearScreen();
            Util::printHeader("Confirm Trip Return", 60, '=');
            cout << "Drop-off Station : " << dropOffStationName << "\n";
            cout << "Total Duration   : " << finalMinutes << " minute(s)\n";
            cout << "Standard Charge  : RM " << fixed << setprecision(2) << finalStandardFee << "\n";
            if (isStudent) {
                cout << "Student Discount : -RM " << fixed << setprecision(2) << finalDiscount
                     << " (" << static_cast<int>(RentalManagement::STUDENT_DISCOUNT_PERCENT) << "% off)\n";
            }
            cout << "Total Payable    : RM " << fixed << setprecision(2) << finalPayable << "\n";
            Util::printDivider(60, '-');

            string confirmation = Util::readLine("Confirm return and complete payment? (y/n): ");
            if (confirmation.empty() || (confirmation[0] != 'y' && confirmation[0] != 'Y')) {
                Util::clearScreen();
                cout << "Bike return cancelled. Ride session remains active.\n\n";
                Util::pause();
                return;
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
                cout << "Total Duration   : " << finalMinutes << " minute(s)\n";
                Util::printDivider(60, '-');
                cout << "Standard Rate    : RM " << fixed << setprecision(2) << hourlyRate << " / hour\n";
                cout << "Standard Charge  : RM " << fixed << setprecision(2) << finalStandardFee << "\n";
                if (isStudent) {
                    cout << "Student Discount : -RM " << fixed << setprecision(2) << finalDiscount
                         << " (" << static_cast<int>(RentalManagement::STUDENT_DISCOUNT_PERCENT) << "% off)\n";
                }
                Util::printDivider(60, '-');
                cout << "TOTAL AMOUNT PAID: RM " << fixed << setprecision(2) << finalPayable << "\n";
                Util::printDivider(60, '=');
                cout << "Bike #" << bikeID << " docked at " << dropOffStationName
                     << " and state set to Low Battery ('L').\n\n";
                Util::pause();
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Failed to complete rental: " << exception.what() << "\n\n";
                Util::pause();
            }
            break;
        }
        case 2:
            Util::clearScreen();
            return;
        default:
            Util::invalidChoice();
    }
}
