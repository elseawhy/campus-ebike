#include "util/Util.h"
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
    if (input == 's' || input == 'S' || input == '/') return KEY_SEARCH;
    if (input == 3) exit(0); // Ctrl+C
    return 0;
}

#else
#include <termios.h>
#include <unistd.h>

void Util::clearScreen() {
    if (isInteractive()) {
        cout << "\033[2J\033[H" << flush;
    }
}

bool Util::isInteractive() {
    return isatty(STDIN_FILENO) != 0;
}

static bool enableRawMode(termios& oldTerm) {
    if (!isatty(STDIN_FILENO) || tcgetattr(STDIN_FILENO, &oldTerm) != 0) {
        return false;
    }
    termios rawTerm = oldTerm;
    rawTerm.c_lflag &= ~(ICANON | ECHO);
    rawTerm.c_cc[VMIN] = 1;
    rawTerm.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &rawTerm);
    return true;
}

string Util::readPassword(const string& prompt) {
    if (!prompt.empty()) {
        cout << prompt << flush;
    }

    termios oldTerm;
    if (!enableRawMode(oldTerm)) {
        return readLine();
    }

    string password;
    char character;
    while (read(STDIN_FILENO, &character, 1) == 1 && character != '\n' && character != '\r') {
        if (character == 127 || character == '\b') {
            if (!password.empty()) {
                password.pop_back();
                cout << "\b \b" << flush;
            }
        } else if (character == 3 || (character == 4 && password.empty())) { // Ctrl+C or Ctrl+D on empty input
            tcsetattr(STDIN_FILENO, TCSANOW, &oldTerm);
            exit(0);
        } else if (character == 4) { // Ctrl+D finishes input
            break;
        } else if (static_cast<unsigned char>(character) >= 32 && static_cast<unsigned char>(character) <= 126) {
            password.push_back(character);
            cout << '*' << flush;
        }
    }
    tcsetattr(STDIN_FILENO, TCSANOW, &oldTerm);
    cout << "\n";
    return password;
}

int Util::readKey() {
    termios oldTerm;
    if (!enableRawMode(oldTerm)) {
        return 0;
    }

    char key[3] = {0, 0, 0};
    ssize_t bytesRead = read(STDIN_FILENO, key, sizeof(key));
    tcsetattr(STDIN_FILENO, TCSANOW, &oldTerm);

    if (bytesRead == 3 && key[0] == 27 && key[1] == '[') {
        if (key[2] == 'A') return KEY_UP;
        if (key[2] == 'B') return KEY_DOWN;
        if (key[2] == 'C') return KEY_RIGHT;
        if (key[2] == 'D') return KEY_LEFT;
        return 0;
    }
    if (bytesRead == 1 && (key[0] == '\n' || key[0] == '\r')) return KEY_ENTER;
    if (bytesRead == 1 && key[0] == 27) return KEY_ESCAPE;
    if (bytesRead == 1 && (key[0] == 's' || key[0] == 'S' || key[0] == '/')) return KEY_SEARCH;
    if (bytesRead == 1 && key[0] == 3) exit(0); // Ctrl+C
    return 0;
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
    readLine(prompt);
    clearScreen();
}

void Util::printDivider(int width, char fillChar) {
    cout << string(width, fillChar) << "\n";
}

void Util::printHeader(const string& title, int width, char fillChar) {
    int titleLength = static_cast<int>(title.length());
    int padding = (width > titleLength + 2) ? (width - titleLength - 2) : 0;
    int leftPad = padding / 2;

    cout << string(leftPad, fillChar) << " " << title << " " << string(padding - leftPad, fillChar) << "\n";
}

char Util::toLowerChar(char character) {
    return (character >= 'A' && character <= 'Z') ? static_cast<char>(character + ('a' - 'A')) : character;
}

string Util::trim(const string& text) {
    size_t start = text.find_first_not_of(" \t\r\n");
    if (start == string::npos) return "";
    return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

string Util::padRight(string text, int width) {
    if (static_cast<int>(text.length()) < width) {
        text.resize(width, ' ');
    }
    return text;
}

string Util::formatMoney(double amount) {
    long long totalCents = static_cast<long long>((amount < 0.0 ? -amount : amount) * 100.0 + 0.5);
    string sign = (amount < 0.0 && totalCents > 0) ? "-" : "";
    long long cents = totalCents % 100;
    return sign + to_string(totalCents / 100) + "." + (cents < 10 ? "0" : "") + to_string(cents);
}

string Util::formatNumber(double value) {
    long long totalCents = static_cast<long long>((value < 0.0 ? -value : value) * 100.0 + 0.5);
    if (totalCents % 100 == 0) {
        return string((value < 0.0 && totalCents > 0) ? "-" : "") + to_string(totalCents / 100);
    }
    if (totalCents % 10 == 0) {
        return string((value < 0.0 && totalCents > 0) ? "-" : "")
             + to_string(totalCents / 100) + "." + to_string((totalCents % 100) / 10);
    }
    return formatMoney(value);
}

string Util::formatDuration(long long seconds) {
    return to_string(seconds / 3600) + "h "
         + to_string((seconds % 3600) / 60) + "m "
         + to_string(seconds % 60) + "s";
}
