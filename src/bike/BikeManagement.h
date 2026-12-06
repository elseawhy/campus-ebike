#ifndef BIKE_MANAGEMENT_H
#define BIKE_MANAGEMENT_H

#include "Database.h"
#include <string>

class BikeManagement {
public:
    struct SelectedBike {
        int id = 0;
        std::string modelName;
        double hourlyRate = 0.0;
    };

    BikeManagement(Database& db, int userID, char role)
        : db(db), currentUserID(userID), currentRole(role) {}

    void menu();
    static int selectLocation(Database& db,
                              std::string& locationName,
                              const std::string& header,
                              bool requireFreeSlot = false,
                              int* availableSlots = nullptr);
    static SelectedBike selectBike(Database& db,
                                   int locationID,
                                   char state,
                                   const std::string& header,
                                   bool includeRate = true,
                                   const std::string& emptyMessage = "");
    static std::string getStateDisplayName(char state);

private:
    Database& db;
    int currentUserID;
    char currentRole; // 'E' (Staff) or 'A' (Admin)

    void chargeBike();
    void repairBike();
    void manageModels();
    void manageLocations();
};

#endif
