#ifndef BIKE_MANAGEMENT_H
#define BIKE_MANAGEMENT_H

#include "Database.h"
#include <string>

using namespace std;

class BikeManagement {
public:
    struct SelectedBike {
        int id = 0;
        string modelName;
        double hourlyRate = 0.0;
    };

    BikeManagement(Database& db, int userID, char role);

    void menu();
    int selectLocation(string* locationName = nullptr, 
                       int* availableSlots = nullptr, 
                       const string& header = "",
                       int* page = nullptr);
    int selectModel(string* modelName = nullptr, 
                    const string& header = "",
                    int* page = nullptr);
    SelectedBike selectBike(int locationID = 0,
                            char state = '\0',
                            const string& header = "",
                            int* page = nullptr);

private:
    Database& db;
    int currentUserID;
    char currentRole; // 'E' (Staff) or 'A' (Admin)

    string getStateDisplayName(char state) const;
    void chargeSingleBike(int stationID, const string& stationName, bool plugIn);
    void chargeBatchBikes(int stationID, const string& stationName, long long currentCount, bool plugIn);

    // 1-to-1 matching the 6 subsystem features
    void viewSelectBike();
    void addBike();
    void chargeBike();
    void repairBike();
    void viewModel();
    void addModel();
    void viewLocation();
    void addLocation();
    void viewDeletedBike();
};

#endif
