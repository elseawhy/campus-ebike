#ifndef UI_H
#define UI_H

#include <string>

using namespace std;

class UI {
public:
    UI();

    int getChoice();
    void clearScreen();

    void authMenu();
    void mainMenu();
    bool isLoggedIn() const;

private:
    bool loggedIn;
    string currentRole; // "student", "non-student", "staff", "admin"
    string currentUserName;

    void login();
    void logout();
    void invalidChoice();
    void bikeManagement();
};

#endif
