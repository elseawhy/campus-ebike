#include "UI.h"

int main() {
    UI app;

    while (true) {
        if (!app.isLoggedIn()) {
            app.authMenu();
        } else {
            app.mainMenu();
        }
    }
    return 0;
}
