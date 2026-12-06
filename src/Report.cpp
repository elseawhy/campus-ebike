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

void Report::viewDashboard(Database& db) {
    ReportPeriod currentPeriod = ReportPeriod::ALL_TIME;
    BikeDashboardStats fleet = Query::getBikeDashboardStats(db, true);

    while (true) {
        ReportData data = Query::generateReport(db, currentPeriod);

        time_t now = time(nullptr);
        char timeBuffer[32];
        strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", localtime(&now));

        double margin = (data.grossRevenue > 0.0001) ? ((data.netProfit / data.grossRevenue) * 100.0) : 0.0;
        string popularSection = "    (No completed rentals recorded in this period)\n";
        if (data.popularModelCount > 0) {
            popularSection = "    #  " + Util::padRight("Model", 24)
                           + padLeft("Trips", 6) + "   " + padLeft("Revenue", 10) + "\n";
            for (int i = 0; i < data.popularModelCount; ++i) {
                popularSection += "    " + to_string(i + 1) + ". "
                                + Util::padRight(data.popularModels[i].modelName, 24)
                                + padLeft(to_string(data.popularModels[i].trips), 6)
                                + "   RM " + padLeft(Util::formatMoney(data.popularModels[i].revenue), 7) + "\n";
            }
        }

        string statusIndent(29, ' ');
        string reportInfo =
            "  Period: [" + data.periodLabel + "] | Generated: " + string(timeBuffer) + "\n"
            + string(82, '-') + "\n"
            + "  FINANCIAL SUMMARY\n"
            + "    Gross Rental Revenue:    RM " + Util::formatMoney(data.grossRevenue)
            + "  (" + to_string(data.completedTrips) + " completed trip(s), "
            + to_string(data.totalTripMinutes) + " min(s))\n"
            + "    Total Maintenance Cost: -RM " + Util::formatMoney(data.repairCosts)
            + "  (" + to_string(data.completedRepairs) + " completed repair(s)"
            + (data.ongoingRepairs > 0 ? (", " + to_string(data.ongoingRepairs) + " ongoing") : "") + ")\n"
            + "    --------------------------------------------------------------------\n"
            + "    NET PROFIT:              RM " + Util::formatMoney(data.netProfit)
            + "  (Margin: " + Util::formatFixed(margin, 1, true) + "%)\n\n"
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

        const string options[] = {
            "All-Time", "Today", "Past 7 Days", "Past 30 Days", "Return to Main Menu"
        };

        int choice = Util::selectMenu("System Analytics & Reports", options, 82, reportInfo);
        if (choice == 5) return;
        currentPeriod = static_cast<ReportPeriod>(choice);
    }
}
