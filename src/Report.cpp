#include "Report.h"
#include "Query.h"
#include "Util.h"

using namespace std;

static constexpr const char *COLOR_RESET = "\033[0m", *COLOR_BOLD = "\033[1m", *COLOR_DIM = "\033[90m",
                            *COLOR_GREEN = "\033[92m", *COLOR_RED = "\033[91m", *COLOR_YELLOW = "\033[93m",
                            *COLOR_ORANGE = "\033[38;5;208m", *COLOR_CYAN = "\033[96m";

struct StackedSegment {
    const char *label, *color, *symbol;
    int count;
};

static string colorText(const char* color, const string& text) {
    return string(color) + text + COLOR_RESET;
}

static string repeatSymbol(const char* symbol, int count) {
    string output;
    for (int index = 0; index < count; ++index)
        output += symbol;
    return output;
}

static string renderBarCell(double value, double rowStep, int rowNumber) {
    if (int row = (rowNumber < 0 ? -rowNumber : rowNumber); value >= (row - 0.25) * rowStep) return colorText(rowNumber < 0 ? COLOR_RED : COLOR_GREEN, "██");
    else if (value >= (row - 0.75) * rowStep || (row == 1 && value > 0.0)) return colorText(rowNumber < 0 ? COLOR_RED : COLOR_GREEN, "▄▄");
    return (rowNumber % 2 == 0) ? colorText(COLOR_DIM, "··") : "  ";
}

static string renderStackedSection(const string& headerLine, initializer_list<StackedSegment> segments) {
    static constexpr int BAR_WIDTH = 74;
    const StackedSegment* segmentList = segments.begin();
    int segmentCount = static_cast<int>(segments.size()), totalCount = 0;
    for (const StackedSegment& segment : segments) totalCount += segment.count;
    string section = headerLine + "\n    [";
    if (totalCount <= 0) section += colorText(COLOR_DIM, repeatSymbol("░", BAR_WIDTH));
    else {
        int widths[8] = {}, usedWidth = 0;
        for (int index = 0; index < segmentCount; ++index)
            if (segmentList[index].count > 0)
                usedWidth += (widths[index] = (segmentList[index].count * 2.0 * BAR_WIDTH < totalCount) ? 1 : static_cast<int>((segmentList[index].count * static_cast<double>(BAR_WIDTH)) / totalCount + 0.5));
        while (usedWidth != BAR_WIDTH) {
            int chosen = -1, delta = (usedWidth > BAR_WIDTH) ? -1 : 1, bestMetric = (delta < 0);
            for (int index = 0; index < segmentCount; ++index)
                if (int metric = (delta < 0) ? widths[index] : segmentList[index].count; metric > bestMetric) {
                    chosen = index;
                    bestMetric = metric;
                }
            if (chosen < 0) break;
            widths[chosen] += delta;
            usedWidth += delta;
        }
        for (int index = 0; index < segmentCount; ++index)
            if (widths[index] > 0) section += colorText(segmentList[index].color, repeatSymbol(segmentList[index].symbol, widths[index]));
    }
    section += "]\n";
    for (int index = 0; index < segmentCount; ++index)
        section += (index % 4 == 0 ? "    " : " ") + colorText(segmentList[index].color, segmentList[index].symbol) + " "
                 + Util::pad(string(segmentList[index].label) + ": " + to_string(segmentList[index].count)
                             + (totalCount > 0 ? (" (" + to_string(Util::percentOf(segmentList[index].count, totalCount)) + "%)") : ""),
                             (index % 4 == 3) ? 16 : 18)
                 + ((index % 4 == 3 || index + 1 == segmentCount) ? "\n" : "");
    return section;
}

static string buildReportBody(int period) {
    struct PeriodSpec {
        const char *label, *cutoffSql, *trendSubtitle, *bucketPrefix, *bucketSuffix;
        int trendCount;
    };
    static const PeriodSpec specs[] = {
        { "All-Time",     "",                                     "6-Month Financial Trend",  "",                              "))",            6 },
        { "Today",        "CURDATE()",                            "Today (4-Hour Intervals)", "LEAST(5, HOUR(",                ") DIV 4)",      6 },
        { "Past 7 Days",  "DATE_SUB(CURDATE(), INTERVAL 6 DAY)",  "Past 7 Days (Daily)",      "6 - DATEDIFF(CURDATE(), DATE(", "))",            7 },
        { "Past 30 Days", "DATE_SUB(CURDATE(), INTERVAL 29 DAY)", "Past 30 Days (Weekly)",    "4 - (DATEDIFF(CURDATE(), DATE(", ")) DIV 7)",    5 }
    };
    const auto& spec = specs[--period];

    string cutoff = spec.cutoffSql, repairFixedCondition = "rep.DateFixed IS NOT NULL" + (cutoff.empty() ? "" : (" AND rep.DateFixed >= " + cutoff)),
           rentalPricingCore = string("GREATEST(1, (TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime) + 59) DIV 60) AS BillableMinutes, ")
                             + Query::effectiveRateSql + " AS HourlyRate, " + Query::payBasisPointsSql + " AS PayBasisPoints "
                             + Query::rentalPricingJoinSql + (cutoff.empty() ? "WHERE r.EndTime IS NOT NULL" : ("WHERE r.EndTime >= " + cutoff)) + " AND r.IsStolen = 0",
           bucketPrefix = spec.bucketPrefix, trendLabels[7];
    double grossRevenue = 0.0, trendRevenue[7] = {}, trendRepairCost[7] = {}, maxAmount = 0.0, rowStep = 10.0;
    long long completedTrips = 0, totalTripMinutes = 0;

    mysqlpp::StoreQueryResult fleetResult = Query::getBikeDashboardStats();
    const mysqlpp::Row& fleet = fleetResult[0];
    mysqlpp::StoreQueryResult modelResult = Database::query(
        "SELECT ModelName, COUNT(*) AS Trips, SUM(BillableMinutes) AS TotalMinutes, SUM(" + string(Query::billedAmountSql) + R"() AS Revenue
        FROM (SELECT m.ModelID, m.ModelName, )" + rentalPricingCore + ") trips GROUP BY ModelID, ModelName ORDER BY Trips DESC, Revenue DESC;");
    for (const mysqlpp::Row& row : modelResult) {
        completedTrips += static_cast<long long>(row["Trips"]);
        totalTripMinutes += static_cast<long long>(row["TotalMinutes"]);
        grossRevenue += static_cast<double>(row["Revenue"]);
    }

    mysqlpp::StoreQueryResult queryResult = Database::query(
        "SELECT COALESCE(SUM(CASE WHEN " + repairFixedCondition + " THEN rep.RepairCost ELSE 0 END), 0.00) AS TotalCost, "
        "COUNT((" + repairFixedCondition + ") OR NULL) AS TotalCount, COUNT((rep.DateFixed IS NULL) OR NULL) AS OngoingCount, "
        "DATE_FORMAT(NOW(), '%Y-%m-%d %H:%i:%s') AS GeneratedAt FROM REPAIR rep"
        + (cutoff.empty() ? "" : (" WHERE rep.DateFixed IS NULL OR rep.DateFixed >= " + cutoff)) + ";");
    double repairCosts = static_cast<double>(queryResult[0]["TotalCost"]), netProfit = grossRevenue - repairCosts,
           margin = (grossRevenue > 0.0001) ? (netProfit / grossRevenue) * 100.0 : 0.0;
    int ongoingRepairs = queryResult[0]["OngoingCount"];
    bool isLoss = (netProfit <= -0.005);

    string body =
        "  Period: " + colorText(COLOR_CYAN, "[" + string(spec.label) + "]")
        + " | Generated: " + colorText(COLOR_DIM, string(queryResult[0]["GeneratedAt"])) + "\n" + string(86, '-') + "\n"
        + "    Revenue: " + colorText(COLOR_GREEN, "RM " + Util::formatNumber(grossRevenue))
        + " (" + to_string(completedTrips) + " trips, " + to_string(totalTripMinutes) + "m)  |  "
        + "Cost: " + colorText(COLOR_RED, "-RM " + Util::formatNumber(repairCosts))
        + " (" + string(queryResult[0]["TotalCount"]) + " fixes"
        + (ongoingRepairs > 0 ? (", " + colorText(COLOR_ORANGE, to_string(ongoingRepairs) + " open")) : "") + ")\n"
        + "    Net Profit: " + colorText(isLoss ? COLOR_RED : COLOR_GREEN,
            string(isLoss ? "-RM " : "RM ") + Util::formatNumber(netProfit < 0.0 ? -netProfit : netProfit)
            + " (" + (grossRevenue > 0.0001 ? ((margin >= 0.05 ? "+" : "") + Util::formatNumber(margin, 1) + "%") : "N/A") + ")") + "\n\n";

    if (period == 0 || period == 2) {
        string labelSql = "SELECT ";
        for (int index = 0; index < spec.trendCount; ++index)
            labelSql += (index > 0 ? ", " : "") + ((period == 0)
                ? ("DATE_FORMAT(DATE_SUB(anchor, INTERVAL " + to_string(5 - index) + " MONTH), '%b %y')")
                : ("DATE_FORMAT(DATE_SUB(CURDATE(), INTERVAL " + to_string(6 - index) + " DAY), '%d/%m')"));
        if (period == 0)
            labelSql += R"(, EXTRACT(YEAR_MONTH FROM anchor) AS AnchorYearMonth FROM (
                        SELECT STR_TO_DATE(DATE_FORMAT(COALESCE(MAX(ActivityDate), CURDATE()), '%Y-%m-01'), '%Y-%m-%d') AS anchor FROM (
                        SELECT MAX(EndTime) AS ActivityDate FROM RENTAL WHERE EndTime IS NOT NULL AND IsStolen = 0
                        UNION ALL SELECT MAX(DateFixed) AS ActivityDate FROM REPAIR WHERE DateFixed IS NOT NULL) activity) bounds)";
        queryResult = Database::query(labelSql + ";");
        for (int index = 0; index < spec.trendCount; ++index)
            trendLabels[index] = string(queryResult[0][index]);
        if (period == 0) bucketPrefix = "5 - PERIOD_DIFF(" + string(queryResult[0]["AnchorYearMonth"]) + ", EXTRACT(YEAR_MONTH FROM ";
    } else {
        static const char* hourLabels[6] = { "00-04", "04-08", "08-12", "12-16", "16-20", "20-24" };
        for (int index = 0; index < spec.trendCount; ++index)
            trendLabels[index] = (period == 1) ? hourLabels[index] : ("Wk " + to_string(index + 1));
    }

    queryResult = Database::query(
        R"(SELECT BucketIndex, SUM(Rev) AS Revenue, SUM(Cost) AS RepairCost FROM (
        SELECT )" + bucketPrefix + "rt.EndTime" + spec.bucketSuffix + " AS BucketIndex, "
        + Query::billedAmountSql + R"( AS Rev, 0.00 AS Cost
        FROM (SELECT r.EndTime, )" + rentalPricingCore + R"() rt UNION ALL
        SELECT )" + bucketPrefix + "rep.DateFixed" + spec.bucketSuffix + R"( AS BucketIndex, 0.00 AS Rev, COALESCE(rep.RepairCost, 0.00) AS Cost
        FROM REPAIR rep WHERE )" + repairFixedCondition + R"() trendData
        WHERE BucketIndex >= 0 AND BucketIndex < )" + to_string(spec.trendCount) + " GROUP BY BucketIndex ORDER BY BucketIndex ASC;");
    for (const mysqlpp::Row& row : queryResult) {
        int bucket = row["BucketIndex"];
        if ((trendRevenue[bucket] = static_cast<double>(row["Revenue"])) > maxAmount) maxAmount = trendRevenue[bucket];
        if ((trendRepairCost[bucket] = static_cast<double>(row["RepairCost"])) > maxAmount) maxAmount = trendRepairCost[bucket];
    }

    if (maxAmount > 0.0) {
        rowStep = maxAmount / 6;
        double magnitude = 0.1;
        while (rowStep > magnitude * 10.0) magnitude *= 10.0;
        rowStep = (rowStep <= magnitude) ? magnitude : ((rowStep <= magnitude * 2.0) ? magnitude * 2.0 : ((rowStep <= magnitude * 5.0) ? magnitude * 5.0 : magnitude * 10.0));
    }

    body += "  " + colorText(COLOR_BOLD, "FINANCIAL TREND") + " (" + spec.trendSubtitle + ")   "
          + colorText(COLOR_GREEN, "■") + " Revenue  " + colorText(COLOR_RED, "■") + " Maintenance\n";
    for (int row = 6; row >= 1; --row) {
        bool showGrid = (row % 2 == 0);
        string edgePad = showGrid ? colorText(COLOR_DIM, "··") : "  ";
        body += "  " + colorText(COLOR_DIM, "RM " + Util::pad(Util::formatNumber(rowStep * row, rowStep < 1.0 ? 1 : 0), -6) + " ┤");
        for (int index = 0; index < spec.trendCount; ++index)
            body += edgePad + renderBarCell(trendRevenue[index], rowStep, row)
                  + (showGrid ? colorText(COLOR_DIM, "·") : " ")
                  + renderBarCell(trendRepairCost[index], rowStep, -row) + edgePad;
        body += "\n";
    }
    body += "  " + colorText(COLOR_DIM, "RM " + Util::pad("0", -6) + " └" + repeatSymbol("────┴────", spec.trendCount) + "─>") + "\n             ";
    for (int index = 0; index < spec.trendCount; ++index)
        body += Util::pad(Util::pad(trendLabels[index], -((9 + Util::utf8Length(trendLabels[index])) / 2)), 9);
    body += "\n" + (maxAmount <= 0.0 ? ("             " + colorText(COLOR_DIM, "(No completed rentals or repairs recorded in this window)") + "\n") : "") + "\n"
          + "  " + colorText(COLOR_BOLD, "TOP BIKE MODELS") + " (By Trips in Period)\n";
    if (modelResult.empty()) body += "    " + colorText(COLOR_DIM, "(No completed rentals recorded in this period)") + "\n";
    else {
        static const char* rankColors[5] = { COLOR_YELLOW, COLOR_GREEN, COLOR_ORANGE, COLOR_CYAN, COLOR_CYAN };
        int topTrips = modelResult[0]["Trips"];
        for (int index = 0; index < static_cast<int>(modelResult.size()) && index < 5; ++index) {
            int trips = modelResult[index]["Trips"], filled = (trips * 52 < topTrips) ? 1 : static_cast<int>((trips * 26.0) / topTrips + 0.5);
            body += "    " + colorText(rankColors[index], to_string(index + 1) + ".") + " "
                  + Util::pad(Util::truncateUtf8(string(modelResult[index]["ModelName"]), 19), 20) + " "
                  + colorText(rankColors[index], repeatSymbol("█", filled)) + colorText(COLOR_DIM, repeatSymbol("░", 26 - filled)) + "  "
                  + Util::pad(to_string(trips), -3) + " trip(s)  " + colorText(COLOR_GREEN, "RM " + Util::pad(Util::formatNumber(static_cast<double>(modelResult[index]["Revenue"])), -8)) + "\n";
        }
    }
    int totalBikes = fleet["TotalBikes"], dockedBikes = totalBikes - static_cast<int>(fleet["InUseCount"]),
        totalCapacity = fleet["TotalCapacity"], dockUsagePercent = Util::percentOf(dockedBikes, totalCapacity);
    return body + "\n" + renderStackedSection(
        "  " + colorText(COLOR_BOLD, "FLEET HEALTH") + " (" + to_string(totalBikes) + " active across " + string(fleet["TotalLocations"]) + " stations | Docks: "
        + colorText((dockUsagePercent >= 90) ? COLOR_RED : ((dockUsagePercent >= 70) ? COLOR_YELLOW : COLOR_GREEN),
                    to_string(dockedBikes) + "/" + to_string(totalCapacity) + " (" + to_string(dockUsagePercent) + "%)") + ")",
        { { "Avail", COLOR_GREEN, "█", static_cast<int>(fleet["AvailableCount"]) }, { "In Use", COLOR_CYAN, "█", static_cast<int>(fleet["InUseCount"]) },
          { "Low Bat", COLOR_YELLOW, "█", static_cast<int>(fleet["LowBatteryCount"]) }, { "Charge", COLOR_ORANGE, "█", static_cast<int>(fleet["ChargingCount"]) },
          { "Damaged", COLOR_RED, "█", static_cast<int>(fleet["DamagedCount"]) }, { "Repair", COLOR_ORANGE, "▓", static_cast<int>(fleet["RepairCount"]) },
          { "Stolen", COLOR_RED, "░", static_cast<int>(fleet["StolenCount"]) }, { "Disposed", COLOR_DIM, "░", static_cast<int>(fleet["DisposedCount"]) } }) + "\n"
      + renderStackedSection("  " + colorText(COLOR_BOLD, "USER DEMOGRAPHICS") + " (" + string(fleet["ActiveUsers"]) + " active users)",
        { { "Student", COLOR_GREEN, "█", static_cast<int>(fleet["StudentCount"]) }, { "Public", COLOR_YELLOW, "█", static_cast<int>(fleet["NonStudentCount"]) },
          { "Staff", COLOR_ORANGE, "█", static_cast<int>(fleet["StaffCount"]) }, { "Admin", COLOR_CYAN, "█", static_cast<int>(fleet["AdminCount"]) } });
}

void Report::viewDashboard() {
    string body;
    for (int period = 1; period != 0 && verifySession('A') && runQuery<true>(body, "Failed to generate report", buildReportBody, period); )
        period = Util::selectMenu("System Analytics & Reports", { "All-Time", "Today", "7 Days", "30 Days" }, -86, body);
}
