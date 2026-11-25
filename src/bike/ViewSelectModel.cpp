#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>
#include <iomanip>

using namespace std;

int BikeManagement::selectModel(string* modelName, 
                                const string& header,
                                int* page) {
    int localPage = 0;
    int& currentPage = (page != nullptr) ? *page : localPage;
    string title = header.empty() ? "BIKE MODELS" : header;

    while (true) {
        mysqlpp::StoreQueryResult result;
        try {
            result = Query::getAllModelsWithRates(db);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query models: " << exception.what() << "\n\n";
            Util::pause();
            return 0;
        }

        if (!result || result.empty()) {
            cout << "No bike models currently in the system.\n";
            Util::pause();
            return 0;
        }

        int selectedID = Util::paginate(result, currentPage, title, "Select Model", 4);
        if (selectedID == 0) {
            return 0;
        }
        if (selectedID > 0) {
            for (size_t i = 0; i < result.size(); ++i) {
                if (static_cast<int>(result[i][0]) == selectedID) {
                    if (modelName != nullptr) {
                        *modelName = string(result[i][1]);
                    }
                    return selectedID;
                }
            }
        }
    }
}

void BikeManagement::viewModel() {
    int currentPage = 0;
    while (true) {
        string modelName;
        int selectedID = selectModel(&modelName, "BIKE MODELS", &currentPage);
        if (selectedID <= 0) {
            break;
        }

        // Inspect and manage selected model
        bool inModelDetails = true;
        string statusMessage = "";
        while (inModelDetails) {
            mysqlpp::StoreQueryResult modelResult;
            try {
                modelResult = Query::getModelDetails(db, selectedID);
            } catch (const mysqlpp::Exception& exception) {
                cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                Util::pause();
                break;
            }

            if (!modelResult || modelResult.empty()) {
                cout << "[ERROR] Model ID #" << selectedID << " no longer exists.\n\n";
                Util::pause();
                break;
            }

            modelName = string(modelResult[0]["ModelName"]);
            double currentRate = static_cast<double>(modelResult[0]["HourlyRate"]);
            string effectiveDate = modelResult[0]["StartDate"].is_null() ? "N/A" : string(modelResult[0]["StartDate"]);

            string info = "  Model ID:       #" + to_string(selectedID) + "\n"
                        + "  Model Name:     " + modelName + "\n"
                        + "  Current Rate:   RM " + Util::formatMoney(currentRate) + " / hour\n"
                        + "  Effective Date: " + effectiveDate + "\n";
            if (!statusMessage.empty()) {
                info += "  " + statusMessage + "\n";
            }

            int action = 0;
            if (currentRole == 'A') {
                const string options[] = {
                    "Update Model Name",
                    "Update Hourly Rate",
                    "View Rate History",
                    "Delete Model",
                    "Return to Model List"
                };
                action = Util::selectMenu("Selected Model: " + modelName, options, 62, info);
            } else {
                const string options[] = {
                    "View Rate History",
                    "Return to Model List"
                };
                action = Util::selectMenu("Selected Model: " + modelName, options, 62, info);
                if (action == 1) action = 3;
                else if (action == 2) action = 5;
            }
            statusMessage = "";

            switch (action) {
                case 1: {
                    // Update Model Name (Admin Only)
                    Util::printHeader("Update Model Name", 55, '-');
                    cout << "Current Name: " << modelName << "\n\n";
                    string newName = Util::readLine("Enter new Model Name (or 0 to cancel): ");
                    if (!newName.empty() && newName != "0" && newName != modelName) {
                        try {
                            Query::updateModelName(db, selectedID, newName);
                            statusMessage = "[SUCCESS] Model name updated to '" + newName + "'!";
                        } catch (const mysqlpp::Exception& exception) {
                            Util::clearScreen();
                            cerr << "[ERROR] Update failed (name might already exist): " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    } else {
                        statusMessage = "No changes made.";
                    }
                    break;
                }
                case 2: {
                    // Update Hourly Rate (Admin Only, Effective dating)
                    Util::printHeader("Update Hourly Rate", 55, '-');
                    cout << "Current Rate: RM " << Util::formatMoney(currentRate) << " / hour\n\n";
                    double newRate = Util::getInput<double>("Enter new Hourly Rate in RM (e.g. 6.00, or 0 to cancel): ");
                    if (newRate <= 0.0 || newRate == currentRate) {
                        statusMessage = "Rate update cancelled.";
                    } else {
                        try {
                            Query::updateHourlyRate(db, selectedID, newRate);
                            statusMessage = "[SUCCESS] Hourly rate updated to RM " + Util::formatMoney(newRate) + " / hour!";
                        } catch (const mysqlpp::Exception& exception) {
                            Util::clearScreen();
                            cerr << "[ERROR] Rate update failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    }
                    break;
                }
                case 3: {
                    // View Rate History (Both Admin and Staff)
                    try {
                        mysqlpp::StoreQueryResult historyResult = Query::getRateHistory(db, selectedID);

                        Util::printHeader("Rate History: " + modelName, 65, '=');
                        cout << left << setw(9) << "Rate ID"
                             << setw(16) << "Rate (RM/hr)"
                             << setw(20) << "Start Date"
                             << setw(20) << "End Date" << "\n";
                        Util::printDivider(65, '-');

                        if (!historyResult || historyResult.empty()) {
                            cout << "No rate history found.\n";
                        } else {
                            for (size_t i = 0; i < historyResult.size(); ++i) {
                                string startDate = historyResult[i]["StartDate"].is_null() ? "N/A" : string(historyResult[i]["StartDate"]);
                                string endDate = historyResult[i]["EndDate"].is_null() ? "Active Now" : string(historyResult[i]["EndDate"]);
                                cout << left << setw(9) << historyResult[i]["RateID"]
                                     << "RM " << fixed << setprecision(2) << setw(13) << static_cast<double>(historyResult[i]["HourlyRate"])
                                     << setw(20) << startDate
                                     << setw(20) << endDate << "\n";
                            }
                            Util::printDivider(65, '-');
                        }
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] Query failed: " << exception.what() << "\n\n";
                    }
                    Util::pause();
                    break;
                }
                case 4: {
                    // Delete Model (Admin Only)
                    try {
                        long long totalBikes = Query::countBikesUsingModel(db, selectedID);
                        if (totalBikes > 0) {
                            cout << "[ERROR] Cannot delete model '" << modelName << "':\n";
                            cout << "There are currently " << totalBikes << " bike(s) registered under this model.\n";
                            cout << "Please delete or reassign those bikes before deleting this model.\n\n";
                            Util::pause();
                            break;
                        }
                    } catch (const mysqlpp::Exception& exception) {
                        cerr << "[ERROR] Check failed: " << exception.what() << "\n\n";
                        Util::pause();
                        break;
                    }

                    Util::printHeader("Delete Model: " + modelName, 55, '-');
                    cout << "WARNING: Deleting this model will also permanently remove its rate history.\n";

                    if (Util::confirm("Are you sure you want to delete '" + modelName + "' (ID #" + to_string(selectedID) + ")? (y/n): ")) {
                        try {
                            Query::deleteModel(db, selectedID);
                            Util::clearScreen();
                            cout << "[SUCCESS] Model '" << modelName << "' deleted from system.\n\n";
                            Util::pause();
                            inModelDetails = false; // model deleted, return to list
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
                    inModelDetails = false;
                    break;
            }
        }
        Util::clearScreen();
    }
}
