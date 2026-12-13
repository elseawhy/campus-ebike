#ifndef UI_H
#define UI_H

#include "Database.h"

class UI {
public:
    static void run(Database& db);

private:
    UI() = delete;
};

#endif
