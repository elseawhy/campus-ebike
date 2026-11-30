#include "Report.h"
#include "query/Query.h"
#include "util/Util.h"
#include <string>
#include <ctime>

using namespace std;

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

        string reportInfo = "  Period: [" + data.periodLabel + "] | Generated: " + string(timeBuffer) + "\n"
                          + string(82, '-') + "\n";

        // 1. FINANCIAL SUMMARY
        double margin = (data.grossRevenue > 0.0001) ? ((data.netProfit / data.grossRevenue) * 100.0) : 0.0;
        long long marginTenths = static_cast<long long>((margin < 0.0 ? -margin : margin) * 10.0 + 0.5);
        string marginText = string((margin < 0.0 && marginTenths > 0) ? "-" : "+")
                          + to_string(marginTenths / 10) + "." + to_string(marginTenths % 10);

        reportInfo += "  FINANCIAL SUMMARY\n"
                    + string("    Gross Rental Revenue:    RM ") + Util::formatMoney(data.grossRevenue)
                    + "  (" + to_string(data.completedTrips) + " completed trip(s), " + to_string(data.totalTripMinutes) + " min(s))\n"
                    + "    Total Maintenance Cost: -RM " + Util::formatMoney(data.repairCosts)
                    + "  (" + to_string(data.completedRepairs) + " completed repair(s)"
                    + (data.ongoingRepairs > 0 ? (", " + to_string(data.ongoingRepairs) + " ongoing") : "") + ")\n"
                    + "    --------------------------------------------------------------------\n"
                    + "    NET PROFIT:              RM " + Util::formatMoney(data.netProfit)
                    + "  (Margin: " + marginText + "%)\n\n";

        // 2. FLEET & UTILIZATION
        const BikeDashboardStats& fleet = data.fleet;
        reportInfo += "  FLEET & UTILIZATION\n"
                    + string("    Active Rentals Now:      ") + to_string(data.activeRentals) + " bike(s) currently on the road\n"
                    + "    Fleet Size:              " + to_string(fleet.totalBikes) + " bike(s) across "
                    + to_string(fleet.totalLocations) + " location(s) (Total Capacity: " + to_string(fleet.totalCapacity) + ")\n"
                    + "    Fleet Status:            " + Util::padRight("Available: " + to_string(fleet.availableCount), 17) + " | In Use: " + to_string(fleet.inUseCount) + "\n"
                    + "                             " + Util::padRight("Charging: " + to_string(fleet.chargingCount), 17) + " | Low Battery: " + to_string(fleet.lowBatteryCount) + "\n"
                    + "                             " + Util::padRight("Damaged: " + to_string(fleet.damagedCount), 17) + " | Under Repair: " + to_string(fleet.repairCount) + "\n"
                    + "                             Stolen: " + to_string(fleet.stolenCount) + "\n\n";

        // 3. MOST POPULAR BIKE MODELS
        reportInfo += "  MOST POPULAR BIKE MODELS\n";
        if (data.popularModelCount == 0) {
            reportInfo += "    (No completed rentals recorded in this period)\n";
        } else {
            for (int i = 0; i < data.popularModelCount; ++i) {
                reportInfo += "    " + to_string(i + 1) + ". " + Util::padRight(data.popularModels[i].modelName, 24)
                            + " " + to_string(data.popularModels[i].trips) + " trip(s) | RM "
                            + Util::formatMoney(data.popularModels[i].revenue) + " revenue\n";
            }
        }
        reportInfo += "\n";

        // 4. USER DEMOGRAPHICS
        const UserRoleCounts& users = data.users;
        reportInfo += "  USER DEMOGRAPHICS\n"
                    + string("    Total Registered Users:  ") + to_string(users.totalUsers) + "\n"
                    + "    User Breakdown:          Students: " + to_string(users.studentCount) + " (" + to_string(percentOf(users.studentCount, users.totalUsers)) + "%)"
                    + " | Public: " + to_string(users.nonStudentCount) + " (" + to_string(percentOf(users.nonStudentCount, users.totalUsers)) + "%)"
                    + " | Staff: " + to_string(users.staffCount)
                    + " | Admin: " + to_string(users.adminCount) + "\n";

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
