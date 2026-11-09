#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>
#include <limits>

using namespace std;

int BikeManagement::selectModel(string* selectedModelName, 
                                double* hourlyRate, 
                                const string& customHeader,
                                size_t* pageTracker) {
    size_t localPage = 0;
    size_t& currentPage = (pageTracker != nullptr) ? *pageTracker : localPage;
    string title = customHeader.empty() ? "BIKE MODELS" : customHeader;

    Util::clearScreen();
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

        int selectedID = Util::paginate(result, currentPage, title, "Select Model", "Enter Model ID to select (or 0 to cancel): ", 4);
        if (selectedID == 0) {
            return 0;
        }
        if (selectedID > 0) {
            for (size_t i = 0; i < result.size(); ++i) {
                if (static_cast<int>(result[i][0]) == selectedID) {
                    if (selectedModelName != nullptr) {
                        *selectedModelName = result[i][1].c_str();
                    }
                    if (hourlyRate != nullptr) {
                        *hourlyRate = static_cast<double>(result[i]["RawHourlyRate"]);
                    }
                    return selectedID;
                }
            }
        }
    }
}

void BikeManagement::viewModel() {
    size_t currentPage = 0;
    while (true) {
        string modelName;
        int selectedID = selectModel(&modelName, nullptr, "BIKE MODELS", &currentPage);
        if (selectedID <= 0) {
            break;
        }

        // Inspect and manage selected model
        bool inModelDetails = true;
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

            modelName = modelResult[0]["ModelName"].c_str();
            double currentRate = static_cast<double>(modelResult[0]["HourlyRate"]);
            string effectiveDate = modelResult[0]["StartDate"].is_null() ? "N/A" : modelResult[0]["StartDate"].c_str();

            Util::printHeader("Selected Model: " + modelName, 55, '=');
            cout << "Model ID:       #" << selectedID << "\n";
            cout << "Model Name:     " << modelName << "\n";
            cout << "Current Rate:   RM " << fixed << setprecision(2) << currentRate << " / hour\n";
            cout << "Effective Date: " << effectiveDate << "\n";
            Util::printDivider(55, '-');
            int optionNumber = 1;
            if (currentRole == 'A') {
                cout << optionNumber++ << ". Update Model Name\n";
                cout << optionNumber++ << ". Update Hourly Rate\n";
            }
            cout << optionNumber++ << ". View Rate History\n";
            if (currentRole == 'A') {
                cout << optionNumber++ << ". Delete Model\n";
            }
            cout << optionNumber++ << ". Return to Model List\n";
            Util::printDivider(55, '=');

            int choice = Util::getChoice();
            int action = choice;
            if (currentRole != 'A') {
                if (choice == 1) action = 3;      // View Rate History
                else if (choice == 2) action = 5; // Return to Model List
                else action = -1;
            }

            switch (action) {
                case 1: {
                    // Update Model Name (Admin Only)
                    Util::clearScreen();
                    cout << "Current Name: " << modelName << "\n";
                    string newName = Util::readLine("Enter new Model Name (or 0 to cancel): ");

                    if (!newName.empty() && newName != "0") {
                        try {
                            Query::updateModelName(db, selectedID, newName);
                            Util::clearScreen();
                            cout << "[SUCCESS] Model name updated to '" << newName << "'!\n\n";
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Update failed (name might already exist): " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    } else {
                        Util::clearScreen();
                    }
                    break;
                }
                case 2: {
                    // Update Hourly Rate (Admin Only, Effective dating)
                    Util::clearScreen();
                    cout << "Current Rate: RM " << fixed << setprecision(2) << currentRate << " / hour\n";
                    cout << "Enter new Hourly Rate in RM (e.g. 6.00, or 0 to cancel): ";
                    double newRate;
                    if (cin >> newRate && newRate > 0.0) {
                        cin.ignore(numeric_limits<streamsize>::max(), '\n');
                        try {
                            Query::updateHourlyRate(db, selectedID, newRate);

                            Util::clearScreen();
                            cout << "[SUCCESS] Hourly rate for '" << modelName << "' updated to RM "
                                 << fixed << setprecision(2) << newRate << " / hour!\n\n";
                        } catch (const mysqlpp::Exception& exception) {
                            cerr << "[ERROR] Rate update failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    } else {
                        cin.clear();
                        cin.ignore(numeric_limits<streamsize>::max(), '\n');
                        Util::clearScreen();
                        cout << "Rate update cancelled.\n\n";
                    }
                    break;
                }
                case 3: {
                    // View Rate History (Both Admin and Staff)
                    Util::clearScreen();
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
                                string startDate = historyResult[i]["StartDate"].is_null() ? "N/A" : historyResult[i]["StartDate"].c_str();
                                string endDate = historyResult[i]["EndDate"].is_null() ? "Active Now" : historyResult[i]["EndDate"].c_str();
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
                    Util::clearScreen();
                    break;
                }
                case 4: {
                    // Delete Model (Admin Only)
                    Util::clearScreen();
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
                    string confirmation = Util::readLine("Are you sure you want to delete '" + modelName + "' (ID #" + to_string(selectedID) + ")? (y/n): ");

                    if (!confirmation.empty() && (confirmation[0] == 'y' || confirmation[0] == 'Y')) {
                        try {
                            Query::deleteModel(db, selectedID);
                            Util::clearScreen();
                            cout << "[SUCCESS] Model '" << modelName << "' deleted from system.\n\n";
                            Util::pause();
                            inModelDetails = false; // model deleted, return to list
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
                    inModelDetails = false;
                    break;
                default:
                    Util::invalidChoice();
            }
        }
        Util::clearScreen();
    }
}
