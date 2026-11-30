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

    BikeManagement(Database& db, int userID, char role);

    void menu();
    static int selectLocation(Database& db,
                              std::string* locationName = nullptr,
                              int* availableSlots = nullptr,
                              const std::string& header = "");
    static int selectModel(Database& db,
                           std::string* modelName = nullptr,
                           const std::string& header = "");
    static SelectedBike selectBike(Database& db,
                                   int locationID = 0,
                                   char state = '\0',
                                   const std::string& header = "");
    static std::string getStateDisplayName(char state);

private:
    Database& db;
    int currentUserID;
    char currentRole; // 'E' (Staff) or 'A' (Admin)

    void chargeSingleBike(int stationID, const std::string& stationName, long long currentCount, bool plugIn);
    void chargeBatchBikes(int stationID, const std::string& stationName, long long currentCount, bool plugIn);
    bool promptUniqueName(const std::string& headerTitle,
                          const std::string& label,
                          bool (*existsCheck)(Database&, const std::string&),
                          std::string& outName);

    void viewSelectBike();
    void addBike();
    void chargeBike();
    void repairBike();
    void viewModel();
    void addModel();
    void viewLocation();
    void addLocation();
    void viewDeletedBike();
    void viewStolenBike();
};

#endif
