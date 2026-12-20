#ifndef BIKE_MANAGEMENT_H
#define BIKE_MANAGEMENT_H

#include "Database.h"

class BikeManagement {
public:
    BikeManagement(Database& database, int userID, char role)
        : db(database), currentUserID(userID), currentRole(role) {}

    void menu();
    static int selectLocation(Database& db, std::string& locationName, const std::string& header,
                              bool requireFreeSlot = false, int* availableSlots = nullptr);
    static std::string getStateDisplayName(char state);
    static std::string locationSlotError(int status, const char* label = "location");

private:
    Database& db;
    int currentUserID;
    char currentRole; // 'E' (Staff) or 'A' (Admin)

    void chargeBike();
    void repairBike();
    void manageCatalog(bool isLocations);
};

#endif
