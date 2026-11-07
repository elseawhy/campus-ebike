#ifndef BIKE_MANAGEMENT_H
#define BIKE_MANAGEMENT_H

#include "Database.h"
#include <string>

using namespace std;

class BikeManagement {
public:
    BikeManagement(Database& db, int userID, const string& role);

    void menu();

private:
    Database& db;
    int currentUserID;
    string currentRole; // "E" (Staff) or "A" (Admin)

    string getStateDisplayName(const string& state) const;

    // 1-to-1 matching the 6 subsystem features
    void viewSelectBike();
    void addBike();
    void chargeBike();
    void repairBike();
    void viewModel();
    void addModel();
};

#endif
