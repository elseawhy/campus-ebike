#ifndef REPORT_H
#define REPORT_H

#include "Database.h"

class Report {
public:
    static void viewDashboard(Database& db, int currentUserID);

private:
    Report() = delete;
};

#endif // REPORT_H
