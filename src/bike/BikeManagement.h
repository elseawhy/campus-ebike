#ifndef BIKE_MANAGEMENT_H
#define BIKE_MANAGEMENT_H

#include "Database.h"
#include <string>

using namespace std;

class BikeManagement {
public:
    BikeManagement(Database& db, int userID, char role);

    void menu();

private:
    Database& db;
    int currentUserID;
    char currentRole; // 'E' (Staff) or 'A' (Admin)

    string getStateDisplayName(char state) const;

    // 1-to-1 matching the 6 subsystem features
    void viewSelectBike();
    void addBike();
    void chargeBike();
    void repairBike();
    void viewModel();
    void addModel();
    void viewLocation();
    void addLocation();
};

#endif
