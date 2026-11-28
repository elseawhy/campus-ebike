#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>
#include <iomanip>

using namespace std;

int BikeManagement::selectLocation(string* locationName, 
                                   int* availableSlots, 
                                   const string& header) {
    string title = header.empty() ? ((currentRole == 'A') ? "LOCATIONS" : "CAMPUS LOCATIONS") : header;
    mysqlpp::StoreQueryResult result;
    try {
        result = Query::getStationsWithCounts(db);
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Failed to query locations: " << exception.what() << "\n\n";
        Util::pause();
        return 0;
    }

    if (!result || result.empty()) {
        cout << "No campus locations currently configured in the system.\n";
        Util::pause();
        return 0;
    }

    int selectedID = Util::paginate(result, title, "Select Location");
    if (selectedID <= 0) {
        return 0;
    }
    for (size_t i = 0; i < result.size(); ++i) {
        if (static_cast<int>(result[i][0]) == selectedID) {
            if (locationName != nullptr) {
                *locationName = string(result[i]["Location Name"]);
            }
            if (availableSlots != nullptr) {
                *availableSlots = static_cast<int>(result[i]["Free Slots"]);
            }
            return selectedID;
        }
    }
    return 0;
}

void BikeManagement::viewLocation() {
    while (true) {
        string locationName;
        int selectedID = selectLocation(&locationName);
        if (selectedID <= 0) {
            break;
        }

        bool inLocationDetails = true;
        string statusMessage = "";
        while (inLocationDetails) {
            mysqlpp::StoreQueryResult locationResult;
            try {
                locationResult = Query::getStationsWithCounts(db, selectedID);
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                Util::pause();
                break;
            }

            if (!locationResult || locationResult.empty()) {
                cout << "[ERROR] Location ID #" << selectedID << " no longer exists.\n\n";
                Util::pause();
                break;
            }

            locationName = string(locationResult[0]["Location Name"]);
            int capacity = static_cast<int>(locationResult[0]["Capacity"]);
            int parkedBikes = static_cast<int>(locationResult[0]["Parked Bikes"]);

            string info = "  Location ID:   #" + to_string(selectedID) + "\n"
                        + "  Location Name: " + locationName + "\n"
                        + "  Dock Capacity: " + to_string(capacity) + " bike(s)\n"
                        + "  Parked Bikes:  " + to_string(parkedBikes) + " bike(s)\n"
                        + "  Free Slots:    " + string(locationResult[0]["Free Slots"]) + " slot(s)\n";
            if (!statusMessage.empty()) {
                info += "  " + statusMessage + "\n";
            }

            int action = 0;
            if (currentRole == 'A') {
                const string options[] = {
                    "View Bikes at Location",
                    "Update Location Name",
                    "Update Capacity",
                    "Delete Location",
                    "Return to Location List"
                };
                action = Util::selectMenu("Selected Location: " + locationName, options, 65, info);
            } else {
                const string options[] = {
                    "View Bikes at Location",
                    "Return to Location List"
                };
                action = Util::selectMenu("Selected Location: " + locationName, options, 65, info);
                if (action == 2) action = 5;
            }
            statusMessage = "";

            switch (action) {
                case 1: {
                    // View bikes parked here
                    try {
                        mysqlpp::StoreQueryResult bikes = Query::getBikesAtLocation(db, selectedID);
                        Util::printHeader("Bikes at " + locationName, 60, '=');
                        cout << left << setw(10) << "Bike ID"
                             << setw(30) << "Model Name"
                             << setw(20) << "State" << "\n";
                        Util::printDivider(60, '-');

                        if (!bikes || bikes.empty()) {
                            cout << "No bikes currently parked at this location.\n";
                        } else {
                            for (size_t b = 0; b < bikes.size(); ++b) {
                                cout << left << setw(10) << bikes[b]["BikeID"]
                                     << setw(30) << bikes[b]["ModelName"]
                                     << setw(20) << getStateDisplayName(bikes[b]["State"].at(0)) << "\n";
                            }
                        }
                        Util::printDivider(60, '-');
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                    }
                    Util::pause();
                    break;
                }
                case 2: {
                    // Update Location Name (Admin Only)
                    Util::printHeader("Update Location Name", 55, '-');
                    cout << "Current Name: " << locationName << "\n\n";
                    string newName = Util::readLine("Enter new Location Name (or 0 to cancel): ");
                    if (!newName.empty() && newName != "0" && newName != locationName) {
                        try {
                            if (Query::locationExists(db, newName)) {
                                Util::clearScreen();
                                cout << "[ERROR] A location named '" << newName << "' already exists.\n\n";
                                Util::pause();
                            } else {
                                Query::updateLocationName(db, selectedID, newName);
                                statusMessage = "[SUCCESS] Location name updated to '" + newName + "'!";
                            }
                        } catch (const mysqlpp::Exception& exception) {
                            Util::clearScreen();
                            cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    } else {
                        statusMessage = "No changes made.";
                    }
                    break;
                }
                case 3: {
                    // Update Capacity (Admin Only)
                    Util::printHeader("Update Docking Capacity", 55, '-');
                    cout << "Location: " << locationName << "\n";
                    cout << "Current Capacity: " << capacity << " bike(s) (" << parkedBikes << " currently parked)\n\n";
                    int newCapacity = Util::getInput("Enter new Capacity (minimum " + to_string(parkedBikes) + ", or 0 to cancel): ");
                    if (newCapacity <= 0 || newCapacity == capacity) {
                        statusMessage = "No changes made.";
                    } else if (newCapacity < parkedBikes) {
                        Util::clearScreen();
                        cout << "[ERROR] Cannot set capacity to " << newCapacity << ".\n";
                        cout << "There are currently " << parkedBikes << " bikes parked at this location.\n";
                        cout << "Please reassign or move those bikes before reducing capacity.\n\n";
                        Util::pause();
                    } else {
                        try {
                            Query::updateLocationCapacity(db, selectedID, newCapacity);
                            statusMessage = "[SUCCESS] Capacity updated to " + to_string(newCapacity) + " bikes!";
                        } catch (const mysqlpp::Exception& exception) {
                            Util::clearScreen();
                            cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    }
                    break;
                }
                case 4: {
                    // Delete Location (Admin Only)
                    if (parkedBikes > 0) {
                        cout << "[ERROR] Cannot delete location '" << locationName << "':\n";
                        cout << "There are currently " << parkedBikes << " bike(s) registered at this location.\n";
                        cout << "Please move or reassign those bikes before deleting this location.\n\n";
                        Util::pause();
                        break;
                    }

                    Util::printHeader("Delete Location: " + locationName, 55, '-');

                    if (Util::confirm("Are you sure you want to delete Location '" + locationName + "' (ID #" + to_string(selectedID) + ")? (y/n): ")) {
                        try {
                            Query::deleteLocation(db, selectedID);
                            Util::clearScreen();
                            cout << "[SUCCESS] Location '" << locationName << "' deleted successfully!\n\n";
                            Util::pause();
                            inLocationDetails = false; // location deleted, return to list
                        } catch (const mysqlpp::Exception& exception) {
                            Util::clearScreen();
                            cerr << "[ERROR] Delete failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    } else {
                        statusMessage = "Deletion cancelled.";
                    }
                    break;
                }
                case 5:
                    inLocationDetails = false;
                    break;
            }
        }
        Util::clearScreen();
    }
}
