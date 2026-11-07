#include "Util.h"
#include <iostream>
#include <limits>

using namespace std;

namespace Util {

    void clearScreen() {
        #ifdef _WIN32
            system("cls");
        #else
            system("clear");
        #endif
    }

    int getChoice(const string& prompt) {
        int choice;
        cout << prompt;
        if (!(cin >> choice)) {
            if (cin.eof()) exit(0);
            cin.clear();
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            return -1;
        }
        return choice;
    }

    void invalidChoice() {
        clearScreen();
        cout << "Invalid choice. Please try again.\n\n";
    }

    void pause(const string& prompt) {
        cout << prompt;
        if (cin.peek() == '\n') {
            cin.get();
        }
        string dummy;
        getline(cin, dummy);
        clearScreen();
    }

    void printDivider(int width, char ch) {
        cout << string(width, ch) << "\n";
    }

    void printHeader(const string& title, int width, char ch) {
        int titleLen = title.length();
        int padding = max(0, width - titleLen - 2);
        int leftPad = padding / 2;
        int rightPad = padding - leftPad;

        cout << string(leftPad, ch) << " " << title << " " << string(rightPad, ch) << "\n";
    }

}
