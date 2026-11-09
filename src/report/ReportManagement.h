#ifndef REPORT_MANAGEMENT_H
#define REPORT_MANAGEMENT_H

#include "Database.h"

class ReportManagement {
public:
    static void viewDashboard(Database& db);

private:
    ReportManagement() = delete;
};

#endif // REPORT_MANAGEMENT_H
