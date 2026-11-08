#ifndef RENTAL_MANAGEMENT_H
#define RENTAL_MANAGEMENT_H

#include "Database.h"
#include <string>

using namespace std;

class RentalManagement {
public:
    static constexpr double STUDENT_DISCOUNT_PERCENT = 40.0;

    RentalManagement(Database& db, int userID, char role);

    void rentBike();
    void activeRental();

private:
    Database& db;
    int currentUserID;
    char currentRole; // 'S', 'N', 'E', 'A'
};

#endif // RENTAL_MANAGEMENT_H
