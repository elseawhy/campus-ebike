#ifndef RENTAL_MANAGEMENT_H
#define RENTAL_MANAGEMENT_H

#include "Database.h"

class RentalManagement {
public:
    struct RentalCost { int billableMinutes; double standardFee, discount, totalPayable; };

    static void handleRental(Database& db, int currentUserID, char currentRole);
    static void viewRentals(Database& db, int currentUserID, char currentRole, bool manageAll = false);
    static RentalCost calculateCost(long long elapsedSeconds, double hourlyRate, double discountPercent) {
        long long billableMinutes = (elapsedSeconds > 0) ? ((elapsedSeconds + 59) / 60) : 1,
                  rateCents = static_cast<long long>(hourlyRate * 100.0 + 0.5),
                  standardCents = (billableMinutes * rateCents + 30) / 60,
                  payBasisPoints = 10000 - static_cast<long long>((discountPercent < 0.0 ? 0.0 : (discountPercent > 100.0 ? 100.0 : discountPercent)) * 100.0 + 0.5),
                  totalCents = (billableMinutes * rateCents * payBasisPoints + 300000) / 600000;
        return { static_cast<int>(billableMinutes), standardCents / 100.0, (standardCents - totalCents) / 100.0, totalCents / 100.0 };
    }
    static RentalCost calculateCost(const mysqlpp::Row& row) {
        return calculateCost(static_cast<long long>(row["ElapsedSeconds"]), static_cast<double>(row["HourlyRate"]), static_cast<double>(row["DiscountPercent"]));
    }
};

#endif // RENTAL_MANAGEMENT_H
