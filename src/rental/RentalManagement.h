#ifndef RENTAL_MANAGEMENT_H
#define RENTAL_MANAGEMENT_H

#include "Database.h"
#include <string>

class RentalManagement {
public:
    RentalManagement(Database& db, int userID, char role);

    void rentBike();
    void activeRental(mysqlpp::StoreQueryResult initialRental = {});
    void rentalHistory();
    void menu();

    struct RentalCost {
        int billableMinutes;
        double standardFee;
        double discount;
        double totalPayable;
    };

    static RentalCost calculateCost(long long elapsedSeconds, double hourlyRate, char role);
    static std::string formatCostBreakdown(double hourlyRate,
                                           const RentalCost& cost,
                                           char role,
                                           const std::string& totalLabel);

private:
    Database& db;
    int currentUserID;
    char currentRole; // 'S', 'N', 'E', 'A'

    void manageActiveRentals();
};

#endif // RENTAL_MANAGEMENT_H
