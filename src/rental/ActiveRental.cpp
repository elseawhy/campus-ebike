#include "rental/RentalManagement.h"
#include "Settings.h"
#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

RentalManagement::RentalCost RentalManagement::calculateCost(long long elapsedSeconds, double hourlyRate, char role) {
    int billableMinutes = static_cast<int>((elapsedSeconds + 59) / 60);
    if (billableMinutes < 1) billableMinutes = 1;

    double standardFee = (billableMinutes / 60.0) * hourlyRate;
    double totalPayable = Settings::applyDiscount(standardFee, role);

    return { billableMinutes, standardFee, standardFee - totalPayable, totalPayable };
}

string RentalManagement::formatCostBreakdown(double hourlyRate,
                                             const RentalCost& cost,
                                             char role,
                                             const string& totalLabel) {
    string text = "Standard Rate    : RM " + Util::formatMoney(hourlyRate) + " / hour\n"
                + "Standard Charge  : RM " + Util::formatMoney(cost.standardFee) + "\n";
    if (role == 'S') {
        text += "Student Discount : -RM " + Util::formatMoney(cost.discount)
              + " (" + Util::formatNumber(Settings::discount) + "% off)\n";
    }
    text += string(60, '-') + "\n"
          + totalLabel + ": RM " + Util::formatMoney(cost.totalPayable) + "\n";
    return text;
}

void RentalManagement::activeRental(mysqlpp::StoreQueryResult activeResult) {
    bool useCachedResult = !activeResult.empty();

    while (true) {
        if (!useCachedResult) {
            try {
                activeResult = Query::getActiveRentalForUser(db, currentUserID);
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Failed to query active rental: " << exception.what() << "\n\n";
                Util::pause();
                return;
            }
        }
        useCachedResult = false;

        if (activeResult.empty()) {
            return;
        }

        int rentalID = static_cast<int>(activeResult[0]["RentalID"]);
        int bikeID = static_cast<int>(activeResult[0]["BikeID"]);
        string modelName = string(activeResult[0]["ModelName"]);
        string pickUpStationName = string(activeResult[0]["LocationName"]);
        string startTime = string(activeResult[0]["StartTime"]);
        long long seconds = static_cast<long long>(activeResult[0]["ElapsedSeconds"]);
        double hourlyRate = static_cast<double>(activeResult[0]["HourlyRate"]);

        RentalCost cost = calculateCost(seconds, hourlyRate, currentRole);

        string info = "Rental ID       : #" + to_string(rentalID) + "\n"
                    + "Bike ID         : #" + to_string(bikeID) + " (" + modelName + ")\n"
                    + "Pick-up Location: " + pickUpStationName + "\n"
                    + "Start Time      : " + startTime + "\n"
                    + "Elapsed Time    : " + Util::formatDuration(seconds) + " ("
                    + to_string(cost.billableMinutes) + " minute(s) billable)\n"
                    + "Hourly Rate     : RM " + Util::formatMoney(hourlyRate) + " / hour\n";

        if (currentRole == 'S') {
            info += "Pricing Tier    : Student (" + Util::formatNumber(Settings::discount) + "% Discount Applied)\n"
                  + "Estimated Cost  : RM " + Util::formatMoney(cost.totalPayable)
                  + " (Standard: RM " + Util::formatMoney(cost.standardFee)
                  + ", Discount: -RM " + Util::formatMoney(cost.discount) + ")\n";
        } else {
            info += "Pricing Tier    : Standard (Non-Student)\n"
                  + string("Estimated Cost  : RM ") + Util::formatMoney(cost.totalPayable) + "\n";
        }

        const string options[] = {
            "Return Bike & End Trip",
            "Return to Main Menu"
        };

        switch (Util::selectMenu("Ongoing Bike Rental", options, 60, info)) {
            case 1: {
                while (true) {
                    string dropOffStationName;
                    int availableSlots = 0;
                    int dropOffStationID = BikeManagement::selectLocation(
                        db, &dropOffStationName, &availableSlots, "Return Bike - Select Drop-off Location");
                    if (dropOffStationID <= 0) {
                        break;
                    }

                    if (availableSlots <= 0) {
                        Util::clearScreen();
                        cout << "[ERROR] Location '" << dropOffStationName << "' has no free docking slots!\n"
                             << "Please return your bike to a location with available capacity.\n\n";
                        Util::pause();
                        continue;
                    }

                    long long finalSeconds = seconds;
                    try {
                        mysqlpp::StoreQueryResult finalQuery = Query::getActiveRentalForUser(db, currentUserID);
                        if (!finalQuery.empty()) {
                            finalSeconds = static_cast<long long>(finalQuery[0]["ElapsedSeconds"]);
                        }
                    } catch (const mysqlpp::Exception&) {}

                    RentalCost finalCost = calculateCost(finalSeconds, hourlyRate, currentRole);

                    Util::clearScreen();
                    Util::printHeader("Confirm Trip Return", 60, '=');
                    cout << "Drop-off Location: " << dropOffStationName << "\n"
                         << "Total Duration   : " << finalCost.billableMinutes << " minute(s)\n"
                         << formatCostBreakdown(hourlyRate, finalCost, currentRole, "Total Payable    ");
                    Util::printDivider(60, '-');

                    if (!Util::confirm("Confirm return and complete payment? (y/n): ")) {
                        Util::clearScreen();
                        cout << "Bike return cancelled. Ride session remains active.\n\n";
                        Util::pause();
                        break;
                    }

                    try {
                        Query::returnBike(db, rentalID, bikeID, dropOffStationID);

                        Util::clearScreen();
                        Util::printHeader("Trip Completed - Rental Receipt", 60, '=');
                        cout << "Rental ID        : #" << rentalID << "\n"
                             << "Bike ID          : #" << bikeID << " (" << modelName << ")\n"
                             << "Pick-up Location : " << pickUpStationName << "\n"
                             << "Drop-off Location: " << dropOffStationName << "\n"
                             << "Start Time       : " << startTime << "\n"
                             << "Total Duration   : " << finalCost.billableMinutes << " minute(s)\n";
                        Util::printDivider(60, '-');
                        cout << formatCostBreakdown(hourlyRate, finalCost, currentRole, "TOTAL AMOUNT PAID");
                        Util::printDivider(60, '=');
                        cout << "Bike #" << bikeID << " docked at " << dropOffStationName
                             << " and state set to Low Battery ('L').\n\n";
                        Util::pause();
                        return;
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] Failed to complete rental: " << exception.what() << "\n\n";
                        Util::pause();
                    }
                    break;
                }
                break;
            }
            case 2:
                return;
        }
    }
}
