#include "util/Util.h"
#include <cstdio>
#include <iostream>

using namespace std;

#ifdef _WIN32
#include <conio.h>

void Util::clearScreen() {
    if (system("cls") != 0) {}
}

bool Util::isInteractive() {
    return true;
}

string Util::readPassword(const string& prompt) {
    if (!prompt.empty()) {
        cout << prompt << flush;
    }

    string password;
    char character;
    while ((character = _getch()) != '\r' && character != '\n') {
        if (character == '\b') {
            if (!password.empty()) {
                password.pop_back();
                cout << "\b \b" << flush;
            }
        } else if (character == 3) { // Ctrl+C
            exit(0);
        } else if (character >= 32 && character <= 126) {
            password.push_back(character);
            cout << '*' << flush;
        }
    }
    cout << "\n";
    return password;
}

int Util::readKey() {
    int input = _getch();
    if (input == 0 || input == 224) {
        int code = _getch();
        if (code == 72) return KEY_UP;
        if (code == 80) return KEY_DOWN;
        if (code == 75) return KEY_LEFT;
        if (code == 77) return KEY_RIGHT;
        return 0;
    }
    if (input == '\r' || input == '\n') return KEY_ENTER;
    if (input == 27) return KEY_ESCAPE;
    if (input == 3) exit(0); // Ctrl+C
    return 0;
}

#else
#include <termios.h>
#include <unistd.h>

void Util::clearScreen() {
    if (system("clear") != 0) {}
}

bool Util::isInteractive() {
    return isatty(STDIN_FILENO) != 0;
}

string Util::readPassword(const string& prompt) {
    if (!prompt.empty()) {
        cout << prompt << flush;
    }

    if (!isatty(STDIN_FILENO)) {
        return readLine();
    }

    termios oldTerminal;
    termios newTerminal;
    if (tcgetattr(STDIN_FILENO, &oldTerminal) != 0) {
        return readLine();
    }
    newTerminal = oldTerminal;
    newTerminal.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &newTerminal);

    string password;
    char character;
    while (read(STDIN_FILENO, &character, 1) == 1) {
        if (character == '\n' || character == '\r') {
            break;
        } else if (character == 127 || character == '\b') {
            if (!password.empty()) {
                password.pop_back();
                cout << "\b \b" << flush;
            }
        } else if (character == 3) { // Ctrl+C
            tcsetattr(STDIN_FILENO, TCSANOW, &oldTerminal);
            exit(0);
        } else if (character == 4) { // Ctrl+D
            if (password.empty()) {
                tcsetattr(STDIN_FILENO, TCSANOW, &oldTerminal);
                exit(0);
            }
            break;
        } else if (static_cast<unsigned char>(character) >= 32 && static_cast<unsigned char>(character) <= 126) {
            password.push_back(character);
            cout << '*' << flush;
        }
    }
    tcsetattr(STDIN_FILENO, TCSANOW, &oldTerminal);
    cout << "\n";
    return password;
}

int Util::readKey() {
    if (!isatty(STDIN_FILENO)) {
        return 0;
    }

    termios oldTerminal;
    termios newTerminal;
    tcgetattr(STDIN_FILENO, &oldTerminal);
    newTerminal = oldTerminal;
    newTerminal.c_lflag &= ~(ICANON | ECHO);
    newTerminal.c_cc[VMIN] = 1;
    newTerminal.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &newTerminal);

    char input = 0;
    if (read(STDIN_FILENO, &input, 1) != 1) {
        tcsetattr(STDIN_FILENO, TCSANOW, &oldTerminal);
        return 0;
    }

    int result = 0;

    if (input == '\n' || input == '\r') {
        result = KEY_ENTER;
    } else if (input == 3) { // Ctrl+C
        tcsetattr(STDIN_FILENO, TCSANOW, &oldTerminal);
        exit(0);
    } else if (input == 27) { // Escape or Arrow key sequence
        newTerminal.c_cc[VMIN] = 0;
        newTerminal.c_cc[VTIME] = 1;
        tcsetattr(STDIN_FILENO, TCSANOW, &newTerminal);

        char sequence[2] = {0, 0};
        if (read(STDIN_FILENO, &sequence[0], 1) == 1 && sequence[0] == '[') {
            if (read(STDIN_FILENO, &sequence[1], 1) == 1) {
                if (sequence[1] == 'A') result = KEY_UP;
                else if (sequence[1] == 'B') result = KEY_DOWN;
                else if (sequence[1] == 'C') result = KEY_RIGHT;
                else if (sequence[1] == 'D') result = KEY_LEFT;
            }
        } else {
            result = KEY_ESCAPE;
        }
    }

    tcsetattr(STDIN_FILENO, TCSANOW, &oldTerminal);
    return result;
}
#endif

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

bool Util::confirm(const string& prompt) {
    string response = readLine(prompt);
    return !response.empty() && (response[0] == 'y' || response[0] == 'Y');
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

string Util::formatMoney(double amount) {
    char buffer[32];
    snprintf(buffer, sizeof(buffer), "%.2f", amount);
    return string(buffer);
}
