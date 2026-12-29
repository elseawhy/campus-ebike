#ifndef BIKE_MANAGEMENT_H
#define BIKE_MANAGEMENT_H

#include "Database.h"

class BikeManagement {
public:
    static void menu();
    static int selectLocation(std::string& locationName, const std::string& header, int* availableSlots = nullptr);
    static std::string getStateDisplayName(char state) {
        static const char *codes = "AILCDRSX", *names[] = { "Available", "In Use", "Low Battery", "Charging", "Damaged", "Under Repair", "Stolen", "Disposed" };
        for (int index = 0; codes[index]; ++index)
            if (codes[index] == state) return names[index];
        return std::string(1, state);
    }
    static std::string locationSlotError(int status) {
        return std::string("[ERROR] Selected ") + (status < -4 ? "dock " : (status < -2 ? "drop-off " : "")) + "location" + (status % 2 == 0 ? " no longer exists" : " is now full") + ". Please choose another location.";
    }

private:
    static void chargeBike();
    static void repairBike();
    static void manageCatalog(bool isLocations);
};

#endif
