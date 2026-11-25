#include "util/Util.h"
#include <iostream>

using namespace std;

int Util::selectMenuWithCount(const string& title, const string options[], int optionCount, int width, const string& headerText) {
    if (optionCount <= 0) {
        return 0;
    }

    if (!isInteractive()) {
        while (true) {
            clearScreen();
            printHeader(title, width, '=');
            if (!headerText.empty()) {
                cout << headerText;
                printDivider(width, '-');
            }
            for (int i = 0; i < optionCount; ++i) {
                cout << (i + 1) << ". " << options[i] << "\n";
            }
            printDivider(width, '=');
            int choice = getInput("Enter your choice: ");
            if (choice >= 1 && choice <= optionCount) {
                clearScreen();
                return choice;
            }
        }
    }

    int selected = 0;
    bool needsRedraw = true;

    while (true) {
        if (needsRedraw) {
            clearScreen();
            printHeader(title, width, '=');
            if (!headerText.empty()) {
                cout << headerText;
                printDivider(width, '-');
            }

            for (int i = 0; i < optionCount; ++i) {
                if (i == selected) {
                    cout << "  > " << (i + 1) << ". " << options[i] << "\n";
                } else {
                    cout << "    " << (i + 1) << ". " << options[i] << "\n";
                }
            }

            printDivider(width, '=');
            cout << "Use Up/Down Arrow keys to move, Enter to select.\n";
            needsRedraw = false;
        }

        int key = readKey();

        if (key == KEY_UP) {
            selected = (selected - 1 + optionCount) % optionCount;
            needsRedraw = true;
        } else if (key == KEY_DOWN) {
            selected = (selected + 1) % optionCount;
            needsRedraw = true;
        } else if (key == KEY_ENTER) {
            clearScreen();
            return selected + 1;
        }
    }
}
