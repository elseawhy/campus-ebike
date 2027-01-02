#include "Report.h"
#include "Query.h"
#include "Util.h"

using namespace std;

struct StackedSegment {
    const char *label, *color, *symbol;
    int count;
};

static string repeatSymbol(const char* symbol, int count) {
    string output;
    if (count > 0) output.reserve(static_cast<size_t>(count) * char_traits<char>::length(symbol));
    while (count-- > 0) output += symbol;
    return output;
}

static string renderBarCell(double value, double rowStep, int row, const char* color, const string& emptyCell) {
    if (value >= (row - 0.25) * rowStep) return Util::colorText(color, "██");
    return (value >= (row - 0.75) * rowStep || (row == 1 && value > 0.0)) ? Util::colorText(color, "▄▄") : emptyCell;
}

static string renderStackedSection(const string& headerLine, initializer_list<StackedSegment> segments) {
    const StackedSegment* segmentList = segments.begin();
    int barWidth = 74, segmentCount = static_cast<int>(segments.size()), totalCount = 0;
    for (const StackedSegment& segment : segments) totalCount += segment.count;

    string section = headerLine + "\n    [";
    if (totalCount <= 0) section += Util::colorText(Util::COLOR_DIM, repeatSymbol("░", barWidth));
    else {
        int widths[8] = {}, usedWidth = 0;
        for (int index = 0; index < segmentCount; ++index)
            if (segmentList[index].count > 0)
                usedWidth += (widths[index] = (segmentList[index].count * 2 * barWidth < totalCount) ? 1 : static_cast<int>((segmentList[index].count * static_cast<double>(barWidth)) / totalCount + 0.5));

        while (usedWidth != barWidth) {
            int chosen = -1, delta = (usedWidth > barWidth) ? -1 : 1, bestMetric = (delta < 0);
            for (int index = 0; index < segmentCount; ++index) {
                int metric = (delta < 0) ? widths[index] : segmentList[index].count;
                if (metric > bestMetric) {
                    chosen = index;
                    bestMetric = metric;
                }
            }
            if (chosen < 0) break;
            widths[chosen] += delta;
            usedWidth += delta;
        }

        for (int index = 0; index < segmentCount; ++index)
            if (widths[index] > 0) section += Util::colorText(segmentList[index].color, repeatSymbol(segmentList[index].symbol, widths[index]));
    }
    section += "]\n";

    for (int index = 0; index < segmentCount; ++index)
        section += (index % 4 == 0 ? "    " : " ") + Util::colorText(segmentList[index].color, segmentList[index].symbol) + " "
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
    static constexpr PeriodSpec specs[] = {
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
           bucketPrefix = spec.bucketPrefix, maxActivity, trendLabels[7];
    double grossRevenue = 0.0, trendRevenue[7] = {}, trendRepairCost[7] = {}, maxAmount = 0.0, rowStep = 10.0, magnitude = 0.1;
    long long completedTrips = 0, totalTripMinutes = 0;

    mysqlpp::Row fleet = Query::getBikeDashboardStats()[0];
    mysqlpp::StoreQueryResult modelResult = Database::query(
        "SELECT ModelName, COUNT(*) AS Trips, SUM(BillableMinutes) AS TotalMinutes, SUM(" + string(Query::billedAmountSql) + R"() AS Revenue, MAX(EndTime) AS LastEnd
        FROM (SELECT m.ModelID, m.ModelName, r.EndTime, )" + rentalPricingCore + ") trips GROUP BY ModelID, ModelName ORDER BY Trips DESC, Revenue DESC;");
    for (const mysqlpp::Row& row : modelResult) {
        completedTrips += static_cast<long long>(row["Trips"]);
        totalTripMinutes += static_cast<long long>(row["TotalMinutes"]);
        grossRevenue += static_cast<double>(row["Revenue"]);
        if (!row["LastEnd"].is_null() && maxActivity < row["LastEnd"].c_str()) maxActivity = row["LastEnd"].c_str();
    }

    mysqlpp::Row repairRow = Database::query(
        "SELECT COALESCE(SUM(CASE WHEN " + repairFixedCondition + " THEN rep.RepairCost ELSE 0 END), 0.00) AS TotalCost, "
        "COUNT((" + repairFixedCondition + ") OR NULL) AS TotalCount, COUNT((rep.DateFixed IS NULL) OR NULL) AS OngoingCount, "
        "DATE_FORMAT(NOW(), '%Y-%m-%d %H:%i:%s') AS GeneratedAt, MAX(rep.DateFixed) AS LastFix FROM REPAIR rep"
        + (cutoff.empty() ? "" : (" WHERE rep.DateFixed IS NULL OR rep.DateFixed >= " + cutoff)) + ";")[0];
    if (!repairRow["LastFix"].is_null() && maxActivity < repairRow["LastFix"].c_str()) maxActivity = repairRow["LastFix"].c_str();
    double repairCosts = static_cast<double>(repairRow["TotalCost"]), netProfit = grossRevenue - repairCosts,
           margin = (grossRevenue > 0.0001) ? (netProfit / grossRevenue) * 100.0 : 0.0;
    bool isLoss = (netProfit <= -0.005);

    string generatedAt(repairRow["GeneratedAt"]), body =
        "  Period: " + Util::colorText(Util::COLOR_CYAN, "[" + string(spec.label) + "]")
        + " | Generated: " + Util::colorText(Util::COLOR_DIM, generatedAt) + "\n" + string(86, '-') + "\n"
        + "    Revenue: " + Util::colorText(Util::COLOR_GREEN, "RM " + Util::formatNumber(grossRevenue))
        + " (" + to_string(completedTrips) + " trips, " + to_string(totalTripMinutes) + "m)  |  "
        + "Cost: " + Util::colorText(Util::COLOR_RED, "-RM " + Util::formatNumber(repairCosts))
        + " (" + string(repairRow["TotalCount"]) + " fixes"
        + (static_cast<int>(repairRow["OngoingCount"]) > 0 ? (", " + Util::colorText(Util::COLOR_ORANGE, string(repairRow["OngoingCount"]) + " open")) : "") + ")\n"
        + "    Net Profit: " + Util::colorText(isLoss ? Util::COLOR_RED : Util::COLOR_GREEN,
            string(isLoss ? "-RM " : "RM ") + Util::formatNumber(netProfit < 0.0 ? -netProfit : netProfit)
            + " (" + (grossRevenue > 0.0001 ? ((margin >= 0.05 ? "+" : "") + Util::formatNumber(margin, 1) + "%") : "N/A") + ")") + "\n\n";

    if (period == 0 || period == 2) {
        const string& anchorDate = (period == 0 && !maxActivity.empty()) ? maxActivity : generatedAt;
        int year = stoi(anchorDate.substr(0, 4)), month = stoi(anchorDate.substr(5, 2)), day = stoi(anchorDate.substr(8, 2));
        if (period == 0) bucketPrefix = "5 - PERIOD_DIFF(" + to_string(year * 100 + month) + ", EXTRACT(YEAR_MONTH FROM ";
        for (int index = spec.trendCount - 1; index >= 0; --index) {
            static constexpr const char* monthNames[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
            trendLabels[index] = (period == 0)
                ? (string(monthNames[month - 1]) + (year % 100 < 10 ? " 0" : " ") + to_string(year % 100))
                : ((day < 10 ? "0" : "") + to_string(day) + "/" + (month < 10 ? "0" : "") + to_string(month));
            if (period == 0 || --day == 0) {
                month = (month == 1) ? 12 : (month - 1);
                year -= (month == 12);
                day = (month == 2) ? (28 + (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))) : (30 + ((month + (month > 7)) & 1));
            }
        }
    } else {
        static constexpr const char* hourLabels[6] = { "00-04", "04-08", "08-12", "12-16", "16-20", "20-24" };
        for (int index = 0; index < spec.trendCount; ++index)
            trendLabels[index] = (period == 1) ? hourLabels[index] : ("Wk " + to_string(index + 1));
    }

    mysqlpp::StoreQueryResult trendResult = Database::query(
        R"(SELECT BucketIndex, SUM(Rev) AS Revenue, SUM(Cost) AS RepairCost FROM (
        SELECT )" + bucketPrefix + "rt.EndTime" + spec.bucketSuffix + " AS BucketIndex, "
        + Query::billedAmountSql + R"( AS Rev, 0.00 AS Cost
        FROM (SELECT r.EndTime, )" + rentalPricingCore + R"() rt UNION ALL
        SELECT )" + bucketPrefix + "rep.DateFixed" + spec.bucketSuffix + R"( AS BucketIndex, 0.00 AS Rev, COALESCE(rep.RepairCost, 0.00) AS Cost
        FROM REPAIR rep WHERE )" + repairFixedCondition + R"() trendData
        WHERE BucketIndex >= 0 AND BucketIndex < )" + to_string(spec.trendCount) + " GROUP BY BucketIndex ORDER BY BucketIndex ASC;");
    for (const mysqlpp::Row& row : trendResult) {
        int bucket = row["BucketIndex"];
        if ((trendRevenue[bucket] = static_cast<double>(row["Revenue"])) > maxAmount) maxAmount = trendRevenue[bucket];
        if ((trendRepairCost[bucket] = static_cast<double>(row["RepairCost"])) > maxAmount) maxAmount = trendRepairCost[bucket];
    }

    if (maxAmount > 0.0) {
        rowStep = maxAmount / 6;
        while (rowStep > magnitude * 10.0) magnitude *= 10.0;
        rowStep = (rowStep <= magnitude) ? magnitude : ((rowStep <= magnitude * 2.0) ? magnitude * 2.0 : ((rowStep <= magnitude * 5.0) ? magnitude * 5.0 : magnitude * 10.0));
    }

    body += "  " + Util::colorText(Util::COLOR_BOLD, "FINANCIAL TREND") + " (" + spec.trendSubtitle + ")   "
          + Util::colorText(Util::COLOR_GREEN, "■") + " Revenue  " + Util::colorText(Util::COLOR_RED, "■") + " Maintenance\n";
    for (int row = 6; row >= 1; --row) {
        string edgePad = (row % 2 == 0) ? Util::colorText(Util::COLOR_DIM, "··") : "  ", midPad = (row % 2 == 0) ? Util::colorText(Util::COLOR_DIM, "·") : " ";
        body += "  " + Util::colorText(Util::COLOR_DIM, "RM " + Util::pad(Util::formatNumber(rowStep * row, rowStep < 1.0 ? 1 : 0), -6) + " ┤");
        for (int index = 0; index < spec.trendCount; ++index)
            body += edgePad + renderBarCell(trendRevenue[index], rowStep, row, Util::COLOR_GREEN, edgePad)
                  + midPad + renderBarCell(trendRepairCost[index], rowStep, row, Util::COLOR_RED, edgePad) + edgePad;
        body += "\n";
    }
    body += "  " + Util::colorText(Util::COLOR_DIM, "RM " + Util::pad("0", -6) + " └" + repeatSymbol("────┴────", spec.trendCount) + "─>") + "\n             ";
    for (int index = 0; index < spec.trendCount; ++index)
        body += Util::pad(Util::pad(trendLabels[index], -((9 + static_cast<int>(trendLabels[index].length())) / 2)), 9);
    body += "\n" + (maxAmount <= 0.0 ? ("             " + Util::colorText(Util::COLOR_DIM, "(No completed rentals or repairs recorded in this window)") + "\n") : "") + "\n"
          + "  " + Util::colorText(Util::COLOR_BOLD, "TOP BIKE MODELS") + " (By Trips in Period)\n";
    if (modelResult.empty()) body += "    " + Util::colorText(Util::COLOR_DIM, "(No completed rentals recorded in this period)") + "\n";
    else {
        static constexpr const char* rankColors[5] = { Util::COLOR_YELLOW, Util::COLOR_GREEN, Util::COLOR_ORANGE, Util::COLOR_CYAN, Util::COLOR_CYAN };
        for (int index = 0, topTrips = modelResult[0]["Trips"]; index < static_cast<int>(modelResult.size()) && index < 5; ++index) {
            int trips = modelResult[index]["Trips"], filled = (trips * 52 < topTrips) ? 1 : static_cast<int>((trips * 26.0) / topTrips + 0.5);
            body += "    " + Util::colorText(rankColors[index], to_string(index + 1) + ".") + " "
                  + Util::pad(Util::truncateUtf8(string(modelResult[index]["ModelName"]), 19), 20) + " "
                  + Util::colorText(rankColors[index], repeatSymbol("█", filled)) + Util::colorText(Util::COLOR_DIM, repeatSymbol("░", 26 - filled)) + "  "
                  + Util::pad(to_string(trips), -3) + " trip(s)  " + Util::colorText(Util::COLOR_GREEN, "RM " + Util::pad(Util::formatNumber(static_cast<double>(modelResult[index]["Revenue"])), -8)) + "\n";
        }
    }

    int totalBikes = fleet["TotalBikes"], dockedBikes = totalBikes - static_cast<int>(fleet["InUseCount"]),
        totalCapacity = fleet["TotalCapacity"], dockUsagePercent = Util::percentOf(dockedBikes, totalCapacity);
    return body + "\n" + renderStackedSection(
        "  " + Util::colorText(Util::COLOR_BOLD, "FLEET HEALTH") + " (" + to_string(totalBikes) + " active across " + string(fleet["TotalLocations"]) + " stations | Docks: "
        + Util::colorText((dockUsagePercent >= 90) ? Util::COLOR_RED : ((dockUsagePercent >= 70) ? Util::COLOR_YELLOW : Util::COLOR_GREEN),
                    to_string(dockedBikes) + "/" + to_string(totalCapacity) + " (" + to_string(dockUsagePercent) + "%)") + ")",
        { { "Avail", Util::COLOR_GREEN, "█", static_cast<int>(fleet["AvailableCount"]) }, { "In Use", Util::COLOR_CYAN, "█", static_cast<int>(fleet["InUseCount"]) },
          { "Low Bat", Util::COLOR_YELLOW, "█", static_cast<int>(fleet["LowBatteryCount"]) }, { "Charge", Util::COLOR_ORANGE, "█", static_cast<int>(fleet["ChargingCount"]) },
          { "Damaged", Util::COLOR_RED, "█", static_cast<int>(fleet["DamagedCount"]) }, { "Repair", Util::COLOR_ORANGE, "▓", static_cast<int>(fleet["RepairCount"]) },
          { "Stolen", Util::COLOR_RED, "░", static_cast<int>(fleet["StolenCount"]) }, { "Disposed", Util::COLOR_DIM, "░", static_cast<int>(fleet["DisposedCount"]) } }) + "\n"
      + renderStackedSection("  " + Util::colorText(Util::COLOR_BOLD, "USER DEMOGRAPHICS") + " (" + string(fleet["ActiveUsers"]) + " active users)",
        { { "Student", Util::COLOR_GREEN, "█", static_cast<int>(fleet["StudentCount"]) }, { "Public", Util::COLOR_YELLOW, "█", static_cast<int>(fleet["NonStudentCount"]) },
          { "Staff", Util::COLOR_ORANGE, "█", static_cast<int>(fleet["StaffCount"]) }, { "Admin", Util::COLOR_CYAN, "█", static_cast<int>(fleet["AdminCount"]) } });
}

void Report::viewDashboard() {
    string body;
    for (int period = 1; period != 0 && verifySession('A') && runQuery<true>(body, "Failed to generate report", buildReportBody, period); )
        period = Util::selectMenu("System Analytics & Reports", { { 1, "All-Time" }, { 2, "Today" }, { 3, "7 Days" }, { 4, "30 Days" } }, -86, body);
}
