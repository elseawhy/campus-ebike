#include "bike/BikeManagement.h"
#include "Util.h"
#include <iostream>
#include <iomanip>
#include <algorithm>

using namespace std;
using namespace Util;

void BikeManagement::viewModel() {
    size_t pageSize = 10;
    size_t currentPage = 0;
    bool running = true;

    clearScreen();
    while (running) {
        mysqlpp::StoreQueryResult result;

        try {
            mysqlpp::Query query = db.getConnection().query();
            query << "SELECT m.ModelID, m.ModelName, "
                  << "       COALESCE(r.HourlyRate, 0.00) AS HourlyRate, "
                  << "       r.StartDate "
                  << "FROM MODEL m "
                  << "LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL "
                  << "ORDER BY m.ModelID ASC;";
            result = query.store();
        } catch (const mysqlpp::Exception& ex) {
            cerr << "[ERROR] Failed to query models: " << ex.what() << "\n\n";
            pause();
            break;
        }

        if (!result || result.empty()) {
            printDivider(60, '-');
            cout << "No bike models currently in the system.\n";
            printDivider(60, '-');
            pause();
            break;
        }

        size_t totalModels = result.size();
        size_t totalPages = (totalModels + pageSize - 1) / pageSize;
        if (currentPage >= totalPages) currentPage = totalPages - 1;

        size_t startIndex = currentPage * pageSize;
        size_t endIndex = min(startIndex + pageSize, totalModels);

        printHeader("BIKE MODELS (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")", 70, '=');
        cout << left << setw(10) << "Model ID"
             << setw(30) << "Model Name"
             << setw(16) << "Rate (RM/hr)"
             << setw(14) << "Effective" << "\n";
        printDivider(70, '-');

        for (size_t i = startIndex; i < endIndex; ++i) {
            string startDate = result[i]["StartDate"].is_null() ? "N/A" : result[i]["StartDate"].c_str();
            if (startDate.length() >= 10) startDate = startDate.substr(0, 10);

            cout << left << setw(10) << result[i]["ModelID"]
                 << setw(30) << result[i]["ModelName"].c_str()
                 << "RM " << fixed << setprecision(2) << setw(13) << static_cast<double>(result[i]["HourlyRate"])
                 << setw(14) << startDate << "\n";
        }
        printDivider(70, '-');
        cout << "[1] Previous Page | [2] Next Page | [3] Select Model | [4] Go Back\n";
        printDivider(70, '=');

        switch (getChoice()) {
            case 1:
                clearScreen();
                if (currentPage > 0) {
                    currentPage--;
                } else {
                    cout << "Notice: You are already on the first page.\n\n";
                }
                break;
            case 2:
                clearScreen();
                if (currentPage + 1 < totalPages) {
                    currentPage++;
                } else {
                    cout << "Notice: You are already on the last page.\n\n";
                }
                break;
            case 3: {
                int selectedID = getChoice("Enter Model ID to select (or 0 to cancel): ");
                if (selectedID <= 0) {
                    clearScreen();
                    break;
                }

                // Inspect and manage selected model
                clearScreen();
                bool modelSelected = true;
                while (modelSelected) {
                    mysqlpp::StoreQueryResult modelRes;
                    try {
                        mysqlpp::Query q = db.getConnection().query();
                        q << "SELECT m.ModelID, m.ModelName, "
                          << "       COALESCE(r.HourlyRate, 0.00) AS HourlyRate, "
                          << "       r.StartDate "
                          << "FROM MODEL m "
                          << "LEFT JOIN RATE_HISTORY r ON m.ModelID = r.ModelID AND r.EndDate IS NULL "
                          << "WHERE m.ModelID = " << selectedID << ";";
                        modelRes = q.store();
                    } catch (const mysqlpp::Exception& ex) {
                        cerr << "[ERROR] Query failed: " << ex.what() << "\n\n";
                        pause();
                        break;
                    }

                    if (!modelRes || modelRes.empty()) {
                        cout << "[ERROR] Model ID #" << selectedID << " does not exist.\n\n";
                        pause();
                        break;
                    }

                    string mName = modelRes[0]["ModelName"].c_str();
                    double curRate = static_cast<double>(modelRes[0]["HourlyRate"]);
                    string effDate = modelRes[0]["StartDate"].is_null() ? "N/A" : modelRes[0]["StartDate"].c_str();

                    printHeader("Selected Model: " + mName, 55, '=');
                    cout << "Model ID:       #" << selectedID << "\n";
                    cout << "Model Name:     " << mName << "\n";
                    cout << "Current Rate:   RM " << fixed << setprecision(2) << curRate << " / hour\n";
                    cout << "Effective Date: " << effDate << "\n";
                    printDivider(55, '-');
                    cout << "1. Update Model Name\n";
                    cout << "2. Update Hourly Rate\n";
                    cout << "3. View Rate History\n";
                    if (currentRole == "A") {
                        cout << "4. Delete Model\n";
                        cout << "5. Return to Model List\n";
                    } else {
                        cout << "4. Return to Model List\n";
                    }
                    printDivider(55, '=');

                    int modChoice = getChoice();
                    if (modChoice == 1) {
                        // Update Model Name
                        clearScreen();
                        cout << "Current Name: " << mName << "\n";
                        cout << "Enter new Model Name (or 0 to cancel): ";
                        cin.ignore(numeric_limits<streamsize>::max(), '\n');
                        string newName;
                        getline(cin, newName);

                        if (!newName.empty() && newName != "0") {
                            try {
                                mysqlpp::Query q = db.getConnection().query();
                                q << "UPDATE MODEL SET ModelName = " << mysqlpp::quote << newName
                                  << " WHERE ModelID = " << selectedID << ";";
                                q.execute();
                                clearScreen();
                                cout << "[SUCCESS] Model name updated to '" << newName << "'!\n\n";
                            } catch (const mysqlpp::Exception& ex) {
                                cerr << "[ERROR] Update failed (name might already exist): " << ex.what() << "\n\n";
                                pause();
                            }
                        } else {
                            clearScreen();
                        }
                    } else if (modChoice == 2) {
                        // Update Hourly Rate (Effective dating)
                        clearScreen();
                        cout << "Current Rate: RM " << fixed << setprecision(2) << curRate << " / hour\n";
                        cout << "Enter new Hourly Rate in RM (e.g. 6.00, or 0 to cancel): ";
                        double newRate;
                        if (cin >> newRate && newRate > 0.0) {
                            try {
                                mysqlpp::Query q = db.getConnection().query();
                                // End current active rate
                                q << "UPDATE RATE_HISTORY SET EndDate = NOW() "
                                  << "WHERE ModelID = " << selectedID << " AND EndDate IS NULL;";
                                q.execute();

                                // Insert new rate starting NOW()
                                q.reset();
                                q << "INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) "
                                  << "VALUES (" << selectedID << ", " << fixed << setprecision(2) << newRate
                                  << ", NOW(), NULL);";
                                q.execute();

                                clearScreen();
                                cout << "[SUCCESS] Hourly rate for '" << mName << "' updated to RM "
                                     << fixed << setprecision(2) << newRate << " / hour!\n\n";
                            } catch (const mysqlpp::Exception& ex) {
                                cerr << "[ERROR] Rate update failed: " << ex.what() << "\n\n";
                                pause();
                            }
                        } else {
                            cin.clear();
                            cin.ignore(numeric_limits<streamsize>::max(), '\n');
                            clearScreen();
                            cout << "Rate update cancelled.\n\n";
                        }
                    } else if (modChoice == 3) {
                        // View Rate History
                        clearScreen();
                        try {
                            mysqlpp::Query q = db.getConnection().query();
                            q << "SELECT RateID, HourlyRate, StartDate, EndDate "
                              << "FROM RATE_HISTORY WHERE ModelID = " << selectedID << " "
                              << "ORDER BY StartDate DESC;";
                            mysqlpp::StoreQueryResult histRes = q.store();

                            printHeader("Rate History: " + mName, 65, '=');
                            cout << left << setw(9) << "Rate ID"
                                 << setw(16) << "Rate (RM/hr)"
                                 << setw(20) << "Start Date"
                                 << setw(20) << "End Date" << "\n";
                            printDivider(65, '-');

                            if (!histRes || histRes.empty()) {
                                cout << "No rate history found.\n";
                            } else {
                                for (size_t i = 0; i < histRes.size(); ++i) {
                                    string sDate = histRes[i]["StartDate"].is_null() ? "N/A" : histRes[i]["StartDate"].c_str();
                                    string eDate = histRes[i]["EndDate"].is_null() ? "Active Now" : histRes[i]["EndDate"].c_str();
                                    cout << left << setw(9) << histRes[i]["RateID"]
                                         << "RM " << fixed << setprecision(2) << setw(13) << static_cast<double>(histRes[i]["HourlyRate"])
                                         << setw(20) << sDate
                                         << setw(20) << eDate << "\n";
                                }
                                printDivider(65, '-');
                            }
                        } catch (const mysqlpp::Exception& ex) {
                            cerr << "[ERROR] Query failed: " << ex.what() << "\n\n";
                        }
                        pause();
                    } else if (currentRole == "A" && modChoice == 4) {
                        // Delete Model (Admin Only)
                        clearScreen();
                        try {
                            mysqlpp::Query q = db.getConnection().query();
                            q << "SELECT COUNT(*) AS total FROM BIKE WHERE ModelID = " << selectedID << ";";
                            mysqlpp::StoreQueryResult chk = q.store();
                            if (chk && !chk.empty() && static_cast<long long>(chk[0]["total"]) > 0) {
                                cout << "[ERROR] Cannot delete model '" << mName << "':\n";
                                cout << "There are currently " << static_cast<long long>(chk[0]["total"]) << " bike(s) registered under this model.\n";
                                cout << "Please delete or reassign those bikes before deleting this model.\n\n";
                                pause();
                                continue;
                            }
                        } catch (const mysqlpp::Exception& ex) {
                            cerr << "[ERROR] Check failed: " << ex.what() << "\n\n";
                            pause();
                            continue;
                        }

                        printHeader("Delete Model: " + mName, 55, '-');
                        cout << "WARNING: Deleting this model will also permanently remove its rate history.\n";
                        cout << "Are you sure you want to delete '" << mName << "' (ID #" << selectedID << ")? (y/n): ";
                        char confirm;
                        cin >> confirm;

                        if (confirm == 'y' || confirm == 'Y') {
                            try {
                                mysqlpp::Query q = db.getConnection().query();
                                q << "DELETE FROM MODEL WHERE ModelID = " << selectedID << ";";
                                q.execute();
                                clearScreen();
                                cout << "[SUCCESS] Model '" << mName << "' deleted from system.\n\n";
                                pause();
                                modelSelected = false; // model deleted, return to list
                            } catch (const mysqlpp::Exception& ex) {
                                cerr << "[ERROR] Delete failed: " << ex.what() << "\n\n";
                                pause();
                            }
                        } else {
                            clearScreen();
                            cout << "Deletion cancelled.\n\n";
                        }
                    } else if ((currentRole == "A" && modChoice == 5) || (currentRole != "A" && modChoice == 4)) {
                        clearScreen();
                        modelSelected = false;
                    } else {
                        invalidChoice();
                    }
                }
                clearScreen();
                break;
            }
            case 4:
                clearScreen();
                running = false;
                break;
            default:
                invalidChoice();
        }
    }
}
