#include "bike/BikeManagement.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>
#include <limits>

using namespace std;

int BikeManagement::selectModel(string* selectedModelName, double* hourlyRate, const string& customHeader) {
    size_t currentPage = 0;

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
            Util::printDivider(60, '-');
            cout << "No bike models currently in the system.\n";
            Util::printDivider(60, '-');
            Util::pause();
            return 0;
        }

        size_t totalModels = result.size();
        size_t totalPages = (totalModels + Util::PAGE_SIZE - 1) / Util::PAGE_SIZE;
        if (currentPage >= totalPages) currentPage = totalPages - 1;

        size_t startIndex = currentPage * Util::PAGE_SIZE;
        size_t endIndex = (startIndex + Util::PAGE_SIZE < totalModels) ? (startIndex + Util::PAGE_SIZE) : totalModels;

        // Dynamic column width calculation for current page
        size_t columnIdLength   = string("Model ID").length();
        size_t columnNameLength = string("Model Name").length();
        size_t columnRateLength = string("Rate (RM/hr)").length();
        size_t columnDateLength = string("Effective Date").length();

        for (size_t i = startIndex; i < endIndex; ++i) {
            if (result[i]["ModelID"].length() > columnIdLength) columnIdLength = result[i]["ModelID"].length();
            if (result[i]["ModelName"].length() > columnNameLength) columnNameLength = result[i]["ModelName"].length();
            if (!result[i]["StartDate"].is_null()) {
                size_t dateLength = string(result[i]["StartDate"]).substr(0, 10).length();
                if (dateLength > columnDateLength) columnDateLength = dateLength;
            }
        }

        size_t padId   = columnIdLength + 2;
        size_t padName = columnNameLength + 2;
        size_t padRate = columnRateLength + 2;
        size_t padDate = columnDateLength;

        size_t tableWidth = padId + padName + padRate + padDate;
        size_t minimumNavWidth = 68; // "[1] Previous Page | [2] Next Page | [3] Select Model | [4] Cancel"
        int totalWidth = static_cast<int>(tableWidth > minimumNavWidth ? tableWidth : minimumNavWidth);

        string headerTitle = customHeader.empty() ? "BIKE MODELS" : customHeader;
        headerTitle += " (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")";

        Util::printHeader(headerTitle, totalWidth, '=');
        cout << left << setw(padId)   << "Model ID"
             << setw(padName) << "Model Name"
             << setw(padRate) << "Rate (RM/hr)"
             << setw(padDate) << "Effective Date" << "\n";
        Util::printDivider(totalWidth, '-');

        for (size_t i = startIndex; i < endIndex; ++i) {
            string startDate = result[i]["StartDate"].is_null() ? "N/A" : result[i]["StartDate"].c_str();
            if (startDate.length() >= 10) startDate = startDate.substr(0, 10);

            cout << left << setw(padId)   << result[i]["ModelID"]
                 << setw(padName) << result[i]["ModelName"]
                 << "RM " << fixed << setprecision(2) << setw(padRate - 3) << static_cast<double>(result[i]["HourlyRate"])
                 << setw(padDate) << startDate << "\n";
        }
        Util::printDivider(totalWidth, '-');
        cout << "[1] Previous Page | [2] Next Page | [3] Select Model | [4] Cancel\n";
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
                int selectedID = Util::getChoice("Enter Model ID to select (or 0 to cancel): ");
                if (selectedID <= 0) {
                    Util::clearScreen();
                    break;
                }

                int foundIndex = -1;
                for (size_t i = 0; i < totalModels; ++i) {
                    if (static_cast<int>(result[i]["ModelID"]) == selectedID) {
                        foundIndex = static_cast<int>(i);
                        break;
                    }
                }

                if (foundIndex < 0) {
                    Util::clearScreen();
                    cout << "[ERROR] Model ID #" << selectedID << " does not exist. Please select from the list.\n\n";
                    Util::pause();
                    break;
                }

                if (selectedModelName != nullptr) {
                    *selectedModelName = result[foundIndex]["ModelName"].c_str();
                }
                if (hourlyRate != nullptr) {
                    *hourlyRate = static_cast<double>(result[foundIndex]["HourlyRate"]);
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

void BikeManagement::viewModel() {
    while (true) {
        string modelName;
        int selectedID = selectModel(&modelName, nullptr, "BIKE MODELS");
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
