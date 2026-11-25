#ifndef UI_H
#define UI_H

#include "Database.h"
#include <string>

using namespace std;

class UI {
public:
    UI(Database& db);

    void authMenu();
    void mainMenu();
    bool isLoggedIn() const;

private:
    Database& db;
    bool loggedIn;
    int currentUserID;
    char currentRole; // 'S', 'N', 'E', 'A'
    string currentUserName;

    string getRoleDisplayName() const;

    void login();
    void logout();
    std::string getDashboardHeader(bool hasActiveRental, const mysqlpp::StoreQueryResult& activeRentalResult);
};

#endif
