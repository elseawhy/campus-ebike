#include "query/Query.h"
#include "Settings.h"
#include <map>

using namespace std;

ReportData Query::generateReport(Database& db, ReportPeriod period) {
    ReportData data;
    data.period = period;

    string rentalDateFilter = "";
    string repairDateFilter = "";

    if (period == ReportPeriod::ALL_TIME) {
        data.periodLabel = "All-Time";
    } else if (period == ReportPeriod::TODAY) {
        data.periodLabel = "Today";
        rentalDateFilter = " AND r.StartTime >= CURDATE()";
        repairDateFilter = " AND (rep.DateFixed >= CURDATE() OR (rep.DateFixed IS NULL AND rep.DateReported >= CURDATE()))";
    } else if (period == ReportPeriod::PAST_7_DAYS) {
        data.periodLabel = "Past 7 Days";
        rentalDateFilter = " AND r.StartTime >= DATE_SUB(NOW(), INTERVAL 7 DAY)";
        repairDateFilter = " AND (rep.DateFixed >= DATE_SUB(NOW(), INTERVAL 7 DAY) OR (rep.DateFixed IS NULL AND rep.DateReported >= DATE_SUB(NOW(), INTERVAL 7 DAY)))";
    } else if (period == ReportPeriod::PAST_30_DAYS) {
        data.periodLabel = "Past 30 Days";
        rentalDateFilter = " AND r.StartTime >= DATE_SUB(NOW(), INTERVAL 30 DAY)";
        repairDateFilter = " AND (rep.DateFixed >= DATE_SUB(NOW(), INTERVAL 30 DAY) OR (rep.DateFixed IS NULL AND rep.DateReported >= DATE_SUB(NOW(), INTERVAL 30 DAY)))";
    }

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
                long long elapsedSeconds = static_cast<long long>(rentalResult[i]["ElapsedSeconds"]);
                int minutes = static_cast<int>((elapsedSeconds + 59) / 60);
                if (minutes < 1) minutes = 1;
                data.totalTripMinutes += minutes;

                double hourlyRate = static_cast<double>(rentalResult[i]["HourlyRate"]);
                char role = rentalResult[i]["Role"].c_str()[0];
                double standardFee = (minutes / 60.0) * hourlyRate;
                double fee = (role == 'S')
                             ? (standardFee * (1.0 - (Settings::discount / 100.0)))
                             : standardFee;

                data.grossRevenue += fee;

                string modelName = rentalResult[i]["ModelName"].c_str();
                modelMap[modelName].modelName = modelName;
                modelMap[modelName].trips += 1;
                modelMap[modelName].revenue += fee;
            }
        }

        // Rank popular models
        for (auto& pair : modelMap) {
            data.popularModels.push_back(pair.second);
        }
        for (size_t i = 0; i < data.popularModels.size(); ++i) {
            for (size_t j = i + 1; j < data.popularModels.size(); ++j) {
                if (data.popularModels[j].trips > data.popularModels[i].trips ||
                   (data.popularModels[j].trips == data.popularModels[i].trips &&
                    data.popularModels[j].revenue > data.popularModels[i].revenue)) {
                    ModelTripStat temp = data.popularModels[i];
                    data.popularModels[i] = data.popularModels[j];
                    data.popularModels[j] = temp;
                }
            }
        }

        // 2. Active Rentals Now
        query.reset();
        query << "SELECT COUNT(*) AS ActiveCount FROM RENTAL WHERE EndTime IS NULL;";
        mysqlpp::StoreQueryResult activeResult = query.store();
        if (activeResult && !activeResult.empty()) {
            data.activeRentals = static_cast<int>(activeResult[0]["ActiveCount"]);
        }

        // 3. Maintenance & Repair Costs
        query.reset();
        query << "SELECT COALESCE(SUM(RepairCost), 0.00) AS TotalCost, COUNT(*) AS TotalCount "
              << "FROM REPAIR rep "
              << "WHERE rep.DateFixed IS NOT NULL " << repairDateFilter << ";";
        mysqlpp::StoreQueryResult repairResult = query.store();
        if (repairResult && !repairResult.empty()) {
            data.repairCosts = static_cast<double>(repairResult[0]["TotalCost"]);
            data.completedRepairs = static_cast<int>(repairResult[0]["TotalCount"]);
        }

        // Ongoing Repairs
        query.reset();
        query << "SELECT COUNT(*) AS OngoingCount FROM REPAIR WHERE DateFixed IS NULL;";
        mysqlpp::StoreQueryResult ongoingResult = query.store();
        if (ongoingResult && !ongoingResult.empty()) {
            data.ongoingRepairs = static_cast<int>(ongoingResult[0]["OngoingCount"]);
        }

        // Net profit calculation
        data.netProfit = data.grossRevenue - data.repairCosts;

        // 4. Fleet Statistics
        query.reset();
        query << "SELECT State, COUNT(*) AS Count FROM BIKE GROUP BY State;";
        mysqlpp::StoreQueryResult fleetResult = query.store();
        if (fleetResult) {
            for (size_t i = 0; i < fleetResult.size(); ++i) {
                char state = fleetResult[i]["State"].c_str()[0];
                int count = static_cast<int>(fleetResult[i]["Count"]);
                if (state != 'X') {
                    data.totalBikes += count;
                }

                if (state == 'A') data.availableBikes = count;
                else if (state == 'I') data.inUseBikes = count;
                else if (state == 'L') data.lowBatteryBikes = count;
                else if (state == 'C') data.chargingBikes = count;
                else if (state == 'D') data.damagedBikes = count;
                else if (state == 'R') data.underRepairBikes = count;
                else if (state == 'X') data.deletedBikes = count;
            }
        }

        query.reset();
        query << "SELECT COUNT(*) AS TotalStations, COALESCE(SUM(Capacity), 0) AS TotalCapacity FROM LOCATION;";
        mysqlpp::StoreQueryResult stationResult = query.store();
        if (stationResult && !stationResult.empty()) {
            data.totalStations = static_cast<int>(stationResult[0]["TotalStations"]);
            data.totalCapacity = static_cast<int>(stationResult[0]["TotalCapacity"]);
        }

        // 5. User Demographics
        query.reset();
        query << "SELECT Role, COUNT(*) AS Count FROM USER WHERE DeletionDate IS NULL GROUP BY Role;";
        mysqlpp::StoreQueryResult userResult = query.store();
        if (userResult) {
            for (size_t i = 0; i < userResult.size(); ++i) {
                char role = userResult[i]["Role"].c_str()[0];
                int count = static_cast<int>(userResult[i]["Count"]);
                data.totalUsers += count;

                if (role == 'S') data.studentCount = count;
                else if (role == 'N') data.nonStudentCount = count;
                else if (role == 'E') data.staffCount = count;
                else if (role == 'A') data.adminCount = count;
            }
        }

    } catch (const mysqlpp::Exception&) {
        // Fall back gracefully with partial/zeroed data on query error
    }

    return data;
}
