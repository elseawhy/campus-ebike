#include "util/Util.h"
#include <iostream>

using namespace std;

static void renderMenu(const string& title,
                       const string options[],
                       int optionCount,
                       int width,
                       const string& headerText,
                       int selected) {
    Util::clearScreen();
    Util::printHeader(title, width, '=');
    if (!headerText.empty()) {
        cout << headerText;
        Util::printDivider(width, '-');
    }
    for (int i = 0; i < optionCount; ++i) {
        if (selected < 0) {
            cout << (i + 1) << ". " << options[i] << "\n";
        } else {
            cout << ((i == selected) ? "  > " : "    ") << (i + 1) << ". " << options[i] << "\n";
        }
    }
    Util::printDivider(width, '=');
}

int Util::selectMenuWithCount(const string& title, const string options[], int optionCount, int width, const string& headerText) {
    if (optionCount <= 0) {
        return 0;
    }

    if (!isInteractive()) {
        while (true) {
            renderMenu(title, options, optionCount, width, headerText, -1);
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
            renderMenu(title, options, optionCount, width, headerText, selected);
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
