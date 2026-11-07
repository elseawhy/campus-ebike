#ifndef UTIL_H
#define UTIL_H

#include <string>

using namespace std;

namespace Util {
    void clearScreen();
    int getChoice(const string& prompt = "Enter your choice: ");
    void invalidChoice();
    void pause(const string& prompt = "Press Enter to continue...");
    void printDivider(int width = 60, char ch = '-');
    void printHeader(const string& title, int width = 60, char ch = '=');
}

#endif
