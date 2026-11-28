#include "Report.h"
#include "query/Query.h"
#include "util/Util.h"
#include <string>
#include <ctime>

using namespace std;

static string pad(string text, int width) {
    if (static_cast<int>(text.length()) < width) {
        text += string(width - text.length(), ' ');
    }
    return text;
}

static int percentOf(int part, int total) {
    return (total > 0) ? static_cast<int>((part * 100.0) / total + 0.5) : 0;
}

void Report::viewDashboard(Database& db) {
    ReportPeriod currentPeriod = ReportPeriod::ALL_TIME;

    while (true) {
        ReportData data = Query::generateReport(db, currentPeriod);

        time_t now = time(nullptr);
        tm* localTime = localtime(&now);
        char timeBuffer[32];
        strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", localTime);

        string reportInfo = "  Period: [" + string(data.periodLabel) + "] | Generated: " + string(timeBuffer) + "\n"
                          + string(82, '-') + "\n";

        // 1. FINANCIAL SUMMARY
        double margin = (data.grossRevenue > 0.0001) ? ((data.netProfit / data.grossRevenue) * 100.0) : 0.0;
        long long marginTenths = static_cast<long long>((margin < 0.0 ? -margin : margin) * 10.0 + 0.5);
        string marginText = string((margin < 0.0 && marginTenths > 0) ? "-" : "+")
                          + to_string(marginTenths / 10) + "." + to_string(marginTenths % 10);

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
                    + "  (Margin: " + marginText + "%)\n\n";

        // 2. FLEET & UTILIZATION
        reportInfo += "  FLEET & UTILIZATION\n";
        reportInfo += "    Active Rentals Now:      " + to_string(data.activeRentals) + " bike(s) currently on the road\n";
        reportInfo += "    Fleet Size:              " + to_string(data.totalBikes) + " bike(s) across "
                    + to_string(data.totalStations) + " location(s) (Total Capacity: " + to_string(data.totalCapacity) + ")\n";
        reportInfo += "    Fleet Status:            " + pad("Available: " + to_string(data.availableBikes), 17) + " | In Use: " + to_string(data.inUseBikes) + "\n";
        reportInfo += "                             " + pad("Charging: " + to_string(data.chargingBikes), 17) + " | Low Battery: " + to_string(data.lowBatteryBikes) + "\n";
        reportInfo += "                             " + pad("Damaged: " + to_string(data.damagedBikes), 17) + " | Under Repair: " + to_string(data.underRepairBikes) + "\n\n";

        // 3. MOST POPULAR BIKE MODELS
        reportInfo += "  MOST POPULAR BIKE MODELS\n";
        if (data.popularModelCount == 0) {
            reportInfo += "    (No completed rentals recorded in this period)\n";
        } else {
            for (int i = 0; i < data.popularModelCount; ++i) {
                reportInfo += "    " + to_string(i + 1) + ". " + pad(data.popularModels[i].modelName, 24)
                            + " " + to_string(data.popularModels[i].trips) + " trip(s) | RM "
                            + Util::formatMoney(data.popularModels[i].revenue) + " revenue\n";
            }
        }
        reportInfo += "\n";

        // 4. USER DEMOGRAPHICS
        reportInfo += "  USER DEMOGRAPHICS\n";
        reportInfo += "    Total Registered Users:  " + to_string(data.totalUsers) + "\n";
        reportInfo += "    User Breakdown:          Students: " + to_string(data.studentCount) + " (" + to_string(percentOf(data.studentCount, data.totalUsers)) + "%)"
                    + " | Public: " + to_string(data.nonStudentCount) + " (" + to_string(percentOf(data.nonStudentCount, data.totalUsers)) + "%)"
                    + " | Staff: " + to_string(data.staffCount)
                    + " | Admin: " + to_string(data.adminCount) + "\n";

        const string options[] = {
            "All-Time",
            "Today",
            "Past 7 Days",
            "Past 30 Days",
            "Return to Main Menu"
        };

        int choice = Util::selectMenu("System Analytics & Reports", options, 82, reportInfo);
        if (choice == 5) {
            return;
        }
        if (choice >= 1 && choice <= 4) {
            currentPeriod = static_cast<ReportPeriod>(choice);
        }
    }
}
