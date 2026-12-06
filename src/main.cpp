#include "UI.h"
#include "Database.h"
#include <iostream>

using namespace std;

int main() {
    Database db;
    if (!db.init()) {
        cerr << "Failed to initialize database. Exiting.\n";
        return 1;
    }

    UI(db).run();
}
