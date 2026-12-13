#ifndef RENTAL_MANAGEMENT_H
#define RENTAL_MANAGEMENT_H

#include "Database.h"
#include <string>

class RentalManagement {
public:
    RentalManagement(Database& database, int userID, char role)
        : db(database), currentUserID(userID), currentRole(role) {}

    void handleRental();
    void viewRentals(bool manageAll = false);

    struct RentalCost {
        int billableMinutes;
        double standardFee;
        double discount;
        double totalPayable;
    };

    static RentalCost calculateCost(long long elapsedSeconds, double hourlyRate, double discountPercent);

private:
    Database& db;
    int currentUserID;
    char currentRole; // 'S', 'N', 'E', 'A'
};

#endif // RENTAL_MANAGEMENT_H
