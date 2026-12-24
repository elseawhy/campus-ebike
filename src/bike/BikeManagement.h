#ifndef BIKE_MANAGEMENT_H
#define BIKE_MANAGEMENT_H

#include "Database.h"

class BikeManagement {
public:
    static void menu(Database& db, int currentUserID, char currentRole);
    static int selectLocation(Database& db, std::string& locationName, const std::string& header,
                              bool requireFreeSlot = false, int* availableSlots = nullptr);
    static std::string getStateDisplayName(char state) {
        switch (state) {
            case 'A': return "Available";    case 'I': return "In Use";
            case 'L': return "Low Battery";  case 'C': return "Charging";
            case 'D': return "Damaged";      case 'R': return "Under Repair";
            case 'S': return "Stolen";       case 'X': return "Disposed";
            default:  return std::string(1, state);
        }
    }
    static std::string locationSlotError(int status, const char* label = "location") {
        return std::string("[ERROR] Selected ") + label + (status == -2 ? " no longer exists" : " is now full") + ". Please choose another location.";
    }

private:
    static void chargeBike(Database& db, int currentUserID, char currentRole);
    static void repairBike(Database& db, int currentUserID, char currentRole);
    static void manageCatalog(Database& db, int currentUserID, char currentRole, bool isLocations);
};

#endif
