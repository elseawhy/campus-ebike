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
                string damagedTitle = "DAMAGED BIKES - " + stationName;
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

                    int selectedBikeID = Util::paginate(bikeResult, currentPage, damagedTitle, "Start Repair on Bike", "Enter Damaged Bike ID to repair (or 0 to cancel): ", 3);
                    if (selectedBikeID == 0) {
                        selectingBike = false;
                        break;
                    }
                    if (selectedBikeID > 0) {
                        string selectedModel = "";
                    int existingRepairID = -1;
                    string existingDescription = "";

                    for (size_t i = 0; i < bikeResult.size(); ++i) {
                        if (static_cast<int>(bikeResult[i][0]) == selectedBikeID) {
                            selectedModel = bikeResult[i][1].c_str();
                            existingDescription = bikeResult[i][2].c_str();
                            existingRepairID = static_cast<int>(bikeResult[i]["RawRepairID"]);
                            break;
                        }
                    }

                    if (!existingDescription.empty() && existingDescription != "Awaiting inspection") {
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
                }
                Util::clearScreen();
            }
        }
        }
    }
}
