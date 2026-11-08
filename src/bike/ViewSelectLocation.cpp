#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>
#include <limits>

using namespace std;

int BikeManagement::selectLocation(string* selectedLocationName, int* availableSlots, const string& customHeader) {
    size_t currentPage = 0;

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
            Util::printDivider(60, '-');
            cout << "No campus locations currently configured in the system.\n";
            Util::printDivider(60, '-');
            Util::pause();
            return 0;
        }

        size_t totalLocations = result.size();
        size_t totalPages = (totalLocations + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;
        if (currentPage >= totalPages) currentPage = totalPages - 1;

        size_t startIndex = currentPage * Util::PAGE_SIZE;
        size_t endIndex = (startIndex + Util::PAGE_SIZE < totalLocations) ? (startIndex + Util::PAGE_SIZE) : totalLocations;

        // Dynamic column width calculation for current page
        size_t columnIdLength       = string("Location ID").length();
        size_t columnNameLength     = string("Location Name").length();
        size_t columnCapacityLength = string("Capacity").length();
        size_t columnParkedLength   = string("Parked Bikes").length();
        size_t columnFreeLength     = string("Free Slots").length();

        for (size_t i = startIndex; i < endIndex; ++i) {
            if (result[i]["LocationID"].length() > columnIdLength) columnIdLength = result[i]["LocationID"].length();
            if (result[i]["LocationName"].length() > columnNameLength) columnNameLength = result[i]["LocationName"].length();
            if (result[i]["Capacity"].length() > columnCapacityLength) columnCapacityLength = result[i]["Capacity"].length();
            if (result[i]["CurrentBikes"].length() > columnParkedLength) columnParkedLength = result[i]["CurrentBikes"].length();

            int capacity = static_cast<int>(result[i]["Capacity"]);
            int parkedBikes = static_cast<int>(result[i]["CurrentBikes"]);
            size_t freeLength = to_string(capacity > parkedBikes ? capacity - parkedBikes : 0).length();
            if (freeLength > columnFreeLength) columnFreeLength = freeLength;
        }

        size_t padId       = columnIdLength + 2;
        size_t padName     = columnNameLength + 2;
        size_t padCapacity = columnCapacityLength + 2;
        size_t padParked   = columnParkedLength + 2;
        size_t padFree     = columnFreeLength;

        size_t tableWidth = padId + padName + padCapacity + padParked + padFree;
        size_t minimumNavWidth = 72; // "[1] Previous Page | [2] Next Page | [3] Select Location | [4] Cancel"
        int totalWidth = static_cast<int>(tableWidth > minimumNavWidth ? tableWidth : minimumNavWidth);

        string headerTitle = customHeader.empty() ? ((currentRole == 'A') ? "LOCATIONS" : "CAMPUS LOCATIONS") : customHeader;
        headerTitle += " (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")";

        Util::printHeader(headerTitle, totalWidth, '=');
        cout << left << setw(padId)       << "Location ID"
             << setw(padName)     << "Location Name"
             << setw(padCapacity) << "Capacity"
             << setw(padParked)   << "Parked Bikes"
             << setw(padFree)     << "Free Slots" << "\n";
        Util::printDivider(totalWidth, '-');

        for (size_t i = startIndex; i < endIndex; ++i) {
            int capacity = static_cast<int>(result[i]["Capacity"]);
            int parkedBikes = static_cast<int>(result[i]["CurrentBikes"]);
            int freeSlots = (capacity > parkedBikes) ? (capacity - parkedBikes) : 0;

            cout << left << setw(padId)       << result[i]["LocationID"]
                 << setw(padName)     << result[i]["LocationName"]
                 << setw(padCapacity) << capacity
                 << setw(padParked)   << parkedBikes
                 << setw(padFree)     << freeSlots << "\n";
        }
        Util::printDivider(totalWidth, '-');
        cout << "[1] Previous Page | [2] Next Page | [3] Select Location | [4] Cancel\n";
        Util::printDivider(totalWidth, '=');

        switch (Util::getChoice()) {
            case 1:
                Util::clearScreen();
                if (currentPage > 0) {
                    currentPage--;
                } else {
                    cout << "Notice: You are already on the first page.\n\n";
                }
                break;
            case 2:
                Util::clearScreen();
                if (currentPage + 1 < totalPages) {
                    currentPage++;
                } else {
                    cout << "Notice: You are already on the last page.\n\n";
                }
                break;
            case 3: {
                int selectedID = Util::getChoice("Enter Location ID to select (or 0 to cancel): ");
                if (selectedID <= 0) {
                    Util::clearScreen();
                    break;
                }

                int foundIndex = -1;
                for (size_t i = 0; i < totalLocations; ++i) {
                    if (static_cast<int>(result[i]["LocationID"]) == selectedID) {
                        foundIndex = static_cast<int>(i);
                        break;
                    }
                }

                if (foundIndex < 0) {
                    Util::clearScreen();
                    cout << "[ERROR] Location ID #" << selectedID << " does not exist. Please select from the list.\n\n";
                    Util::pause();
                    break;
                }

                if (selectedLocationName != nullptr) {
                    *selectedLocationName = result[foundIndex]["LocationName"].c_str();
                }
                if (availableSlots != nullptr) {
                    int capacity = static_cast<int>(result[foundIndex]["Capacity"]);
                    int parkedBikes = static_cast<int>(result[foundIndex]["CurrentBikes"]);
                    *availableSlots = (capacity > parkedBikes) ? (capacity - parkedBikes) : 0;
                }

                Util::clearScreen();
                return selectedID;
            }
            case 4:
                Util::clearScreen();
                return 0;
            default:
                Util::invalidChoice();
        }
    }
}

void BikeManagement::viewLocation() {
    while (true) {
        string locationName;
        int selectedID = selectLocation(&locationName, nullptr, (currentRole == 'A') ? "LOCATIONS" : "CAMPUS LOCATIONS");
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
                if (static_cast<int>(locationResult[i]["LocationID"]) == selectedID) {
                    foundIndex = static_cast<int>(i);
                    break;
                }
            }

            if (foundIndex < 0) {
                cout << "[ERROR] Location ID #" << selectedID << " no longer exists.\n\n";
                Util::pause();
                break;
            }

            locationName = locationResult[foundIndex]["LocationName"].c_str();
            int capacity = static_cast<int>(locationResult[foundIndex]["Capacity"]);
            int parkedBikes = static_cast<int>(locationResult[foundIndex]["CurrentBikes"]);
            int freeSlots = (capacity > parkedBikes) ? (capacity - parkedBikes) : 0;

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
