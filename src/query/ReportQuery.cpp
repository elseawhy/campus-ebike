#include "query/Query.h"
#include "rental/RentalManagement.h"
#include <algorithm>
#include <map>

using namespace std;

static bool comparePopularModels(const ModelTripStat& first, const ModelTripStat& second) {
    if (first.trips != second.trips) {
        return first.trips > second.trips;
    }
    return first.revenue > second.revenue;
}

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
        mysqlpp::Query query = db.getConnection().query();

        // 1. Completed Rentals & Revenue
        query << "SELECT r.RentalID, r.UserID, u.Role, r.StartTime, r.EndTime, "
              << "       TIMESTAMPDIFF(SECOND, r.StartTime, r.EndTime) AS ElapsedSeconds, "
              << "       m.ModelName, "
              << "       COALESCE(rh.HourlyRate, 5.00) AS HourlyRate "
              << "FROM RENTAL r "
              << "JOIN USER u ON r.UserID = u.UserID "
              << "JOIN BIKE b ON r.BikeID = b.BikeID "
              << "JOIN MODEL m ON b.ModelID = m.ModelID "
              << "LEFT JOIN RATE_HISTORY rh ON m.ModelID = rh.ModelID AND rh.EndDate IS NULL "
              << "WHERE r.EndTime IS NOT NULL " << rentalDateFilter << ";";

        mysqlpp::StoreQueryResult rentalResult = query.store();

        map<string, ModelTripStat> modelMap;

        if (rentalResult) {
            data.completedTrips = static_cast<int>(rentalResult.size());
            for (size_t i = 0; i < rentalResult.size(); ++i) {
                RentalManagement::RentalCost cost = RentalManagement::calculateCost(
                    static_cast<long long>(rentalResult[i]["ElapsedSeconds"]),
                    static_cast<double>(rentalResult[i]["HourlyRate"]),
                    rentalResult[i]["Role"].at(0));
                data.totalTripMinutes += cost.billableMinutes;
                data.grossRevenue += cost.totalPayable;

                string modelName = string(rentalResult[i]["ModelName"]);
                modelMap[modelName].modelName = modelName;
                modelMap[modelName].trips += 1;
                modelMap[modelName].revenue += cost.totalPayable;
            }
        }

        // Rank popular models
        for (auto& pair : modelMap) {
            data.popularModels.push_back(pair.second);
        }
        sort(data.popularModels.begin(), data.popularModels.end(), comparePopularModels);

        // 2. Active Rentals & Maintenance Summary
        query.reset();
        query << "SELECT "
              << "  (SELECT COUNT(*) FROM RENTAL WHERE EndTime IS NULL) AS ActiveCount, "
              << "  COALESCE(SUM(CASE WHEN rep.DateFixed IS NOT NULL" << repairDateFilter << " THEN rep.RepairCost ELSE 0 END), 0.00) AS TotalCost, "
              << "  COUNT(CASE WHEN rep.DateFixed IS NOT NULL" << repairDateFilter << " THEN 1 END) AS TotalCount, "
              << "  COUNT(CASE WHEN rep.DateFixed IS NULL THEN 1 END) AS OngoingCount "
              << "FROM REPAIR rep;";
        mysqlpp::StoreQueryResult summaryResult = query.store();
        if (summaryResult && !summaryResult.empty()) {
            data.activeRentals = static_cast<int>(summaryResult[0]["ActiveCount"]);
            data.repairCosts = static_cast<double>(summaryResult[0]["TotalCost"]);
            data.completedRepairs = static_cast<int>(summaryResult[0]["TotalCount"]);
            data.ongoingRepairs = static_cast<int>(summaryResult[0]["OngoingCount"]);
        }

        // Net profit calculation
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
