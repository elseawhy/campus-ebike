#ifndef RENTAL_MANAGEMENT_H
#define RENTAL_MANAGEMENT_H

#include "Database.h"
#include "Settings.h"
#include <string>

using namespace std;

class RentalManagement {
public:
    RentalManagement(Database& db, int userID, char role);

    void rentBike();
    void activeRental();
    void rentalHistory();
    void menu();

    struct RentalCost {
        int billableMinutes;
        double standardFee;
        double discount;
        double totalPayable;
    };

    static RentalCost calculateCost(long long elapsedSeconds, double hourlyRate, char role);
    RentalCost calculateCost(long long elapsedSeconds, double hourlyRate) const;

private:
    Database& db;
    int currentUserID;
    char currentRole; // 'S', 'N', 'E', 'A'

    void manageActiveRentals();
};

#endif // RENTAL_MANAGEMENT_H
