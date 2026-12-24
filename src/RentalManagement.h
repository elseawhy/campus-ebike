#ifndef RENTAL_MANAGEMENT_H
#define RENTAL_MANAGEMENT_H

#include "Database.h"

class RentalManagement {
public:
    struct RentalCost { int billableMinutes; double standardFee, discount, totalPayable; };

    static void handleRental(Database& db, int currentUserID, char currentRole);
    static void viewRentals(Database& db, int currentUserID, char currentRole, bool manageAll = false);
    static RentalCost calculateCost(long long elapsedSeconds, double hourlyRate, double discountPercent);
};

#endif // RENTAL_MANAGEMENT_H
