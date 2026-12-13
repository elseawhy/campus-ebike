#include "UI.h"
#include "Database.h"
#include <iostream>

using namespace std;

int main() {
    try {
        Database db;
        int initStatus = db.init();
        if (initStatus <= 0) {
            if (initStatus < 0) cerr << "Failed to initialize database. Exiting.\n";
            return initStatus < 0 ? 1 : 0;
        }

        UI::run(db);
        return 0;
    } catch (const mysqlpp::Exception& exception) {
        cerr << "\n[FATAL] Unexpected database error: " << exception.what() << "\n";
        return 1;
    } catch (const exception& exception) {
        cerr << "\n[FATAL] Unexpected error: " << exception.what() << "\n";
        return 1;
    }
}
