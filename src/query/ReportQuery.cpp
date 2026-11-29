#include "query/Query.h"
#include "Settings.h"

using namespace std;

// Gather financial, model-popularity, maintenance, fleet, and user analytics for the chosen report period
ReportData Query::generateReport(Database& db, ReportPeriod period) {
    ReportData data;

    string dateCutoff;
    switch (period) {
        case ReportPeriod::ALL_TIME:
            data.periodLabel = "All-Time";
            break;
        case ReportPeriod::TODAY:
            data.periodLabel = "Today";
            dateCutoff = "CURDATE()";
            break;
        case ReportPeriod::PAST_7_DAYS:
            data.periodLabel = "Past 7 Days";
            dateCutoff = "DATE_SUB(NOW(), INTERVAL 7 DAY)";
            break;
        case ReportPeriod::PAST_30_DAYS:
            data.periodLabel = "Past 30 Days";
            dateCutoff = "DATE_SUB(NOW(), INTERVAL 30 DAY)";
            break;
    }

    string rentalDateFilter = dateCutoff.empty() ? "" : (" AND r.StartTime >= " + dateCutoff);
    string repairDateFilter = dateCutoff.empty() ? "" : (" AND rep.DateFixed >= " + dateCutoff);

    try {
        // 1. Completed Rentals & Revenue (derived table satisfies MySQL ONLY_FULL_GROUP_BY)
        string modelSql =
            "SELECT ModelName, COUNT(*) AS Trips, SUM(BillableMinutes) AS TotalMinutes, "
            "SUM((BillableMinutes / 60.0) * EffectiveRate * DiscountFactor) AS Revenue "
            "FROM ("
            "SELECT m.ModelID, m.ModelName, " + billableMinutesSql("r.EndTime") + " AS BillableMinutes, "
            + effectiveRateSql() + " AS EffectiveRate, "
            "CASE WHEN u.Role = 'S' THEN " + to_string(Settings::applyDiscount(1.0, 'S')) + " ELSE 1.0 END AS DiscountFactor "
            "FROM RENTAL r JOIN USER u ON r.UserID = u.UserID "
            "JOIN BIKE b ON r.BikeID = b.BikeID JOIN MODEL m ON b.ModelID = m.ModelID "
            "WHERE r.EndTime IS NOT NULL" + rentalDateFilter +
            ") trips GROUP BY ModelID, ModelName ORDER BY Trips DESC, Revenue DESC;";

        mysqlpp::StoreQueryResult modelResult = db.getConnection().query(modelSql).store();
        for (size_t i = 0; i < modelResult.size(); ++i) {
            int trips = static_cast<int>(modelResult[i]["Trips"]);
            double revenue = static_cast<double>(modelResult[i]["Revenue"]);
            data.completedTrips += trips;
            data.totalTripMinutes += static_cast<int>(modelResult[i]["TotalMinutes"]);
            data.grossRevenue += revenue;
            if (data.popularModelCount < 5) {
                data.popularModels[data.popularModelCount++] = {
                    string(modelResult[i]["ModelName"]), trips, revenue
                };
            }
        }

        // 2. Active Rentals & Maintenance Summary
        mysqlpp::StoreQueryResult summaryResult = db.getConnection().query(
            "SELECT (SELECT COUNT(*) FROM RENTAL WHERE EndTime IS NULL) AS ActiveCount, "
            "COALESCE(SUM(CASE WHEN rep.DateFixed IS NOT NULL" + repairDateFilter + " THEN rep.RepairCost ELSE 0 END), 0.00) AS TotalCost, "
            "COUNT(CASE WHEN rep.DateFixed IS NOT NULL" + repairDateFilter + " THEN 1 END) AS TotalCount, "
            "COUNT(CASE WHEN rep.DateFixed IS NULL THEN 1 END) AS OngoingCount "
            "FROM REPAIR rep;"
        ).store();
        if (!summaryResult.empty()) {
            data.activeRentals = static_cast<int>(summaryResult[0]["ActiveCount"]);
            data.repairCosts = static_cast<double>(summaryResult[0]["TotalCost"]);
            data.completedRepairs = static_cast<int>(summaryResult[0]["TotalCount"]);
            data.ongoingRepairs = static_cast<int>(summaryResult[0]["OngoingCount"]);
        }

        data.netProfit = data.grossRevenue - data.repairCosts;
        data.fleet = Query::getBikeDashboardStats(db);
        data.users = Query::getUserRoleCounts(db);
    } catch (const mysqlpp::Exception&) {
        // Fall back gracefully with partial/zeroed data on query error
    }

    return data;
}
