#include "query/Query.h"
#include "Settings.h"

using namespace std;

// Gather financial, model-popularity, maintenance, fleet, and user analytics for the chosen report period
ReportData Query::generateReport(Database& db, ReportPeriod period) {
    ReportData data;
    data.period = period;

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
    string repairDateFilter = dateCutoff.empty()
        ? ""
        : (" AND (rep.DateFixed >= " + dateCutoff + " OR (rep.DateFixed IS NULL AND rep.DateReported >= " + dateCutoff + "))");

    try {
        // 1. Completed Rentals & Revenue (aggregated by model in SQL)
        double studentMultiplier = 1.0 - (Settings::discount / 100.0);
        string billableMinutesSql = "GREATEST(1, FLOOR((TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime) + 59) / 60))";
        mysqlpp::Query modelQuery = db.getConnection().query(R"(
            SELECT m.ModelName,
                   COUNT(*) AS Trips,
                   SUM(%0) AS TotalMinutes,
                   SUM((%0 / 60.0) * COALESCE(rh.HourlyRate, 5.00) *
                       CASE WHEN u.Role = 'S' THEN %1 ELSE 1.0 END) AS Revenue
            FROM RENTAL r
            JOIN USER u ON r.UserID = u.UserID
            JOIN BIKE b ON r.BikeID = b.BikeID
            JOIN MODEL m ON b.ModelID = m.ModelID
            LEFT JOIN RATE_HISTORY rh ON m.ModelID = rh.ModelID AND rh.EndDate IS NULL
            WHERE r.EndTime IS NOT NULL %2
            GROUP BY m.ModelName
            ORDER BY Trips DESC, Revenue DESC;
        )");
        modelQuery.parse();
        mysqlpp::StoreQueryResult modelResult = modelQuery.store(billableMinutesSql, studentMultiplier, rentalDateFilter);
        if (modelResult) {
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
        }

        // 2. Active Rentals & Maintenance Summary
        mysqlpp::Query summaryQuery = db.getConnection().query(R"(
            SELECT
                (SELECT COUNT(*) FROM RENTAL WHERE EndTime IS NULL) AS ActiveCount,
                COALESCE(SUM(CASE WHEN rep.DateFixed IS NOT NULL %0 THEN rep.RepairCost ELSE 0 END), 0.00) AS TotalCost,
                COUNT(CASE WHEN rep.DateFixed IS NOT NULL %0 THEN 1 END) AS TotalCount,
                COUNT(CASE WHEN rep.DateFixed IS NULL THEN 1 END) AS OngoingCount
            FROM REPAIR rep;
        )");
        summaryQuery.parse();
        mysqlpp::StoreQueryResult summaryResult = summaryQuery.store(repairDateFilter);
        if (summaryResult && !summaryResult.empty()) {
            data.activeRentals = static_cast<int>(summaryResult[0]["ActiveCount"]);
            data.repairCosts = static_cast<double>(summaryResult[0]["TotalCost"]);
            data.completedRepairs = static_cast<int>(summaryResult[0]["TotalCount"]);
            data.ongoingRepairs = static_cast<int>(summaryResult[0]["OngoingCount"]);
        }

        // 3. Net profit calculation
        data.netProfit = data.grossRevenue - data.repairCosts;

        // 4. Fleet Statistics
        BikeDashboardStats bikeStats = Query::getBikeDashboardStats(db);
        data.totalBikes = bikeStats.totalBikes;
        data.availableBikes = bikeStats.availableCount;
        data.inUseBikes = bikeStats.inUseCount;
        data.lowBatteryBikes = bikeStats.lowBatteryCount;
        data.chargingBikes = bikeStats.chargingCount;
        data.damagedBikes = bikeStats.damagedCount;
        data.underRepairBikes = bikeStats.repairCount;
        data.totalStations = bikeStats.totalLocations;
        data.totalCapacity = bikeStats.totalCapacity;

        // 5. User Demographics
        UserRoleCounts userCounts = Query::getUserRoleCounts(db);
        data.totalUsers = userCounts.totalUsers;
        data.studentCount = userCounts.studentCount;
        data.nonStudentCount = userCounts.nonStudentCount;
        data.staffCount = userCounts.staffCount;
        data.adminCount = userCounts.adminCount;

    } catch (const mysqlpp::Exception&) {
        // Fall back gracefully with partial/zeroed data on query error
    }

    return data;
}
