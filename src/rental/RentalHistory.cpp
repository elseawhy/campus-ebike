#include "rental/RentalManagement.h"
#include "bike/BikeManagement.h"
#include "user/UserManagement.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

static void displayRentalReceipt(const mysqlpp::Row& row, bool showRider) {
    char riderRole = row["RiderRole"].at(0);
    bool isActive = row["FullEndTime"].is_null();
    long long elapsedSeconds = static_cast<long long>(row["ElapsedSeconds"]);
    double hourlyRate = static_cast<double>(row["HourlyRate"]);
    RentalManagement::RentalCost cost = RentalManagement::calculateCost(elapsedSeconds, hourlyRate, riderRole);

    Util::clearScreen();
    Util::printHeader("Rental Details #" + string(row["Rental ID"]), 60, '=');
    if (showRider) {
        cout << "Rider            : " << row["RiderName"] << " (" << row["RiderUsername"]
             << " - " << UserManagement::getRoleDisplayName(riderRole) << ")\n";
    }
    cout << "Bike             : #" << row["RawBikeID"] << " (" << row["RawModelName"] << ")\n"
         << "Status           : " << (isActive ? "Active (Ongoing)" : "Completed") << "\n"
         << "Start Time       : " << row["FullStartTime"] << "\n"
         << "End Time         : " << (isActive ? "-" : string(row["FullEndTime"])) << "\n"
         << "Duration         : " << Util::formatDuration(elapsedSeconds) << " ("
         << cost.billableMinutes << " min billable)\n";
    Util::printDivider(60, '-');
    cout << RentalManagement::formatCostBreakdown(
        hourlyRate, cost, riderRole, isActive ? "CURRENT ESTIMATE " : "TOTAL PAID       ");
    Util::printDivider(60, '=');
    Util::pause();
}

static void browseRentals(Database& db,
                          int userID,
                          int statusFilter,
                          const string& tableTitle,
                          const string& emptyHeader,
                          const string& emptyMessage,
                          bool showRider) {
    while (true) {
        mysqlpp::StoreQueryResult result;
        try {
            result = Query::getRentalHistory(db, userID, statusFilter);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query rentals: " << exception.what() << "\n\n";
            Util::pause();
            return;
        }

        if (result.empty()) {
            Util::clearScreen();
            Util::printHeader(emptyHeader, 55, '=');
            cout << "\n" << emptyMessage << "\n\n";
            Util::printDivider(55, '=');
            Util::pause();
            return;
        }

        int rowIndex = -1;
        if (Util::paginate(result, tableTitle, "View Receipt", 6, &rowIndex) <= 0 || rowIndex < 0) {
            return;
        }
        displayRentalReceipt(result[rowIndex], showRider);
    }
}

void RentalManagement::rentalHistory() {
    browseRentals(db, currentUserID, 0, "MY RENTAL HISTORY", "My Rental History", "You have no rental history yet.", false);
}

void RentalManagement::manageActiveRentals() {
    while (true) {
        mysqlpp::StoreQueryResult result;
        try {
            result = Query::getRentalHistory(db, 0, 1);
        } catch (const mysqlpp::Exception& exception) {
            cerr << "[ERROR] Failed to query active rentals: " << exception.what() << "\n\n";
            Util::pause();
            return;
        }

        if (result.empty()) {
            Util::clearScreen();
            Util::printHeader("Active Rentals", 55, '=');
            cout << "\nNo active rentals on campus right now.\n\n";
            Util::printDivider(55, '=');
            Util::pause();
            return;
        }

        int rowIndex = -1;
        int selectedRentalID = Util::paginate(result, "ACTIVE RENTALS", "Manage Rental", 6, &rowIndex);
        if (selectedRentalID <= 0 || rowIndex < 0) {
            return;
        }

        const mysqlpp::Row& row = result[rowIndex];
        int riderUserID = static_cast<int>(row["RawUserID"]);
        string riderName = string(row["RiderName"]);
        string riderUsername = string(row["RiderUsername"]);
        char riderRole = row["RiderRole"].at(0);
        int bikeID = static_cast<int>(row["RawBikeID"]);
        string modelName = string(row["RawModelName"]);
        long long elapsedSeconds = static_cast<long long>(row["ElapsedSeconds"]);
        RentalCost cost = calculateCost(elapsedSeconds, static_cast<double>(row["HourlyRate"]), riderRole);

        string info = "  Rider           : " + riderName + " (" + riderUsername
                    + " - " + UserManagement::getRoleDisplayName(riderRole) + ")\n"
                    + "  Bike            : #" + to_string(bikeID) + " (" + modelName + ")\n"
                    + "  Last Location   : " + string(row["CurrentLocation"]) + "\n"
                    + "  Start Time      : " + string(row["FullStartTime"]) + "\n"
                    + "  Elapsed Time    : " + Util::formatDuration(elapsedSeconds)
                    + " (" + to_string(cost.billableMinutes) + " min billable)\n"
                    + "  Estimated Fee   : RM " + Util::formatMoney(cost.totalPayable) + "\n";

        const string options[] = {
            "Force Return Bike",
            "Mark Bike Stolen (Dispose & Ban User)",
            "Return to Active Rentals"
        };

        switch (Util::selectMenu("Manage Active Rental #" + to_string(selectedRentalID), options, 66, info)) {
            case 1: {
                while (true) {
                    string dropOffName;
                    int availableSlots = 0;
                    int dropOffLocationID = BikeManagement::selectLocation(
                        db, &dropOffName, &availableSlots, "Force Return Bike #" + to_string(bikeID) + " - Select Location");
                    if (dropOffLocationID <= 0) {
                        break;
                    }
                    if (availableSlots <= 0) {
                        Util::clearScreen();
                        cout << "[ERROR] Location '" << dropOffName << "' has no free docking slots.\n\n";
                        Util::pause();
                        continue;
                    }

                    Util::printHeader("Confirm Force Return", 60, '-');
                    cout << "Rental ID        : #" << selectedRentalID << "\n";
                    cout << "Rider            : " << riderName << " (" << riderUsername << ")\n";
                    cout << "Bike             : #" << bikeID << " (" << modelName << ")\n";
                    cout << "Drop-off Location: " << dropOffName << "\n";
                    Util::printDivider(60, '-');

                    if (Util::confirm("Force close this rental and dock Bike #" + to_string(bikeID) + " here? (y/n): ")) {
                        try {
                            Query::returnBike(db, selectedRentalID, bikeID, dropOffLocationID);
                            Util::clearScreen();
                            cout << "[SUCCESS] Rental #" << selectedRentalID << " closed.\n";
                            cout << "Bike #" << bikeID << " docked at " << dropOffName << " (State: Low Battery 'L').\n\n";
                            Util::pause();
                        } catch (const mysqlpp::Exception& exception) {
                            Util::clearScreen();
                            cerr << "[ERROR] Force return failed: " << exception.what() << "\n\n";
                            Util::pause();
                        }
                    }
                    break;
                }
                break;
            }
            case 2: {
                bool shouldBanUser = (riderUserID != currentUserID);
                Util::printHeader("Mark Bike Stolen - Rental #" + to_string(selectedRentalID), 64, '-');
                cout << "WARNING: This action will:\n";
                cout << "  1. Close Rental #" << selectedRentalID << "\n";
                cout << "  2. Permanently dispose Bike #" << bikeID << " (" << modelName << ") as Stolen (State: X)\n";
                if (shouldBanUser) {
                    cout << "  3. Ban & deactivate user '" << riderName << "' (" << riderUsername << ")\n\n";
                } else {
                    cout << "  3. [NOTE] Skipping auto-ban because this is your own Admin account.\n\n";
                }

                if (Util::confirm("Confirm marking Bike #" + to_string(bikeID) + " as STOLEN? (y/n): ")) {
                    try {
                        Query::markBikeStolen(db, selectedRentalID, bikeID, riderUserID, shouldBanUser);
                        Util::clearScreen();
                        cout << "[SUCCESS] Rental #" << selectedRentalID << " closed and Bike #" << bikeID << " marked as Stolen (X).\n";
                        if (shouldBanUser) {
                            cout << "User '" << riderUsername << "' has been banned and deactivated.\n\n";
                        } else {
                            cout << "\n";
                        }
                        Util::pause();
                    } catch (const mysqlpp::Exception& exception) {
                        Util::clearScreen();
                        cerr << "[ERROR] Failed to mark bike stolen: " << exception.what() << "\n\n";
                        Util::pause();
                    }
                }
                break;
            }
            case 3:
                break;
        }
    }
}

void RentalManagement::menu() {
    while (true) {
        int activeCount = 0;
        int completedCount = 0;
        Query::getRentalCounts(db, activeCount, completedCount);

        string info = "  Active Rentals: " + to_string(activeCount)
                    + " | Completed Rentals: " + to_string(completedCount) + "\n";

        const string options[] = {
            "View Active Rentals (" + to_string(activeCount) + ")",
            "View All Completed Rentals",
            "Return to Main Menu"
        };

        switch (Util::selectMenu("Rental Management", options, 62, info)) {
            case 1:
                manageActiveRentals();
                break;
            case 2:
                browseRentals(db, 0, 2, "ALL COMPLETED RENTALS", "All Completed Rentals", "No completed rentals recorded yet.", true);
                break;
            case 3:
                return;
        }
    }
}
