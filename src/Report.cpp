#include "Report.h"
#include "Query.h"
#include "Util.h"

using namespace std;

static int percentOf(int part, int total) {
    return (total > 0) ? static_cast<int>((part * 100.0) / total + 0.5) : 0;
}

static string formatStatusRow(const string& leftLabel, int leftCount,
                              const string& rightLabel, int rightCount,
                              const string& prefix = string(29, ' ')) {
    return prefix
         + Util::pad(leftLabel, 11) + Util::pad(to_string(leftCount), 4, true)
         + "  |  "
         + Util::pad(rightLabel, 13) + Util::pad(to_string(rightCount), 4, true) + "\n";
}

void Report::viewDashboard(Database& db, int currentUserID) {
    ReportPeriod currentPeriod = ReportPeriod::ALL_TIME;
    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) return;
        BikeDashboardStats fleet;
        if (!Util::runQuery(fleet, "Failed to load fleet stats", Query::getBikeDashboardStats, db, true, 0, false, true, false)) {
            return;
        }
        ReportData data;
        if (!Util::runQuery(data, "Failed to generate report", Query::generateReport, db, currentPeriod)) return;

        string marginText = "N/A";
        if (data.grossRevenue > 0.0001) {
            double margin = (data.netProfit / data.grossRevenue) * 100.0;
            marginText = (margin >= 0.05 ? "+" : "") + Util::formatNumber(margin, 1) + "%";
        }

        string popularSection = "    (No completed rentals recorded in this period)\n";
        if (data.popularModelCount > 0) {
            popularSection = "    #  " + Util::pad("Model", 24)
                           + Util::pad("Trips", 6, true) + "   " + Util::pad("Revenue", 10, true) + "\n";
            for (int index = 0; index < data.popularModelCount; ++index) {
                popularSection += "    " + to_string(index + 1) + ". "
                                + Util::pad(Util::truncateUtf8(data.popularModels[index].modelName, 23), 24)
                                + Util::pad(to_string(data.popularModels[index].trips), 6, true)
                                + "   RM " + Util::pad(Util::formatNumber(data.popularModels[index].revenue), 7, true) + "\n";
            }
        }

        const string options[] = { "All-Time", "Today", "7 Days", "30 Days", "Back" };
        int choice = Util::selectMenu("System Analytics & Reports", options, 82,
            "  Period: [" + data.periodLabel + "] | Generated: " + data.generatedAt + "\n"
            + string(82, '-') + "\n"
            + "  FINANCIAL SUMMARY\n"
            + "    Gross Rental Revenue:    RM " + Util::formatNumber(data.grossRevenue)
            + "  (" + to_string(data.completedTrips) + " completed trip(s), "
            + to_string(data.totalTripMinutes) + " min(s))\n"
            + "    Total Maintenance Cost: -RM " + Util::formatNumber(data.repairCosts)
            + "  (" + to_string(data.completedRepairs) + " completed repair(s)"
            + (data.ongoingRepairs > 0 ? (", " + to_string(data.ongoingRepairs) + " ongoing") : "") + ")\n"
            + "    --------------------------------------------------------------------\n"
            + "    NET PROFIT:              " + (data.netProfit <= -0.005 ? "-RM " : "RM ")
            + Util::formatNumber(data.netProfit < 0.0 ? -data.netProfit : data.netProfit)
            + "  (Margin: " + marginText + ")\n\n"
            + "  FLEET & UTILIZATION\n"
            + "    Active Rentals Now:      " + to_string(fleet.inUseCount) + " bike(s) currently on the road\n"
            + "    Fleet Size:              " + to_string(fleet.totalBikes) + " bike(s) across "
            + to_string(fleet.totalLocations) + " location(s) (Total Capacity: " + to_string(fleet.totalCapacity) + ")\n"
            + formatStatusRow("Available", fleet.availableCount, "In Use", fleet.inUseCount, "    Fleet Status:            ")
            + formatStatusRow("Charging", fleet.chargingCount, "Low Battery", fleet.lowBatteryCount)
            + formatStatusRow("Damaged", fleet.damagedCount, "Under Repair", fleet.repairCount)
            + formatStatusRow("Stolen", fleet.stolenCount, "Disposed", fleet.disposedCount) + "\n"
            + "  TOP 5 BIKE MODELS (By Trips)\n" + popularSection + "\n"
            + "  USER DEMOGRAPHICS\n"
            + "    Total Registered Users:  " + to_string(fleet.activeUsers) + "\n"
            + "    User Breakdown:          Students: " + to_string(fleet.studentCount)
            + " (" + to_string(percentOf(fleet.studentCount, fleet.activeUsers)) + "%)"
            + " | Public: " + to_string(fleet.nonStudentCount)
            + " (" + to_string(percentOf(fleet.nonStudentCount, fleet.activeUsers)) + "%)"
            + " | Staff: " + to_string(fleet.staffCount)
            + " | Admin: " + to_string(fleet.adminCount) + "\n",
            true);
        if (choice == 5) return;
        currentPeriod = static_cast<ReportPeriod>(choice);
    }
}
