#include "Report.h"
#include "query/Query.h"
#include "Util.h"
#include <iostream>
#include <iomanip>
#include <string>
#include <ctime>

using namespace std;

void Report::viewDashboard(Database& db) {
    ReportPeriod currentPeriod = ReportPeriod::ALL_TIME;

    Util::clearScreen();
    while (true) {
        ReportData data = Query::generateReport(db, currentPeriod);

        time_t now = time(nullptr);
        tm* localTime = localtime(&now);
        char timeBuffer[32];
        strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", localTime);

        Util::printHeader("System Analytics & Reports", 82, '=');
        cout << "  Period: [" << data.periodLabel << "] | Generated: " << timeBuffer << "\n";
        Util::printDivider(82, '-');

        // 1. FINANCIAL SUMMARY
        double margin = (data.grossRevenue > 0.0001) ? ((data.netProfit / data.grossRevenue) * 100.0) : 0.0;

        cout << "  FINANCIAL SUMMARY\n";
        cout << "    Gross Rental Revenue:    RM " << setw(8) << fixed << setprecision(2) << data.grossRevenue
             << "  (" << data.completedTrips << " completed trip(s), " << data.totalTripMinutes << " min(s))\n";
        cout << "    Total Maintenance Cost: -RM " << setw(8) << fixed << setprecision(2) << data.repairCosts
             << "  (" << data.completedRepairs << " completed repair(s)";
        if (data.ongoingRepairs > 0) {
            cout << ", " << data.ongoingRepairs << " ongoing";
        }
        cout << ")\n";
        cout << "    --------------------------------------------------------------------\n";
        cout << "    NET PROFIT:              RM " << setw(8) << fixed << setprecision(2) << data.netProfit
             << "  (Margin: " << (margin >= 0 ? "+" : "") << fixed << setprecision(1) << margin << "%)\n\n";

        // 2. FLEET & UTILIZATION
        cout << "  FLEET & UTILIZATION\n";
        cout << "    Active Rentals Now:      " << data.activeRentals << " bike(s) currently on the road\n";
        cout << "    Fleet Size:              " << data.totalBikes << " bike(s) across "
             << data.totalStations << " station(s) (Total Capacity: " << data.totalCapacity << ")\n";
        string availStr = "Available: " + to_string(data.availableBikes);
        string chargingStr = "Charging: " + to_string(data.chargingBikes);
        string damagedStr = "Damaged: " + to_string(data.damagedBikes);

        cout << "    Fleet Status:            " << left << setw(17) << availStr
             << " | In Use: " << data.inUseBikes << "\n";
        cout << "                             " << left << setw(17) << chargingStr
             << " | Low Battery: " << data.lowBatteryBikes << "\n";
        cout << "                             " << left << setw(17) << damagedStr
             << " | Under Repair: " << data.underRepairBikes << right << "\n\n";

        // 3. MOST POPULAR BIKE MODELS
        cout << "  MOST POPULAR BIKE MODELS\n";
        if (data.popularModels.empty()) {
            cout << "    (No completed rentals recorded in this period)\n";
        } else {
            size_t maxModels = data.popularModels.size() > 5 ? 5 : data.popularModels.size();
            for (size_t i = 0; i < maxModels; ++i) {
                cout << "    " << (i + 1) << ". " << left << setw(24) << data.popularModels[i].modelName
                     << right << setw(4) << data.popularModels[i].trips << " trip(s) | RM "
                     << setw(7) << fixed << setprecision(2) << data.popularModels[i].revenue << " revenue\n";
            }
        }
        cout << "\n";

        // 4. USER DEMOGRAPHICS
        int studentPct = (data.totalUsers > 0) ? static_cast<int>((data.studentCount * 100.0) / data.totalUsers + 0.5) : 0;
        int nonStudentPct = (data.totalUsers > 0) ? static_cast<int>((data.nonStudentCount * 100.0) / data.totalUsers + 0.5) : 0;

        cout << "  USER DEMOGRAPHICS\n";
        cout << "    Total Registered Users:  " << data.totalUsers << "\n";
        cout << "    User Breakdown:          Students: " << data.studentCount << " (" << studentPct << "%)"
             << " | Public: " << data.nonStudentCount << " (" << nonStudentPct << "%)"
             << " | Staff: " << data.staffCount
             << " | Admin: " << data.adminCount << "\n";

        Util::printDivider(82, '-');
        cout << "[1] All-Time | [2] Today | [3] Past 7 Days | [4] Past 30 Days | [5] Return to Main Menu\n";
        Util::printDivider(82, '=');

        switch (Util::getInput()) {
            case 1:
                currentPeriod = ReportPeriod::ALL_TIME;
                Util::clearScreen();
                break;
            case 2:
                currentPeriod = ReportPeriod::TODAY;
                Util::clearScreen();
                break;
            case 3:
                currentPeriod = ReportPeriod::PAST_7_DAYS;
                Util::clearScreen();
                break;
            case 4:
                currentPeriod = ReportPeriod::PAST_30_DAYS;
                Util::clearScreen();
                break;
            case 5:
                Util::clearScreen();
                return;
            default:
                Util::clearScreen();
                cout << "[ERROR] Invalid choice. Please select between 1 and 5.\n\n";
                break;
        }
    }
}
