#ifndef UI_H
#define UI_H

#include "Database.h"

class UI {
public:
    UI(Database& db) : db(db) {}
    void run();

private:
    Database& db;
};

#endif
