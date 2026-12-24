#ifndef BIKE_MANAGEMENT_H
#define BIKE_MANAGEMENT_H

#include "Database.h"

class BikeManagement {
public:
    static void menu(Database& db, int currentUserID, char currentRole);
    static int selectLocation(Database& db, std::string& locationName, const std::string& header,
                              bool requireFreeSlot = false, int* availableSlots = nullptr);
    static std::string getStateDisplayName(char state);
    static std::string locationSlotError(int status, const char* label = "location");

private:
    static void chargeBike(Database& db, int currentUserID, char currentRole);
    static void repairBike(Database& db, int currentUserID, char currentRole);
    static void manageCatalog(Database& db, int currentUserID, char currentRole, bool isLocations);
};

#endif
