#ifndef RENTAL_MANAGEMENT_H
#define RENTAL_MANAGEMENT_H

#include "Database.h"
#include "Settings.h"
#include <string>

using namespace std;

class RentalManagement {
public:
    static double getStudentDiscountPercent() {
        return Settings::studentDiscountPercent;
    }

    RentalManagement(Database& db, int userID, char role);

    void rentBike();
    void activeRental();

    struct RentalCost {
        int billableMinutes;
        double standardFee;
        double discount;
        double totalPayable;
    };

    RentalCost calculateCost(long long elapsedSeconds, double hourlyRate) const;

private:
    Database& db;
    int currentUserID;
    char currentRole; // 'S', 'N', 'E', 'A'
};

#endif // RENTAL_MANAGEMENT_H
