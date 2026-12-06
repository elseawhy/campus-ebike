#ifndef UI_H
#define UI_H

#include "Database.h"
#include <string>

class UI {
public:
    UI(Database& db) : db(db) {}

    void authMenu();
    void mainMenu();
    bool isLoggedIn() const {
        return currentUserID > 0;
    }

private:
    Database& db;
    int currentUserID = -1;
    char currentRole = '\0'; // 'S', 'N', 'E', 'A'
    std::string currentUserName;

    void login();
    std::string riderHeader(const mysqlpp::StoreQueryResult& activeRentalResult);
    std::string staffHeader();
    std::string adminHeader();
};

#endif
