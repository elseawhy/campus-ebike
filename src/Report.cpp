#include "Report.h"
#include "Query.h"
#include "Util.h"
#include <ctime>

using namespace std;

static int percentOf(int part, int total) {
    return (total > 0) ? static_cast<int>((part * 100.0) / total + 0.5) : 0;
}

static string padLeft(const string& text, int width) {
    int pad = width - static_cast<int>(text.length());
    return (pad > 0 ? string(pad, ' ') : "") + text;
}

static string formatStatusRow(const string& prefix,
                              const string& leftLabel, int leftCount,
                              const string& rightLabel, int rightCount) {
    return prefix
         + Util::padRight(leftLabel, 11) + padLeft(to_string(leftCount), 4)
         + "  |  "
         + Util::padRight(rightLabel, 13) + padLeft(to_string(rightCount), 4) + "\n";
}

static string formatTimestamp() {
    time_t now = time(nullptr);
    tm localTime{};
#ifdef _WIN32
    if (localtime_s(&localTime, &now) != 0) return "N/A";
#else
    if (localtime_r(&now, &localTime) == nullptr) return "N/A";
#endif
    char timeBuffer[32];
    return strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", &localTime) ? string(timeBuffer) : "N/A";
}

void Report::viewDashboard(Database& db) {
    ReportPeriod currentPeriod = ReportPeriod::ALL_TIME;

    while (true) {
        BikeDashboardStats fleet;
        ReportData data;
        if (!Util::runQuery(fleet, "Failed to load fleet stats", Query::getBikeDashboardStats, db, true, 0, false) ||
            !Util::runQuery(data, "Failed to generate report", Query::generateReport, db, currentPeriod)) {
            return;
        }

        string marginText = "N/A";
        if (data.grossRevenue > 0.0001) {
            double margin = (data.netProfit / data.grossRevenue) * 100.0;
            marginText = (margin >= 0.05 ? "+" : "") + Util::formatNumber(margin, 1) + "%";
        }
        string netProfitText = (data.netProfit < -0.005 ? "-RM " : "RM ")
                             + Util::formatNumber(data.netProfit < 0.0 ? -data.netProfit : data.netProfit);

        string popularSection = "    (No completed rentals recorded in this period)\n";
        if (data.popularModelCount > 0) {
            popularSection = "    #  " + Util::padRight("Model", 24)
                           + padLeft("Trips", 6) + "   " + padLeft("Revenue", 10) + "\n";
            for (int index = 0; index < data.popularModelCount; ++index) {
                string modelName = data.popularModels[index].modelName;
                if (modelName.length() > 23) modelName = modelName.substr(0, 20) + "...";
                popularSection += "    " + to_string(index + 1) + ". "
                                + Util::padRight(modelName, 24)
                                + padLeft(to_string(data.popularModels[index].trips), 6)
                                + "   RM " + padLeft(Util::formatNumber(data.popularModels[index].revenue), 7) + "\n";
            }
        }

        string statusIndent(29, ' ');
        string reportInfo =
            "  Period: [" + data.periodLabel + "] | Generated: " + formatTimestamp() + "\n"
            + string(82, '-') + "\n"
            + "  FINANCIAL SUMMARY\n"
            + "    Gross Rental Revenue:    RM " + Util::formatNumber(data.grossRevenue)
            + "  (" + to_string(data.completedTrips) + " completed trip(s), "
            + to_string(data.totalTripMinutes) + " min(s))\n"
            + "    Total Maintenance Cost: -RM " + Util::formatNumber(data.repairCosts)
            + "  (" + to_string(data.completedRepairs) + " completed repair(s)"
            + (data.ongoingRepairs > 0 ? (", " + to_string(data.ongoingRepairs) + " ongoing") : "") + ")\n"
            + "    --------------------------------------------------------------------\n"
            + "    NET PROFIT:              " + netProfitText + "  (Margin: " + marginText + ")\n\n"
            + "  FLEET & UTILIZATION\n"
            + "    Active Rentals Now:      " + to_string(fleet.inUseCount) + " bike(s) currently on the road\n"
            + "    Fleet Size:              " + to_string(fleet.totalBikes) + " bike(s) across "
            + to_string(fleet.totalLocations) + " location(s) (Total Capacity: " + to_string(fleet.totalCapacity) + ")\n"
            + formatStatusRow("    Fleet Status:            ", "Available", fleet.availableCount, "In Use", fleet.inUseCount)
            + formatStatusRow(statusIndent, "Charging", fleet.chargingCount, "Low Battery", fleet.lowBatteryCount)
            + formatStatusRow(statusIndent, "Damaged", fleet.damagedCount, "Under Repair", fleet.repairCount)
            + formatStatusRow(statusIndent, "Stolen", fleet.stolenCount, "Disposed", fleet.disposedCount) + "\n"
            + "  TOP 5 BIKE MODELS (By Trips)\n" + popularSection + "\n"
            + "  USER DEMOGRAPHICS\n"
            + "    Total Registered Users:  " + to_string(fleet.activeUsers) + "\n"
            + "    User Breakdown:          Students: " + to_string(fleet.studentCount)
            + " (" + to_string(percentOf(fleet.studentCount, fleet.activeUsers)) + "%)"
            + " | Public: " + to_string(fleet.nonStudentCount)
            + " (" + to_string(percentOf(fleet.nonStudentCount, fleet.activeUsers)) + "%)"
            + " | Staff: " + to_string(fleet.staffCount)
            + " | Admin: " + to_string(fleet.adminCount) + "\n";

        const string options[] = { "All-Time", "Today", "7 Days", "30 Days", "Back" };

        int choice = Util::selectMenu("System Analytics & Reports", options, 82, reportInfo, true);
        if (choice == 5) return;
        currentPeriod = static_cast<ReportPeriod>(choice);
    }
}
