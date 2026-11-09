#ifndef BIKE_MANAGEMENT_H
#define BIKE_MANAGEMENT_H

#include "Database.h"
#include <string>

using namespace std;

class BikeManagement {
public:
    BikeManagement(Database& db, int userID, char role);

    void menu();
    int selectLocation(string* selectedLocationName = nullptr, 
                       int* availableSlots = nullptr, 
                       const string& customHeader = "",
                       size_t* pageTracker = nullptr);
    int selectModel(string* selectedModelName = nullptr, 
                    double* hourlyRate = nullptr, 
                    const string& customHeader = "",
                    size_t* pageTracker = nullptr);
    int selectBike(int stationID = 0, 
                   char stateFilter = '\0', 
                   string* selectedModelName = nullptr, 
                   double* hourlyRate = nullptr, 
                   const string& customHeader = "",
                   size_t* pageTracker = nullptr);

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
