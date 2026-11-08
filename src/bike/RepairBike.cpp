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
        mysqlpp::StoreQueryResult activeRepairResult;
        try {
            activeRepairResult = Query::getActiveRepairForStaff(db, currentUserID);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query ongoing repair: " << exception.what() << "\n\n";
            Util::pause();
            break;
        }

        // Branch A: Staff has an ongoing repair ticket
        if (activeRepairResult && !activeRepairResult.empty()) {
            int repairID = static_cast<int>(activeRepairResult[0]["RepairID"]);
            int bikeID = static_cast<int>(activeRepairResult[0]["BikeID"]);
            string modelName = activeRepairResult[0]["ModelName"].c_str();
            string locationName = activeRepairResult[0]["LocationName"].c_str();
            char bikeState = activeRepairResult[0]["State"].c_str()[0];
            string dateReported = activeRepairResult[0]["DateReported"].c_str();
            string issueDescription = activeRepairResult[0]["Description"].c_str();
            bool hasRepairCost = !activeRepairResult[0]["RepairCost"].is_null();
            double repairCost = hasRepairCost ? static_cast<double>(activeRepairResult[0]["RepairCost"]) : 0.0;

            Util::printHeader("Ongoing Bike Repair", 58, '=');
            cout << "Repair ID        : #" << repairID << "\n";
            cout << "Bike ID          : #" << bikeID << " (" << modelName << ")\n";
            cout << "Location         : " << locationName << "\n";
            cout << "Bike State       : " << getStateDisplayName(bikeState) << "\n";
            cout << "Date Reported    : " << dateReported << "\n";
            cout << "Issue Description: " << issueDescription << "\n";
            cout << "Repair Cost      : ";
            if (hasRepairCost) {
                cout << "RM " << fixed << setprecision(2) << repairCost << "\n";
            } else {
                cout << "Not entered yet\n";
            }
            Util::printDivider(58, '-');
            cout << "1. " << (hasRepairCost ? "Update Repair Cost" : "Input Repair Cost") << "\n";
            cout << "2. Finish Repair\n";
            cout << "3. Go Back\n";
            Util::printDivider(58, '=');

            switch (Util::getChoice()) {
                case 1: {
                    Util::clearScreen();
                    Util::printHeader("Enter Repair Cost", 50, '-');
                    if (hasRepairCost) {
                        cout << "Current Cost: RM " << fixed << setprecision(2) << repairCost << "\n\n";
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
                    if (!hasRepairCost) {
                        Util::clearScreen();
                        cout << "[ERROR] You must enter the repair cost before finishing the repair!\n\n";
                        Util::pause();
                    } else {
                        Util::clearScreen();
                        Util::printHeader("Finish Repair Confirmation", 55, '-');
                        cout << "Bike ID     : #" << bikeID << " (" << modelName << ")\n";
                        cout << "Location    : " << locationName << "\n";
                        cout << "Repair Cost : RM " << fixed << setprecision(2) << repairCost << "\n";
                        Util::printDivider(55, '-');

                        string confirmation = Util::readLine("Are you sure you want to finish this repair and mark Bike #"
                                                             + to_string(bikeID) + " as Available? (y/n): ");

                        if (!confirmation.empty() && (confirmation[0] == 'y' || confirmation[0] == 'Y')) {
                            try {
                                Query::completeRepair(db, repairID, bikeID);

                                Util::clearScreen();
                                cout << "[SUCCESS] Repair #" << repairID << " completed successfully!\n";
                                cout << "Bike #" << bikeID << " is now Available ('A') at " << locationName << ".\n\n";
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
            string stationName;
            int stationID = selectLocation(&stationName, nullptr, "Select Station with Damaged Bikes");
            if (stationID <= 0) {
                inRepairMenu = false;
            } else {
                // Damaged bikes at station (linking reporter issue description)
                size_t currentPage = 0;
                bool selectingBike = true;

                Util::clearScreen();
                while (selectingBike) {
                    mysqlpp::StoreQueryResult bikeResult;
                    try {
                        bikeResult = Query::getDamagedBikesByStation(db, stationID);
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                        Util::pause();
                        break;
                    }

                    if (!bikeResult || bikeResult.empty()) {
                        Util::printHeader("Damaged Bikes - " + stationName, 60, '=');
                        cout << "No damaged bikes currently at " << stationName << ".\n";
                        Util::printDivider(60, '-');
                        Util::pause();
                        break;
                    }

                    size_t totalBikes = bikeResult.size();
                    size_t totalPages = (totalBikes + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;
                    if (currentPage >= totalPages) currentPage = totalPages - 1;

                    size_t startIndex = currentPage * Util::PAGE_SIZE;
                    size_t endIndex = (startIndex + Util::PAGE_SIZE < totalBikes) ? (startIndex + Util::PAGE_SIZE) : totalBikes;

                    Util::printHeader("DAMAGED BIKES - " + stationName + " (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")", 75, '=');
                    cout << left << setw(9) << "Bike ID"
                         << setw(22) << "Model Name"
                         << setw(44) << "Reported Issue / Description" << "\n";
                    Util::printDivider(75, '-');

                    for (size_t i = startIndex; i < endIndex; ++i) {
                        string issueDescription = bikeResult[i]["Description"].is_null() ? "Awaiting inspection" : string(bikeResult[i]["Description"]);
                        if (issueDescription.length() > 41) issueDescription = issueDescription.substr(0, 38) + "...";

                        cout << left << setw(9) << bikeResult[i]["BikeID"]
                             << setw(22) << bikeResult[i]["ModelName"]
                             << setw(44) << issueDescription << "\n";
                    }
                    Util::printDivider(75, '-');
                    cout << "[1] Previous Page | [2] Next Page | [3] Start Repair on Bike | [4] Back\n";
                    Util::printDivider(75, '=');

                    switch (Util::getChoice()) {
                        case 1:
                            Util::clearScreen();
                            if (currentPage > 0) currentPage--;
                            else { cout << "Notice: You are on the first page.\n\n"; }
                            break;
                        case 2:
                            Util::clearScreen();
                            if (currentPage + 1 < totalPages) currentPage++;
                            else { cout << "Notice: You are on the last page.\n\n"; }
                            break;
                        case 3: {
                            int selectedBikeID = Util::getChoice("Enter Damaged Bike ID to repair (or 0 to cancel): ");
                            if (selectedBikeID > 0) {
                                bool exists = false;
                                string selectedModel = "";
                                int existingRepairID = -1;
                                string existingDescription = "";

                                for (size_t i = 0; i < bikeResult.size(); ++i) {
                                    if (static_cast<int>(bikeResult[i]["BikeID"]) == selectedBikeID) {
                                        exists = true;
                                        selectedModel = bikeResult[i]["ModelName"].c_str();
                                        if (!bikeResult[i]["RepairID"].is_null()) {
                                            existingRepairID = static_cast<int>(bikeResult[i]["RepairID"]);
                                            existingDescription = bikeResult[i]["Description"].c_str();
                                        }
                                        break;
                                    }
                                }

                                if (exists) {
                                    if (!existingDescription.empty()) {
                                        cout << "Reported Issue: " << existingDescription << "\n";
                                    }

                                    string confirmation = Util::readLine("Are you sure you want to start repairing Bike #"
                                                                         + to_string(selectedBikeID) + " (" + selectedModel + ")? (y/n): ");

                                    if (!confirmation.empty() && (confirmation[0] == 'y' || confirmation[0] == 'Y')) {
                                        try {
                                            if (existingRepairID > 0) {
                                                Query::assignExistingRepair(db, existingRepairID, currentUserID, selectedBikeID);
                                            } else {
                                                // No existing ticket found; prompt staff for reported issue
                                                string reportedIssue = Util::readLine("Enter reported issue (what went wrong): ");
                                                Query::createNewRepair(db, currentUserID, selectedBikeID, reportedIssue);
                                            }

                                            Util::clearScreen();
                                            cout << "[SUCCESS] Repair started for Bike #" << selectedBikeID << "!\n";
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
                                    cout << "[ERROR] Bike #" << selectedBikeID << " is not in the damaged list at this station.\n\n";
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
