#include "UI.h"
#include <iostream>

using namespace std;

int main() {
    try {
        Database db;
        int initStatus = db.init();
        if (initStatus > 0) UI::run(db);
        if (initStatus < 0) cerr << "Failed to initialize database. Exiting.\n";
        return initStatus < 0;
    } catch (const exception& exception) {
        cerr << "\n[FATAL] Unexpected error: " << exception.what() << "\n";
        return 1;
    }
}
