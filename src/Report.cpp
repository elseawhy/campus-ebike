#include "Report.h"
#include "query/Query.h"
#include "util/Util.h"
#include <string>
#include <ctime>

using namespace std;

void Report::viewDashboard(Database& db) {
    ReportPeriod currentPeriod = ReportPeriod::ALL_TIME;

    while (true) {
        ReportData data = Query::generateReport(db, currentPeriod);

        time_t now = time(nullptr);
        tm* localTime = localtime(&now);
        char timeBuffer[32];
        strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", localTime);

        auto pad = [](string text, int width) {
            if (static_cast<int>(text.length()) < width) {
                text += string(width - text.length(), ' ');
            }
            return text;
        };

        string reportInfo = "  Period: [" + string(data.periodLabel) + "] | Generated: " + string(timeBuffer) + "\n"
                          + string(82, '-') + "\n";

        // 1. FINANCIAL SUMMARY
        double margin = (data.grossRevenue > 0.0001) ? ((data.netProfit / data.grossRevenue) * 100.0) : 0.0;
        char marginBuffer[32];
        snprintf(marginBuffer, sizeof(marginBuffer), "%.1f", margin);

        reportInfo += "  FINANCIAL SUMMARY\n";
        reportInfo += "    Gross Rental Revenue:    RM " + Util::formatMoney(data.grossRevenue)
                    + "  (" + to_string(data.completedTrips) + " completed trip(s), " + to_string(data.totalTripMinutes) + " min(s))\n";
        reportInfo += "    Total Maintenance Cost: -RM " + Util::formatMoney(data.repairCosts)
                    + "  (" + to_string(data.completedRepairs) + " completed repair(s)";
        if (data.ongoingRepairs > 0) {
            reportInfo += ", " + to_string(data.ongoingRepairs) + " ongoing";
        }
        reportInfo += ")\n";
        reportInfo += "    --------------------------------------------------------------------\n";
        reportInfo += "    NET PROFIT:              RM " + Util::formatMoney(data.netProfit)
                    + "  (Margin: " + string(margin >= 0 ? "+" : "") + string(marginBuffer) + "%)\n\n";

        // 2. FLEET & UTILIZATION
        reportInfo += "  FLEET & UTILIZATION\n";
        reportInfo += "    Active Rentals Now:      " + to_string(data.activeRentals) + " bike(s) currently on the road\n";
        reportInfo += "    Fleet Size:              " + to_string(data.totalBikes) + " bike(s) across "
                    + to_string(data.totalStations) + " station(s) (Total Capacity: " + to_string(data.totalCapacity) + ")\n";
        string availStr = "Available: " + to_string(data.availableBikes);
        string chargingStr = "Charging: " + to_string(data.chargingBikes);
        string damagedStr = "Damaged: " + to_string(data.damagedBikes);

        reportInfo += "    Fleet Status:            " + pad(availStr, 17) + " | In Use: " + to_string(data.inUseBikes) + "\n";
        reportInfo += "                             " + pad(chargingStr, 17) + " | Low Battery: " + to_string(data.lowBatteryBikes) + "\n";
        reportInfo += "                             " + pad(damagedStr, 17) + " | Under Repair: " + to_string(data.underRepairBikes) + "\n\n";

        // 3. MOST POPULAR BIKE MODELS
        reportInfo += "  MOST POPULAR BIKE MODELS\n";
        if (data.popularModels.empty()) {
            reportInfo += "    (No completed rentals recorded in this period)\n";
        } else {
            size_t maxModels = data.popularModels.size() > 5 ? 5 : data.popularModels.size();
            for (size_t i = 0; i < maxModels; ++i) {
                reportInfo += "    " + to_string(i + 1) + ". " + pad(data.popularModels[i].modelName, 24)
                            + " " + to_string(data.popularModels[i].trips) + " trip(s) | RM "
                            + Util::formatMoney(data.popularModels[i].revenue) + " revenue\n";
            }
        }
        reportInfo += "\n";

        // 4. USER DEMOGRAPHICS
        int studentPct = (data.totalUsers > 0) ? static_cast<int>((data.studentCount * 100.0) / data.totalUsers + 0.5) : 0;
        int nonStudentPct = (data.totalUsers > 0) ? static_cast<int>((data.nonStudentCount * 100.0) / data.totalUsers + 0.5) : 0;

        reportInfo += "  USER DEMOGRAPHICS\n";
        reportInfo += "    Total Registered Users:  " + to_string(data.totalUsers) + "\n";
        reportInfo += "    User Breakdown:          Students: " + to_string(data.studentCount) + " (" + to_string(studentPct) + "%)"
                    + " | Public: " + to_string(data.nonStudentCount) + " (" + to_string(nonStudentPct) + "%)"
                    + " | Staff: " + to_string(data.staffCount)
                    + " | Admin: " + to_string(data.adminCount) + "\n";

        const string options[] = {
            "All-Time",
            "Today",
            "Past 7 Days",
            "Past 30 Days",
            "Return to Main Menu"
        };

        switch (Util::selectMenu("System Analytics & Reports", options, 82, reportInfo)) {
            case 1:
                currentPeriod = ReportPeriod::ALL_TIME;
                break;
            case 2:
                currentPeriod = ReportPeriod::TODAY;
                break;
            case 3:
                currentPeriod = ReportPeriod::PAST_7_DAYS;
                break;
            case 4:
                currentPeriod = ReportPeriod::PAST_30_DAYS;
                break;
            case 5:
                return;
            default:
                break;
        }
    }
}
