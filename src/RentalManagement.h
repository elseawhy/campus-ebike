#ifndef RENTAL_MANAGEMENT_H
#define RENTAL_MANAGEMENT_H

#include "Database.h"
#include <string>

class RentalManagement {
public:
    RentalManagement(Database& db, int userID, char role)
        : db(db), currentUserID(userID), currentRole(role) {}

    void rentBike();
    void activeRental(mysqlpp::StoreQueryResult& activeResult);
    void rentalHistory();
    void menu();

    struct RentalCost {
        int billableMinutes;
        double standardFee;
        double discount;
        double totalPayable;
    };

    static RentalCost calculateCost(long long elapsedSeconds, double hourlyRate, char role);

private:
    Database& db;
    int currentUserID;
    char currentRole; // 'S', 'N', 'E', 'A'
};

#endif // RENTAL_MANAGEMENT_H
