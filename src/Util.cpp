#include "Util.h"
#include <iostream>
#include <limits>

using namespace std;

void Util::clearScreen() {
#ifdef _WIN32
    if (system("cls") != 0) {}
#else
    if (system("clear") != 0) {}
#endif
}

int Util::getChoice(const string& prompt) {
    int choice;
    cout << prompt;
    if (!(cin >> choice)) {
        if (cin.eof()) exit(0);
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        return -1;
    }
    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    return choice;
}

string Util::readLine(const string& prompt) {
    if (!prompt.empty()) {
        cout << prompt;
    }
    string line;
    if (!getline(cin, line)) {
        if (cin.eof()) exit(0);
        cin.clear();
        return "";
    }
    return line;
}

void Util::invalidChoice() {
    clearScreen();
    cout << "Invalid choice. Please try again.\n\n";
}

void Util::pause(const string& prompt) {
    cout << prompt;
    if (cin.rdbuf()->in_avail() > 0 && cin.peek() == '\n') {
        cin.get();
    }
    string dummy;
    getline(cin, dummy);
    clearScreen();
}

void Util::printDivider(int width, char ch) {
    cout << string(width, ch) << "\n";
}

void Util::printHeader(const string& title, int width, char ch) {
    int titleLen = title.length();
    int padding = (width > titleLen + 2) ? (width - titleLen - 2) : 0;
    int leftPad = padding / 2;
    int rightPad = padding - leftPad;

    cout << string(leftPad, ch) << " " << title << " " << string(rightPad, ch) << "\n";
}
