#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>

using namespace std;


void BikeManagement::repairBike() {
    bool inRepairMenu = true;

    Util::clearScreen();
    while (inRepairMenu) {
        // 1. Check if the current staff member has an ongoing repair
        mysqlpp::StoreQueryResult activeRes;
        try {
            activeRes = Query::getActiveRepairForStaff(db, currentUserID);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query ongoing repair: " << exception.what() << "\n\n";
            Util::pause();
            break;
        }

        // Branch A: Staff has an ongoing repair ticket
        if (activeRes && !activeRes.empty()) {
            int repairID = static_cast<int>(activeRes[0]["RepairID"]);
            int bikeID = static_cast<int>(activeRes[0]["BikeID"]);
            string modelName = activeRes[0]["ModelName"].c_str();
            string locName = activeRes[0]["LocationName"].c_str();
            char bikeState = activeRes[0]["State"].c_str()[0];
            string dateRep = activeRes[0]["DateReported"].c_str();
            string desc = activeRes[0]["Description"].c_str();
            bool hasCost = !activeRes[0]["RepairCost"].is_null();
            double cost = hasCost ? static_cast<double>(activeRes[0]["RepairCost"]) : 0.0;

            Util::printHeader("Ongoing Bike Repair", 58, '=');
            cout << "Repair ID        : #" << repairID << "\n";
            cout << "Bike ID          : #" << bikeID << " (" << modelName << ")\n";
            cout << "Location         : " << locName << "\n";
            cout << "Bike State       : " << getStateDisplayName(bikeState) << "\n";
            cout << "Date Reported    : " << dateRep << "\n";
            cout << "Issue Description: " << desc << "\n";
            cout << "Repair Cost      : ";
            if (hasCost) {
                cout << "RM " << fixed << setprecision(2) << cost << "\n";
            } else {
                cout << "Not entered yet\n";
            }
            Util::printDivider(58, '-');
            cout << "1. " << (hasCost ? "Update Repair Cost" : "Input Repair Cost") << "\n";
            cout << "2. Finish Repair\n";
            cout << "3. Go Back\n";
            Util::printDivider(58, '=');

            switch (Util::getChoice()) {
                case 1: {
                    Util::clearScreen();
                    Util::printHeader("Enter Repair Cost", 50, '-');
                    if (hasCost) {
                        cout << "Current Cost: RM " << fixed << setprecision(2) << cost << "\n\n";
                    }
                    cout << "Enter repair cost in RM (e.g. 15.50 or 0 for free): ";
                    double inputCost;
                    if (cin >> inputCost && inputCost >= 0.0) {
                        cin.ignore(numeric_limits<streamsize>::max(), '\n');
                        try {
                            Query::updateRepairCost(db, repairID, inputCost);
                            Util::clearScreen();
                            cout << "[SUCCESS] Repair cost set to RM " << fixed << setprecision(2) << inputCost << ".\n\n";
                            Util::pause();
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Failed to update cost: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    } else {
                        cin.clear();
                        cin.ignore(numeric_limits<streamsize>::max(), '\n');
                        Util::clearScreen();
                        cout << "[ERROR] Invalid amount entered.\n\n";
                        Util::pause();
                    }
                    Util::clearScreen();
                    break;
                }
                case 2: {
                    if (!hasCost) {
                        Util::clearScreen();
                        cout << "[ERROR] You must enter the repair cost before finishing the repair!\n\n";
                        Util::pause();
                    } else {
                        Util::clearScreen();
                        Util::printHeader("Finish Repair Confirmation", 55, '-');
                        cout << "Bike ID     : #" << bikeID << " (" << modelName << ")\n";
                        cout << "Location    : " << locName << "\n";
                        cout << "Repair Cost : RM " << fixed << setprecision(2) << cost << "\n";
                        Util::printDivider(55, '-');
                        cout << "Are you sure you want to finish this repair and mark Bike #"
                             << bikeID << " as Available? (y/n): ";
                        char confirm;
                        cin >> confirm;
                        cin.ignore(numeric_limits<streamsize>::max(), '\n');

                        if (confirm == 'y' || confirm == 'Y') {
                            try {
                                Query::completeRepair(db, repairID, bikeID);

                                Util::clearScreen();
                                cout << "[SUCCESS] Repair #" << repairID << " completed successfully!\n";
                                cout << "Bike #" << bikeID << " is now Available ('A') at " << locName << ".\n\n";
                                Util::pause();
                                inRepairMenu = false;
                            } catch (const mysqlpp::Exception& exception) {
                                cerr << "[ERROR] Failed to finish repair: " << exception.what() << "\n\n";
                                Util::pause();
                            }
                        } else {
                            Util::clearScreen();
                            cout << "Finish repair cancelled.\n\n";
                        }
                    }
                    break;
                }
                case 3:
                    Util::clearScreen();
                    inRepairMenu = false;
                    break;
                default:
                    Util::invalidChoice();
            }
        } else {
            // Branch B: No ongoing repair ticket -> Select Location first
            mysqlpp::StoreQueryResult locRes;
            try {
                locRes = Query::getAllStations(db);
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Failed to query stations: " << exception.what() << "\n\n";
                Util::pause();
                break;
            }

            if (!locRes || locRes.empty()) {
                cout << "[NOTICE] No campus stations found in database.\n";
                Util::pause();
                break;
            }

            size_t locationCurrentPage = 0;
            size_t locationTotal = locRes.size();
            size_t locationTotalPages = (locationTotal + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;

            int stationID = -1;
            string stationName = "";

            while (stationID < 0) {
                Util::clearScreen();
                string header = "Select Your Current Station";
                if (locationTotalPages > 1) {
                    header += " (Page " + to_string(locationCurrentPage + 1) + "/" + to_string(locationTotalPages) + ")";
                }
                Util::printHeader(header, 60, '=');
                cout << "Campus Stations:\n";
                Util::printDivider(60, '-');

                size_t startIndex = locationCurrentPage * Util::PAGE_SIZE;
                size_t endIndex = (startIndex + Util::PAGE_SIZE < locationTotal) ? (startIndex + Util::PAGE_SIZE) : locationTotal;

                for (size_t i = startIndex; i < endIndex; ++i) {
                    cout << "[" << locRes[i]["LocationID"] << "] "
                         << left << setw(30) << locRes[i]["LocationName"]
                         << " (Capacity: " << locRes[i]["Capacity"] << ")\n";
                }
                Util::printDivider(60, '-');
                cout << "[1] Previous Page | [2] Next Page | [3] Select Station | [4] Cancel\n";
                Util::printDivider(60, '=');

                switch (Util::getChoice()) {
                    case 1:
                        Util::clearScreen();
                        if (locationCurrentPage > 0) {
                            locationCurrentPage--;
                        } else {
                            cout << "Notice: You are already on the first page.\n\n";
                        }
                        break;
                    case 2:
                        Util::clearScreen();
                        if (locationCurrentPage + 1 < locationTotalPages) {
                            locationCurrentPage++;
                        } else {
                            cout << "Notice: You are already on the last page.\n\n";
                        }
                        break;
                    case 3: {
                        int selectedID = Util::getChoice("Enter Station ID to select (or 0 to cancel): ");
                        if (selectedID <= 0) {
                            Util::clearScreen();
                            break;
                        }
                        bool found = false;
                        for (size_t i = 0; i < locationTotal; ++i) {
                            if (static_cast<int>(locRes[i]["LocationID"]) == selectedID) {
                                found = true;
                                stationID = selectedID;
                                stationName = locRes[i]["LocationName"].c_str();
                                break;
                            }
                        }
                        if (!found) {
                            Util::clearScreen();
                            cout << "[ERROR] Invalid Station ID. Please select an ID from the list.\n\n";
                            Util::pause();
                        }
                        break;
                    }
                    case 4:
                        Util::clearScreen();
                        stationID = 0;
                        inRepairMenu = false;
                        break;
                    default:
                        Util::invalidChoice();
                }
            }

            if (stationID <= 0) {
                inRepairMenu = false;
            } else {
                    // Damaged bikes at station (linking reporter issue description)
                    size_t curPage = 0;
                    bool selectingBike = true;

                    Util::clearScreen();
                    while (selectingBike) {
                        mysqlpp::StoreQueryResult bikeRes;
                        try {
                            bikeRes = Query::getDamagedBikesByStation(db, stationID);
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                            Util::pause();
                            break;
                        }

                        if (!bikeRes || bikeRes.empty()) {
                            Util::printHeader("Damaged Bikes - " + stationName, 60, '=');
                            cout << "No damaged bikes currently at " << stationName << ".\n";
                            Util::printDivider(60, '-');
                            Util::pause();
                            break;
                        }

                        size_t total = bikeRes.size();
                        size_t totalPages = (total + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;
                        if (curPage >= totalPages) curPage = totalPages - 1;

                        size_t startIdx = curPage * Util::PAGE_SIZE;
                        size_t endIdx = (startIdx + Util::PAGE_SIZE < total) ? (startIdx + Util::PAGE_SIZE) : total;

                        Util::printHeader("DAMAGED BIKES - " + stationName + " (Page " + to_string(curPage + 1) + "/" + to_string(totalPages) + ")", 75, '=');
                        cout << left << setw(9) << "Bike ID"
                             << setw(22) << "Model Name"
                             << setw(44) << "Reported Issue / Description" << "\n";
                        Util::printDivider(75, '-');

                        for (size_t i = startIdx; i < endIdx; ++i) {
                            string issueDesc = bikeRes[i]["Description"].is_null() ? "Awaiting inspection" : string(bikeRes[i]["Description"]);
                            if (issueDesc.length() > 41) issueDesc = issueDesc.substr(0, 38) + "...";

                            cout << left << setw(9) << bikeRes[i]["BikeID"]
                                 << setw(22) << bikeRes[i]["ModelName"]
                                 << setw(44) << issueDesc << "\n";
                        }
                        Util::printDivider(75, '-');
                        cout << "[1] Previous Page | [2] Next Page | [3] Start Repair on Bike | [4] Back\n";
                        Util::printDivider(75, '=');

                        switch (Util::getChoice()) {
                            case 1:
                                Util::clearScreen();
                                if (curPage > 0) curPage--;
                                else { cout << "Notice: You are on the first page.\n\n"; }
                                break;
                            case 2:
                                Util::clearScreen();
                                if (curPage + 1 < totalPages) curPage++;
                                else { cout << "Notice: You are on the last page.\n\n"; }
                                break;
                            case 3: {
                                int bID = Util::getChoice("Enter Damaged Bike ID to repair (or 0 to cancel): ");
                                if (bID > 0) {
                                    bool exists = false;
                                    string selectedModel = "";
                                    int existingRepairID = -1;
                                    string existingDesc = "";

                                    for (size_t i = 0; i < bikeRes.size(); ++i) {
                                        if (static_cast<int>(bikeRes[i]["BikeID"]) == bID) {
                                            exists = true;
                                            selectedModel = bikeRes[i]["ModelName"].c_str();
                                            if (!bikeRes[i]["RepairID"].is_null()) {
                                                existingRepairID = static_cast<int>(bikeRes[i]["RepairID"]);
                                                existingDesc = bikeRes[i]["Description"].c_str();
                                            }
                                            break;
                                        }
                                    }

                                    if (exists) {
                                        if (!existingDesc.empty()) {
                                            cout << "Reported Issue: " << existingDesc << "\n";
                                        }
                                        cout << "Are you sure you want to start repairing Bike #" << bID
                                             << " (" << selectedModel << ")? (y/n): ";
                                        char confirm;
                                        cin >> confirm;
                                        cin.ignore(numeric_limits<streamsize>::max(), '\n');

                                        if (confirm == 'y' || confirm == 'Y') {
                                            try {
                                                if (existingRepairID > 0) {
                                                    Query::assignExistingRepair(db, existingRepairID, currentUserID, bID);
                                                } else {
                                                    // No existing ticket found; prompt staff for reported issue
                                                    cout << "Enter reported issue (what went wrong): ";
                                                    string desc;
                                                    getline(cin, desc);
                                                    Query::createNewRepair(db, currentUserID, bID, desc);
                                                }

                                                Util::clearScreen();
                                                cout << "[SUCCESS] Repair started for Bike #" << bID << "!\n";
                                                cout << "Bike state updated to Under Repair ('R').\n\n";
                                                Util::pause();

                                                selectingBike = false;
                                                // Outer loop will now display the Ongoing Repair ticket!
                                            } catch (const mysqlpp::Exception& exception) {
                                                cerr << "[ERROR] Failed to start repair: " << exception.what() << "\n\n";
                                                Util::pause();
                                            }
                                        } else {
                                            Util::clearScreen();
                                            cout << "Repair start cancelled.\n\n";
                                        }
                                    } else {
                                        Util::clearScreen();
                                        cout << "[ERROR] Bike #" << bID << " is not in the damaged list at this station.\n\n";
                                        Util::pause();
                                    }
                                } else {
                                    Util::clearScreen();
                                }
                                break;
                            }
                            case 4:
                                Util::clearScreen();
                                selectingBike = false;
                                break;
                            default:
                                Util::invalidChoice();
                        }
                    }
                    Util::clearScreen();
                }
            }
        }
    }
