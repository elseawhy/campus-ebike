#include "UI.h"
#include <iostream>

using namespace std;

int main() {
    try {
        Database db;
        if (int initStatus = db.init(); initStatus < 0) {
            cerr << "Failed to initialize database. Exiting.\n";
            return 1;
        } else if (initStatus > 0) UI::run(db);
        return 0;
    } catch (const exception& exception) {
        cerr << "\n[FATAL] Unexpected error: " << exception.what() << "\n";
        return 1;
    }
}
