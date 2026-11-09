#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>
#include <limits>

using namespace std;

int BikeManagement::selectLocation(string* selectedLocationName, 
                                   int* availableSlots, 
                                   const string& customHeader,
                                   size_t* pageTracker) {
    size_t localPage = 0;
    size_t& currentPage = (pageTracker != nullptr) ? *pageTracker : localPage;
    string title = customHeader.empty() ? ((currentRole == 'A') ? "LOCATIONS" : "CAMPUS LOCATIONS") : customHeader;

    Util::clearScreen();
    while (true) {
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

        int selectedID = Util::paginate(result, currentPage, title, "Select Location", "Enter Location ID to select (or 0 to cancel): ");
        if (selectedID == 0) {
            return 0;
        }
        if (selectedID > 0) {
            for (size_t i = 0; i < result.size(); ++i) {
                if (static_cast<int>(result[i][0]) == selectedID) {
                    if (selectedLocationName != nullptr) {
                        *selectedLocationName = result[i][1].c_str();
                    }
                    if (availableSlots != nullptr) {
                        *availableSlots = static_cast<int>(result[i][4]);
                    }
                    return selectedID;
                }
            }
        }
    }
}

void BikeManagement::viewLocation() {
    size_t currentPage = 0;
    while (true) {
        string locationName;
        int selectedID = selectLocation(&locationName, nullptr, (currentRole == 'A') ? "LOCATIONS" : "CAMPUS LOCATIONS", &currentPage);
        if (selectedID <= 0) {
            break;
        }

        bool inLocationDetails = true;
        while (inLocationDetails) {
            mysqlpp::StoreQueryResult locationResult;
            try {
                locationResult = Query::getStationsWithCounts(db);
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                Util::pause();
                break;
            }

            int foundIndex = -1;
            for (size_t i = 0; i < locationResult.size(); ++i) {
                if (static_cast<int>(locationResult[i][0]) == selectedID) {
                    foundIndex = static_cast<int>(i);
                    break;
                }
            }

            if (foundIndex < 0) {
                cout << "[ERROR] Location ID #" << selectedID << " no longer exists.\n\n";
                Util::pause();
                break;
            }

            locationName = locationResult[foundIndex][1].c_str();
            int capacity = static_cast<int>(locationResult[foundIndex][2]);
            int parkedBikes = static_cast<int>(locationResult[foundIndex][3]);
            int freeSlots = static_cast<int>(locationResult[foundIndex][4]);

            Util::printHeader("Selected Location: " + locationName, 55, '=');
            cout << "Location ID:   #" << selectedID << "\n";
            cout << "Location Name: " << locationName << "\n";
            cout << "Dock Capacity: " << capacity << " bike(s)\n";
            cout << "Parked Bikes:  " << parkedBikes << " bike(s)\n";
            cout << "Free Slots:    " << freeSlots << " slot(s)\n";
            Util::printDivider(55, '-');
            int optionNumber = 1;
            cout << optionNumber++ << ". View Bikes at Location\n";
            if (currentRole == 'A') {
                cout << optionNumber++ << ". Update Location Name\n";
                cout << optionNumber++ << ". Update Capacity\n";
                cout << optionNumber++ << ". Delete Location\n";
            }
            cout << optionNumber++ << ". Return to Location List\n";
            Util::printDivider(55, '=');

            int choice = Util::getChoice();
            int action = choice;
            if (currentRole != 'A') {
                if (choice == 2) action = 5;      // Return to Location List
                else if (choice > 2) action = -1; // Invalid choice
            }

            switch (action) {
                case 1: {
                    // View bikes parked here
                    Util::clearScreen();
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
                                     << setw(20) << getStateDisplayName(bikes[b]["State"].c_str()[0]) << "\n";
                            }
                        }
                        Util::printDivider(60, '-');
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                    }
                    Util::pause();
                    Util::clearScreen();
                    break;
                }
                case 2: {
                    // Update Location Name (Admin Only)
                    Util::clearScreen();
                    cout << "Current Name: " << locationName << "\n";
                    string newName = Util::readLine("Enter new Location Name (or 0 to cancel): ");

                    if (!newName.empty() && newName != "0") {
                        try {
                            if (Query::locationExists(db, newName)) {
                                Util::clearScreen();
                                cout << "[ERROR] A location named '" << newName << "' already exists.\n\n";
                                Util::pause();
                            } else {
                                Query::updateLocationName(db, selectedID, newName);
                                Util::clearScreen();
                                cout << "[SUCCESS] Location name updated to '" << newName << "'!\n\n";
                            }
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    } else {
                        Util::clearScreen();
                    }
                    break;
                }
                case 3: {
                    // Update Capacity (Admin Only)
                    Util::clearScreen();
                    cout << "Location: " << locationName << "\n";
                    cout << "Current Capacity: " << capacity << " bike(s) (" << parkedBikes << " currently parked)\n";
                    cout << "Enter new Capacity (minimum " << parkedBikes << ", or 0 to cancel): ";
                    int newCapacity;
                    if (cin >> newCapacity && newCapacity > 0) {
                        cin.ignore(numeric_limits<streamsize>::max(), '\n');
                        if (newCapacity < parkedBikes) {
                            Util::clearScreen();
                            cout << "[ERROR] Cannot set capacity to " << newCapacity << ".\n";
                            cout << "There are currently " << parkedBikes << " bikes parked at this location.\n";
                            cout << "Please reassign or move those bikes before reducing capacity.\n\n";
                            Util::pause();
                        } else {
                            try {
                                Query::updateLocationCapacity(db, selectedID, newCapacity);
                                Util::clearScreen();
                                cout << "[SUCCESS] Capacity for '" << locationName << "' updated to " << newCapacity << " bikes!\n\n";
                            } catch (const mysqlpp::Exception& exception) {
                                cerr << "[ERROR] Update failed: " << exception.what() << "\n\n";
                                Util::pause();
                            }
                        }
                    } else {
                        cin.clear();
                        cin.ignore(numeric_limits<streamsize>::max(), '\n');
                        Util::clearScreen();
                    }
                    break;
                }
                case 4: {
                    // Delete Location (Admin Only)
                    Util::clearScreen();
                    if (parkedBikes > 0) {
                        cout << "[ERROR] Cannot delete location '" << locationName << "':\n";
                        cout << "There are currently " << parkedBikes << " bike(s) registered at this location.\n";
                        cout << "Please move or reassign those bikes before deleting this location.\n\n";
                        Util::pause();
                        break;
                    }

                    Util::printHeader("Delete Location: " + locationName, 55, '-');
                    string confirmation = Util::readLine("Are you sure you want to delete Location '" + locationName + "' (ID #" + to_string(selectedID) + ")? (y/n): ");

                    if (!confirmation.empty() && (confirmation[0] == 'y' || confirmation[0] == 'Y')) {
                        try {
                            Query::deleteLocation(db, selectedID);
                            Util::clearScreen();
                            cout << "[SUCCESS] Location '" << locationName << "' deleted successfully!\n\n";
                            Util::pause();
                            inLocationDetails = false; // location deleted, return to list
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Delete failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    } else {
                        Util::clearScreen();
                        cout << "Deletion cancelled.\n\n";
                    }
                    break;
                }
                case 5:
                    Util::clearScreen();
                    inLocationDetails = false;
                    break;
                default:
                    Util::invalidChoice();
            }
        }
        Util::clearScreen();
    }
}
