#include "bike/BikeManagement.h"
#include "Util.h"
#include <iostream>
#include <iomanip>
#include <algorithm>

using namespace std;
using namespace Util;

void BikeManagement::repairBike() {
    bool inRepairMenu = true;

    clearScreen();
    while (inRepairMenu) {
        // 1. Check if the current staff member has an ongoing repair
        mysqlpp::StoreQueryResult activeRes;
        try {
            mysqlpp::Query q = db.getConnection().query();
            q << "SELECT r.RepairID, r.BikeID, m.ModelName, l.LocationName, b.State, "
              << "       r.DateReported, r.Description, r.RepairCost "
              << "FROM REPAIR r "
              << "JOIN BIKE b ON r.BikeID = b.BikeID "
              << "JOIN MODEL m ON b.ModelID = m.ModelID "
              << "JOIN LOCATION l ON b.LocationID = l.LocationID "
              << "WHERE r.UserID = " << currentUserID << " AND r.DateFixed IS NULL "
              << "LIMIT 1;";
            activeRes = q.store();
        } catch (const mysqlpp::Exception& ex) {
            cerr << "[ERROR] Failed to query ongoing repair: " << ex.what() << "\n\n";
            pause();
            break;
        }

        // Branch A: Staff has an ongoing repair ticket
        if (activeRes && !activeRes.empty()) {
            int repairID = static_cast<int>(activeRes[0]["RepairID"]);
            int bikeID = static_cast<int>(activeRes[0]["BikeID"]);
            string modelName = activeRes[0]["ModelName"].c_str();
            string locName = activeRes[0]["LocationName"].c_str();
            string bikeState = activeRes[0]["State"].c_str();
            string dateRep = activeRes[0]["DateReported"].c_str();
            string desc = activeRes[0]["Description"].c_str();
            bool hasCost = !activeRes[0]["RepairCost"].is_null();
            double cost = hasCost ? static_cast<double>(activeRes[0]["RepairCost"]) : 0.0;

            printHeader("Ongoing Bike Repair", 58, '=');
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
            printDivider(58, '-');
            cout << "1. " << (hasCost ? "Update Repair Cost" : "Input Repair Cost") << "\n";
            cout << "2. Finish Repair\n";
            cout << "3. Go Back\n";
            printDivider(58, '=');

            switch (getChoice()) {
                case 1: {
                    clearScreen();
                    printHeader("Enter Repair Cost", 50, '-');
                    if (hasCost) {
                        cout << "Current Cost: RM " << fixed << setprecision(2) << cost << "\n\n";
                    }
                    cout << "Enter repair cost in RM (e.g. 15.50 or 0 for free): ";
                    double inputCost;
                    if (cin >> inputCost && inputCost >= 0.0) {
                        try {
                            mysqlpp::Query q = db.getConnection().query();
                            q << "UPDATE REPAIR SET RepairCost = " << fixed << setprecision(2) << inputCost
                              << " WHERE RepairID = " << repairID << ";";
                            q.execute();
                            clearScreen();
                            cout << "[SUCCESS] Repair cost set to RM " << fixed << setprecision(2) << inputCost << ".\n\n";
                            pause();
                        } catch (const mysqlpp::Exception& ex) {
                            cerr << "[ERROR] Failed to update cost: " << ex.what() << "\n\n";
                            pause();
                        }
                    } else {
                        cin.clear();
                        cin.ignore(numeric_limits<streamsize>::max(), '\n');
                        clearScreen();
                        cout << "[ERROR] Invalid amount entered.\n\n";
                        pause();
                    }
                    clearScreen();
                    break;
                }
                case 2: {
                    if (!hasCost) {
                        clearScreen();
                        cout << "[ERROR] You must enter the repair cost before finishing the repair!\n\n";
                        pause();
                    } else {
                        clearScreen();
                        printHeader("Finish Repair Confirmation", 55, '-');
                        cout << "Bike ID     : #" << bikeID << " (" << modelName << ")\n";
                        cout << "Location    : " << locName << "\n";
                        cout << "Repair Cost : RM " << fixed << setprecision(2) << cost << "\n";
                        printDivider(55, '-');
                        cout << "Are you sure you want to finish this repair and mark Bike #"
                             << bikeID << " as Available? (y/n): ";
                        char confirm;
                        cin >> confirm;

                        if (confirm == 'y' || confirm == 'Y') {
                            try {
                                mysqlpp::Query q = db.getConnection().query();
                                q << "UPDATE REPAIR SET DateFixed = NOW() WHERE RepairID = " << repairID << ";";
                                q.execute();

                                q.reset();
                                q << "UPDATE BIKE SET State = 'A' WHERE BikeID = " << bikeID << ";";
                                q.execute();

                                clearScreen();
                                cout << "[SUCCESS] Repair #" << repairID << " completed successfully!\n";
                                cout << "Bike #" << bikeID << " is now Available ('A') at " << locName << ".\n\n";
                                pause();
                                inRepairMenu = false;
                            } catch (const mysqlpp::Exception& ex) {
                                cerr << "[ERROR] Failed to finish repair: " << ex.what() << "\n\n";
                                pause();
                            }
                        } else {
                            clearScreen();
                            cout << "Finish repair cancelled.\n\n";
                        }
                    }
                    break;
                }
                case 3:
                    clearScreen();
                    inRepairMenu = false;
                    break;
                default:
                    invalidChoice();
            }
        } else {
            // Branch B: No ongoing repair ticket -> Select Location first
            mysqlpp::StoreQueryResult locRes;
            try {
                mysqlpp::Query q = db.getConnection().query();
                q << "SELECT LocationID, LocationName, Capacity FROM LOCATION ORDER BY LocationID ASC;";
                locRes = q.store();
            } catch (const mysqlpp::Exception& ex) {
                cerr << "[ERROR] Failed to query stations: " << ex.what() << "\n\n";
                pause();
                break;
            }

            if (!locRes || locRes.empty()) {
                cout << "[NOTICE] No campus stations found in database.\n";
                pause();
                break;
            }

            printHeader("Select Your Current Station", 60, '=');
            cout << "Campus Stations:\n";
            printDivider(60, '-');
            for (size_t i = 0; i < locRes.size(); ++i) {
                cout << "[" << locRes[i]["LocationID"] << "] "
                     << left << setw(30) << locRes[i]["LocationName"].c_str()
                     << " (Capacity: " << locRes[i]["Capacity"] << ")\n";
            }
            printDivider(60, '-');

            int stationID = getChoice("Enter your current Station ID (or 0 to cancel): ");
            if (stationID <= 0) {
                clearScreen();
                inRepairMenu = false;
            } else {
                string stationName = "";
                for (size_t i = 0; i < locRes.size(); ++i) {
                    if (static_cast<int>(locRes[i]["LocationID"]) == stationID) {
                        stationName = locRes[i]["LocationName"].c_str();
                        break;
                    }
                }

                if (stationName.empty()) {
                    clearScreen();
                    cout << "[ERROR] Invalid Station ID entered.\n\n";
                    pause();
                } else {
                    // Damaged bikes at station (linking reporter issue description)
                    size_t pageSize = 10;
                    size_t curPage = 0;
                    bool selectingBike = true;

                    clearScreen();
                    while (selectingBike) {
                        mysqlpp::StoreQueryResult bikeRes;
                        try {
                            mysqlpp::Query q = db.getConnection().query();
                            q << "SELECT b.BikeID, m.ModelName, r.RepairID, r.Description "
                              << "FROM BIKE b "
                              << "JOIN MODEL m ON b.ModelID = m.ModelID "
                              << "LEFT JOIN REPAIR r ON b.BikeID = r.BikeID AND r.DateFixed IS NULL "
                              << "WHERE b.LocationID = " << stationID << " AND b.State = 'D' "
                              << "ORDER BY b.BikeID ASC;";
                            bikeRes = q.store();
                        } catch (const mysqlpp::Exception& ex) {
                            cerr << "[ERROR] Query failed: " << ex.what() << "\n\n";
                            pause();
                            break;
                        }

                        if (!bikeRes || bikeRes.empty()) {
                            printHeader("Damaged Bikes - " + stationName, 60, '=');
                            cout << "No damaged bikes currently at " << stationName << ".\n";
                            printDivider(60, '-');
                            pause();
                            break;
                        }

                        size_t total = bikeRes.size();
                        size_t totalPages = (total + pageSize - 1) / pageSize;
                        if (curPage >= totalPages) curPage = totalPages - 1;

                        size_t startIdx = curPage * pageSize;
                        size_t endIdx = min(startIdx + pageSize, total);

                        printHeader("DAMAGED BIKES - " + stationName + " (Page " + to_string(curPage + 1) + "/" + to_string(totalPages) + ")", 75, '=');
                        cout << left << setw(9) << "Bike ID"
                             << setw(22) << "Model Name"
                             << setw(44) << "Reported Issue / Description" << "\n";
                        printDivider(75, '-');

                        for (size_t i = startIdx; i < endIdx; ++i) {
                            string issueDesc = bikeRes[i]["Description"].is_null() ? "Awaiting inspection" : bikeRes[i]["Description"].c_str();
                            if (issueDesc.length() > 41) issueDesc = issueDesc.substr(0, 38) + "...";

                            cout << left << setw(9) << bikeRes[i]["BikeID"]
                                 << setw(22) << bikeRes[i]["ModelName"].c_str()
                                 << setw(44) << issueDesc << "\n";
                        }
                        printDivider(75, '-');
                        cout << "[1] Previous Page | [2] Next Page | [3] Start Repair on Bike | [4] Back\n";
                        printDivider(75, '=');

                        switch (getChoice()) {
                            case 1:
                                clearScreen();
                                if (curPage > 0) curPage--;
                                else { cout << "Notice: You are on the first page.\n\n"; }
                                break;
                            case 2:
                                clearScreen();
                                if (curPage + 1 < totalPages) curPage++;
                                else { cout << "Notice: You are on the last page.\n\n"; }
                                break;
                            case 3: {
                                int bID = getChoice("Enter Damaged Bike ID to repair (or 0 to cancel): ");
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

                                        if (confirm == 'y' || confirm == 'Y') {
                                            try {
                                                mysqlpp::Query q = db.getConnection().query();
                                                if (existingRepairID > 0) {
                                                    // Assign logged-in staff as technician to existing reported ticket
                                                    q << "UPDATE REPAIR SET UserID = " << currentUserID
                                                      << " WHERE RepairID = " << existingRepairID << ";";
                                                    q.execute();
                                                } else {
                                                    // No existing ticket found; prompt staff for reported issue
                                                    cout << "Enter reported issue (what went wrong): ";
                                                    cin.ignore(numeric_limits<streamsize>::max(), '\n');
                                                    string desc;
                                                    getline(cin, desc);
                                                    if (desc.empty()) desc = "Damaged bike undergoing maintenance.";

                                                    q << "INSERT INTO REPAIR (UserID, BikeID, Description, DateReported) "
                                                      << "VALUES (" << currentUserID << ", " << bID << ", "
                                                      << mysqlpp::quote << desc << ", NOW());";
                                                    q.execute();
                                                }

                                                q.reset();
                                                q << "UPDATE BIKE SET State = 'R' WHERE BikeID = " << bID << ";";
                                                q.execute();

                                                clearScreen();
                                                cout << "[SUCCESS] Repair started for Bike #" << bID << "!\n";
                                                cout << "Bike state updated to Under Repair ('R').\n\n";
                                                pause();

                                                selectingBike = false;
                                                // Outer loop will now display the Ongoing Repair ticket!
                                            } catch (const mysqlpp::Exception& ex) {
                                                cerr << "[ERROR] Failed to start repair: " << ex.what() << "\n\n";
                                                pause();
                                            }
                                        } else {
                                            clearScreen();
                                            cout << "Repair start cancelled.\n\n";
                                        }
                                    } else {
                                        clearScreen();
                                        cout << "[ERROR] Bike #" << bID << " is not in the damaged list at this station.\n\n";
                                        pause();
                                    }
                                } else {
                                    clearScreen();
                                }
                                break;
                            }
                            case 4:
                                clearScreen();
                                selectingBike = false;
                                break;
                            default:
                                invalidChoice();
                        }
                    }
                    clearScreen();
                }
            }
        }
    }
}
