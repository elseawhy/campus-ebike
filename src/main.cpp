#include "UI.h"
#include <iostream>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace std;

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#ifdef ENABLE_VIRTUAL_TERMINAL_PROCESSING
    if (HANDLE outputHandle = GetStdHandle(STD_OUTPUT_HANDLE); outputHandle != INVALID_HANDLE_VALUE) {
        DWORD consoleMode = 0;
        if (GetConsoleMode(outputHandle, &consoleMode))
            SetConsoleMode(outputHandle, consoleMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
#endif
#endif
    try {
        int initStatus = Database::init();
        if (initStatus > 0) UI::run();
        if (initStatus < 0) cerr << "Failed to initialize database. Exiting.\n";
        return initStatus < 0;
    } catch (const exception& exception) {
        cerr << "\n[FATAL] Unexpected error: " << exception.what() << "\n";
        return 1;
    }
}
