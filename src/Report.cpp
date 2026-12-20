#include "Report.h"
#include "Query.h"
#include "Util.h"

using namespace std;

static constexpr const char* COLOR_RESET  = "\033[0m";
static constexpr const char* COLOR_BOLD   = "\033[1m";
static constexpr const char* COLOR_DIM    = "\033[90m";
static constexpr const char* COLOR_GREEN  = "\033[92m";
static constexpr const char* COLOR_RED    = "\033[91m";
static constexpr const char* COLOR_YELLOW = "\033[93m";
static constexpr const char* COLOR_ORANGE = "\033[38;5;208m";
static constexpr const char* COLOR_CYAN   = "\033[96m";

struct StackedSegment {
    const char* label;
    int count;
    const char* color;
    const char* symbol;
};

static int percentOf(int part, int total) {
    return (total > 0) ? static_cast<int>((part * 100.0) / total + 0.5) : 0;
}

static string colorText(const char* color, const string& text) {
    return string(color) + text + COLOR_RESET;
}

static string repeatSymbol(const char* symbol, int count) {
    string output;
    for (int index = 0; index < count; ++index) output += symbol;
    return output;
}

static string renderBarCell(double value, double rowStep, int rowNumber, const char* color, bool showGrid) {
    if (value >= (rowNumber - 0.25) * rowStep) return colorText(color, "██");
    if (value >= (rowNumber - 0.75) * rowStep || (rowNumber == 1 && value > 0.0)) return colorText(color, "▄▄");
    return showGrid ? colorText(COLOR_DIM, "··") : "  ";
}

static string renderStackedSection(const string& headerLine, const StackedSegment segments[],
                                   int segmentCount, int totalCount) {
    static constexpr int BAR_WIDTH = 74;
    static constexpr int columnWidths[4] = { 18, 18, 18, 16 };
    string section = headerLine + "\n    [";
    if (totalCount <= 0) {
        section += colorText(COLOR_DIM, repeatSymbol("░", BAR_WIDTH));
    } else {
        int widths[8] = {};
        int usedWidth = 0;
        for (int index = 0; index < segmentCount; ++index) {
            if (segments[index].count <= 0) continue;
            widths[index] = static_cast<int>((segments[index].count * static_cast<double>(BAR_WIDTH)) / totalCount + 0.5);
            if (widths[index] < 1) widths[index] = 1;
            usedWidth += widths[index];
        }
        while (usedWidth != BAR_WIDTH) {
            int chosen = -1;
            int bestMetric = -1;
            bool shrink = (usedWidth > BAR_WIDTH);
            for (int index = 0; index < segmentCount; ++index) {
                int metric = shrink ? widths[index] : segments[index].count;
                if ((shrink ? (widths[index] > 1) : (segments[index].count > 0)) && metric > bestMetric) {
                    chosen = index;
                    bestMetric = metric;
                }
            }
            if (chosen < 0) break;
            widths[chosen] += shrink ? -1 : 1;
            usedWidth += shrink ? -1 : 1;
        }
        for (int index = 0; index < segmentCount; ++index) {
            if (widths[index] > 0) section += colorText(segments[index].color, repeatSymbol(segments[index].symbol, widths[index]));
        }
    }
    section += "]\n";

    for (int index = 0; index < segmentCount; ++index) {
        section += (index % 4 == 0 ? "    " : " ")
                 + colorText(segments[index].color, segments[index].symbol) + " "
                 + Util::pad(string(segments[index].label) + ": " + to_string(segments[index].count)
                             + (totalCount > 0 ? (" (" + to_string(percentOf(segments[index].count, totalCount)) + "%)") : ""),
                             columnWidths[index % 4]);
        if (index % 4 == 3 || index + 1 == segmentCount) section += "\n";
    }
    return section;
}

void Report::viewDashboard(Database& db, int currentUserID) {
    ReportPeriod currentPeriod = ReportPeriod::ALL_TIME;
    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) return;
        BikeDashboardStats fleet;
        if (!Util::runQuery(fleet, "Failed to load fleet stats", Query::getBikeDashboardStats, db, true, 0, false, true, false)) return;
        ReportData data;
        if (!Util::runQuery(data, "Failed to generate report", Query::generateReport, db, currentPeriod)) return;

        string marginText = "N/A";
        if (data.grossRevenue > 0.0001) {
            double margin = (data.netProfit / data.grossRevenue) * 100.0;
            marginText = (margin >= 0.05 ? "+" : "") + Util::formatNumber(margin, 1) + "%";
        }
        bool isLoss = (data.netProfit <= -0.005);

        string body =
            "  Period: " + colorText(COLOR_CYAN, "[" + data.periodLabel + "]")
            + " | Generated: " + colorText(COLOR_DIM, data.generatedAt) + "\n"
            + string(86, '-') + "\n"
            + "    Revenue: " + colorText(COLOR_GREEN, "RM " + Util::formatNumber(data.grossRevenue))
            + " (" + to_string(data.completedTrips) + " trips, " + to_string(data.totalTripMinutes) + "m)  |  "
            + "Cost: " + colorText(COLOR_RED, "-RM " + Util::formatNumber(data.repairCosts))
            + " (" + to_string(data.completedRepairs) + " fixes"
            + (data.ongoingRepairs > 0 ? (", " + colorText(COLOR_ORANGE, to_string(data.ongoingRepairs) + " open")) : "") + ")\n"
            + "    Net Profit: "
            + colorText(isLoss ? COLOR_RED : COLOR_GREEN,
                        string(isLoss ? "-RM " : "RM ")
                        + Util::formatNumber(data.netProfit < 0.0 ? -data.netProfit : data.netProfit)
                        + " (" + marginText + ")") + "\n\n";

        // Time-series vertical axis graph (Revenue vs. Maintenance)
        static constexpr int CHART_ROWS = 6;
        static constexpr int SLOT_WIDTH = 9;
        double maxAmount = 0.0;
        for (int index = 0; index < data.trendCount; ++index) {
            if (data.trend[index].revenue > maxAmount) maxAmount = data.trend[index].revenue;
            if (data.trend[index].repairCost > maxAmount) maxAmount = data.trend[index].repairCost;
        }
        double rowStep = 10.0;
        if (maxAmount > 0.0) {
            double rawStep = maxAmount / CHART_ROWS;
            double magnitude = 1.0;
            while (rawStep > magnitude * 10.0) magnitude *= 10.0;
            while (rawStep < magnitude && magnitude > 0.1) magnitude /= 10.0;
            rowStep = (rawStep <= magnitude) ? magnitude
                    : ((rawStep <= magnitude * 2.0) ? magnitude * 2.0
                       : ((rawStep <= magnitude * 5.0) ? magnitude * 5.0 : magnitude * 10.0));
        }

        body += "  " + colorText(COLOR_BOLD, "FINANCIAL TREND") + " (" + data.trendSubtitle + ")   "
              + colorText(COLOR_GREEN, "■") + " Revenue  " + colorText(COLOR_RED, "■") + " Maintenance\n";
        for (int row = CHART_ROWS; row >= 1; --row) {
            bool showGrid = (row % 2 == 0);
            string gap = showGrid ? colorText(COLOR_DIM, "·") : " ";
            string edgePad = showGrid ? colorText(COLOR_DIM, "··") : "  ";
            body += "  " + colorText(COLOR_DIM, "RM " + Util::pad(Util::formatNumber(rowStep * row, rowStep < 1.0 ? 1 : 0), 6, true) + " ┤");
            for (int index = 0; index < data.trendCount; ++index) {
                body += edgePad
                      + renderBarCell(data.trend[index].revenue, rowStep, row, COLOR_GREEN, showGrid)
                      + gap
                      + renderBarCell(data.trend[index].repairCost, rowStep, row, COLOR_RED, showGrid)
                      + edgePad;
            }
            body += "\n";
        }
        body += "  " + colorText(COLOR_DIM, "RM " + Util::pad("0", 6, true) + " └" + repeatSymbol("────┴────", data.trendCount) + "─>") + "\n             ";
        for (int index = 0; index < data.trendCount; ++index) {
            string label = Util::truncateUtf8(data.trend[index].label, SLOT_WIDTH);
            int padding = SLOT_WIDTH - static_cast<int>(Util::utf8Length(label));
            body += string(static_cast<size_t>(padding / 2), ' ') + label + string(static_cast<size_t>(padding - padding / 2), ' ');
        }
        body += "\n";
        if (maxAmount <= 0.0) {
            body += "             " + colorText(COLOR_DIM, "(No completed rentals or repairs recorded in this window)") + "\n";
        }
        body += "\n";

        // Top 5 bike models horizontal ranked bar chart
        body += "  " + colorText(COLOR_BOLD, "TOP BIKE MODELS") + " (By Trips in Period)\n";
        if (data.popularModelCount == 0) {
            body += "    " + colorText(COLOR_DIM, "(No completed rentals recorded in this period)") + "\n";
        } else {
            static constexpr int MAX_BAR_WIDTH = 26;
            static const char* rankColors[5] = { COLOR_YELLOW, COLOR_GREEN, COLOR_ORANGE, COLOR_CYAN, COLOR_CYAN };
            int maxTrips = (data.popularModels[0].trips > 0) ? data.popularModels[0].trips : 1;
            for (int index = 0; index < data.popularModelCount; ++index) {
                const ReportData::ModelTripStat& model = data.popularModels[index];
                int filled = static_cast<int>((model.trips * static_cast<double>(MAX_BAR_WIDTH)) / maxTrips + 0.5);
                if (model.trips > 0 && filled < 1) filled = 1;
                if (filled > MAX_BAR_WIDTH) filled = MAX_BAR_WIDTH;
                body += "    " + colorText(rankColors[index], to_string(index + 1) + ".") + " "
                      + Util::pad(Util::truncateUtf8(model.modelName, 19), 20) + " "
                      + colorText(rankColors[index], repeatSymbol("█", filled))
                      + colorText(COLOR_DIM, repeatSymbol("░", MAX_BAR_WIDTH - filled)) + "  "
                      + Util::pad(to_string(model.trips), 3, true) + " trip(s)  "
                      + colorText(COLOR_GREEN, "RM " + Util::pad(Util::formatNumber(model.revenue), 8, true)) + "\n";
            }
        }
        body += "\n";

        // Fleet health & user demographics stacked bars
        int dockedBikes = fleet.availableCount + fleet.lowBatteryCount + fleet.chargingCount + fleet.damagedCount + fleet.repairCount;
        int dockUsagePercent = percentOf(dockedBikes, fleet.totalCapacity);
        const StackedSegment fleetSegments[8] = {
            { "Avail",    fleet.availableCount,  COLOR_GREEN,  "█" }, { "In Use",  fleet.inUseCount,      COLOR_CYAN,   "█" },
            { "Low Bat",  fleet.lowBatteryCount, COLOR_YELLOW, "█" }, { "Charge",  fleet.chargingCount,   COLOR_ORANGE, "█" },
            { "Damaged",  fleet.damagedCount,    COLOR_RED,    "█" }, { "Repair",  fleet.repairCount,     COLOR_ORANGE, "▓" },
            { "Stolen",   fleet.stolenCount,     COLOR_RED,    "░" }, { "Disposed",fleet.disposedCount,   COLOR_DIM,    "░" }
        };
        body += renderStackedSection(
            "  " + colorText(COLOR_BOLD, "FLEET HEALTH")
            + " (" + to_string(fleet.totalBikes) + " active across " + to_string(fleet.totalLocations) + " stations | Docks: "
            + colorText((dockUsagePercent >= 90) ? COLOR_RED : ((dockUsagePercent >= 70) ? COLOR_YELLOW : COLOR_GREEN),
                        to_string(dockedBikes) + "/" + to_string(fleet.totalCapacity) + " (" + to_string(dockUsagePercent) + "%)") + ")",
            fleetSegments, 8, fleet.totalBikes + fleet.stolenCount + fleet.disposedCount) + "\n";

        const StackedSegment userSegments[4] = {
            { "Student", fleet.studentCount,    COLOR_GREEN,  "█" }, { "Public", fleet.nonStudentCount, COLOR_YELLOW, "█" },
            { "Staff",   fleet.staffCount,      COLOR_ORANGE, "█" }, { "Admin",  fleet.adminCount,      COLOR_CYAN,   "█" }
        };
        body += renderStackedSection(
            "  " + colorText(COLOR_BOLD, "USER DEMOGRAPHICS") + " (" + to_string(fleet.activeUsers) + " active users)",
            userSegments, 4, fleet.activeUsers);

        const string options[] = { "All-Time", "Today", "7 Days", "30 Days", "Back" };
        int choice = Util::selectMenu("System Analytics & Reports", options, 86, body, true);
        if (choice == 5) return;
        currentPeriod = static_cast<ReportPeriod>(choice);
    }
}
