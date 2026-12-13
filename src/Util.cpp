#include "Util.h"
#include "Settings.h"
#include <algorithm>
#include <iostream>
#include <vector>

using namespace std;

// --- Terminal & Input Primitives ---

enum Key { KEY_UP = 1, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_ENTER, KEY_ESCAPE, KEY_SEARCH, KEY_ADD, KEY_DELETE };

#ifdef _WIN32
#include <conio.h>

static void clearScreen() {
    if (system("cls") != 0) {}
}

struct RawModeGuard {
    bool isActive() const { return true; }
    void enable() {}
    void restore() {}
    void clearPending() {}
};

static bool readRawByte(unsigned char& outByte) {
    int keyCode = _getch();
    if (keyCode < 0) return false;
    outByte = static_cast<unsigned char>(keyCode);
    return true;
}

#else
#include <termios.h>
#include <unistd.h>

static void clearScreen() {
    if (isatty(STDOUT_FILENO)) cout << "\033[2J\033[H";
}

static ssize_t readRetry(void* buffer, size_t size) {
    ssize_t bytesRead = -1;
    do {
        bytesRead = read(STDIN_FILENO, buffer, size);
    } while (bytesRead == -1 && errno == EINTR);
    return bytesRead;
}

class RawModeGuard {
public:
    RawModeGuard() {
        if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &originalTerm) == 0) {
            hasSavedTerm = true;
            enable();
        }
    }
    ~RawModeGuard() { restore(); }
    bool isActive() const { return active; }
    void enable() {
        if (!hasSavedTerm || active) return;
        termios rawTerm = originalTerm;
        rawTerm.c_lflag &= ~(ICANON | ECHO | ISIG);
        rawTerm.c_cc[VMIN] = 1;
        rawTerm.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &rawTerm);
        active = true;
    }
    void restore() {
        clearPending();
        if (active) {
            tcsetattr(STDIN_FILENO, TCSANOW, &originalTerm);
            active = false;
        }
    }
    void clearPending() { pendingStart = pendingEnd = 0; }
    bool readTimedByte(unsigned char& outByte) {
        if (!hasSavedTerm || !active) return false;
        termios timedTerm = originalTerm;
        timedTerm.c_lflag &= ~(ICANON | ECHO | ISIG);
        timedTerm.c_cc[VMIN] = 0;
        timedTerm.c_cc[VTIME] = 1;
        tcsetattr(STDIN_FILENO, TCSANOW, &timedTerm);
        ssize_t bytesRead = readRetry(&outByte, 1);
        timedTerm.c_cc[VMIN] = 1;
        timedTerm.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &timedTerm);
        return bytesRead == 1;
    }

    char pendingBuffer[16] = {};
    ssize_t pendingStart = 0;
    ssize_t pendingEnd = 0;

private:
    termios originalTerm{};
    bool hasSavedTerm = false;
    bool active = false;
};

#endif

static char toLowerChar(char character) {
    return (character >= 'A' && character <= 'Z') ? static_cast<char>(character + ('a' - 'A')) : character;
}

static bool parseExact(const string& text, int* outInt, double* outDouble) {
    if (text.empty()) return false;
    size_t start = (text[0] == '+' || text[0] == '-') ? 1 : 0;
    bool hasDigit = false;
    bool hasDot = false;
    for (size_t index = start; index < text.size(); ++index) {
        char character = text[index];
        if (character >= '0' && character <= '9') {
            hasDigit = true;
        } else if (outDouble != nullptr && character == '.' && !hasDot) {
            hasDot = true;
        } else {
            return false;
        }
    }
    if (!hasDigit) return false;
    try {
        size_t parsedLength = 0;
        if (outInt != nullptr) {
            int parsed = stoi(text, &parsedLength);
            if (parsedLength != text.size()) return false;
            *outInt = parsed;
        } else {
            double parsed = stod(text, &parsedLength);
            if (parsedLength != text.size() || (parsed - parsed) != 0.0) return false;
            *outDouble = parsed;
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool Util::parseNumber(const string& text, int& outValue) {
    return parseExact(text, &outValue, nullptr);
}

bool Util::parseNumber(const string& text, double& outValue) {
    return parseExact(text, nullptr, &outValue);
}

string Util::readPassword(const string& prompt) {
    cout << prompt << flush;

    RawModeGuard rawGuard;
    if (!rawGuard.isActive()) {
        string line;
        if (!getline(cin, line)) {
            if (cin.eof()) throw ExitSignal{};
            cin.clear();
            cout << "\n";
            return "";
        }
        if (!line.empty() && line.back() == '\r') line.pop_back();
        string sanitized;
        sanitized.reserve(line.length());
        for (unsigned char character : line) {
            if (character >= 32 && character <= 126) sanitized.push_back(static_cast<char>(character));
        }
        cout << "\n";
        return sanitized;
    }

    string password;
    while (true) {
        unsigned char character = 0;
#ifdef _WIN32
        if (!readRawByte(character)) throw ExitSignal{};
        if (character == 0 || character == 224) {
            unsigned char discarded = 0;
            if (!readRawByte(discarded)) throw ExitSignal{};
            continue;
        }
#else
        if (readRetry(&character, 1) <= 0) throw ExitSignal{};
#endif
        if (character == 27) {
#ifndef _WIN32
            unsigned char nextByte = 0;
            bool hasNext = rawGuard.readTimedByte(nextByte);
            while (hasNext && nextByte == 27) hasNext = rawGuard.readTimedByte(nextByte);
            if (!hasNext) continue;
            if (nextByte == '[' || nextByte == 'O') {
                unsigned char sequenceByte = 0;
                while (rawGuard.readTimedByte(sequenceByte) && sequenceByte >= 0x20 && sequenceByte <= 0x3F) {}
                continue;
            }
            character = nextByte;
#else
            continue;
#endif
        }
        if (character == '\n' || character == '\r' || (character == 4 && !password.empty())) {
            break;
        } else if (character == 127 || character == '\b') {
            if (!password.empty()) {
                password.pop_back();
                cout << "\b \b" << flush;
            }
        } else if (character == 3 || (character == 4 && password.empty())) {
            throw ExitSignal{};
        } else if (character >= 32 && character <= 126) {
            password.push_back(static_cast<char>(character));
            cout << '*' << flush;
        }
    }
    cout << "\n";
    return password;
}

static int readKey(RawModeGuard& rawGuard) {
    unsigned char firstByte = 0;
#ifdef _WIN32
    if (!readRawByte(firstByte)) throw Util::ExitSignal{};
    if (firstByte == 0 || firstByte == 224) {
        unsigned char code = 0;
        if (!readRawByte(code)) throw Util::ExitSignal{};
        switch (code) {
            case 72: return KEY_UP;
            case 80: return KEY_DOWN;
            case 75: return KEY_LEFT;
            case 77: return KEY_RIGHT;
            default: return 0;
        }
    }
#else
    if (rawGuard.pendingStart >= rawGuard.pendingEnd) {
        rawGuard.pendingEnd = readRetry(rawGuard.pendingBuffer, sizeof(rawGuard.pendingBuffer));
        rawGuard.pendingStart = 0;
        if (rawGuard.pendingEnd <= 0) throw Util::ExitSignal{};
    }

    if (rawGuard.pendingBuffer[rawGuard.pendingStart] == 27) {
        ++rawGuard.pendingStart;
        bool fromBuffer = (rawGuard.pendingStart < rawGuard.pendingEnd);
        unsigned char nextByte = 0;
        if (!(fromBuffer ? (nextByte = static_cast<unsigned char>(rawGuard.pendingBuffer[rawGuard.pendingStart++]), true)
                         : rawGuard.readTimedByte(nextByte))) {
            rawGuard.clearPending();
            return KEY_ESCAPE;
        }
        if (nextByte == '[' || nextByte == 'O') {
            int parameterBytes = 0;
            unsigned char sequenceByte = 0;
            while ((rawGuard.pendingStart < rawGuard.pendingEnd)
                       ? (sequenceByte = static_cast<unsigned char>(rawGuard.pendingBuffer[rawGuard.pendingStart++]), true)
                       : rawGuard.readTimedByte(sequenceByte)) {
                if (sequenceByte >= 0x20 && sequenceByte <= 0x3F) {
                    ++parameterBytes;
                    continue;
                }
                if (parameterBytes == 0 && sequenceByte >= 'A' && sequenceByte <= 'D') {
                    static constexpr int arrowKeys[] = { KEY_UP, KEY_DOWN, KEY_RIGHT, KEY_LEFT };
                    return arrowKeys[sequenceByte - 'A'];
                }
                break;
            }
            return 0;
        }
        if (fromBuffer) {
            --rawGuard.pendingStart;
        } else {
            rawGuard.pendingBuffer[0] = static_cast<char>(nextByte);
            rawGuard.pendingStart = 0;
            rawGuard.pendingEnd = 1;
        }
        return KEY_ESCAPE;
    }
    firstByte = static_cast<unsigned char>(rawGuard.pendingBuffer[rawGuard.pendingStart++]);
#endif

    int mappedKey = 0;
    switch (toLowerChar(static_cast<char>(firstByte))) {
        case '\r': case '\n': mappedKey = KEY_ENTER; break;
        case 27:  mappedKey = KEY_ESCAPE; break;
        case 's': case '/': mappedKey = KEY_SEARCH; break;
        case 'a': mappedKey = KEY_ADD; break;
        case 'd': mappedKey = KEY_DELETE; break;
        case 3: case 4: throw Util::ExitSignal{};
        default:  return 0;
    }
    rawGuard.clearPending();
    return mappedKey;
}

string Util::readLine(const string& prompt, bool shouldTrim) {
    if (!prompt.empty()) cout << prompt;
    string raw;
    if (!getline(cin, raw)) {
        if (cin.eof()) throw ExitSignal{};
        cin.clear();
        return "";
    }
    string sanitized;
    sanitized.reserve(raw.length());
    for (size_t index = 0; index < raw.length(); ++index) {
        unsigned char character = static_cast<unsigned char>(raw[index]);
        if (character == '\t') {
            sanitized.push_back(' ');
        } else if (character == 27) {
            if (index + 1 < raw.length() && (raw[index + 1] == '[' || raw[index + 1] == 'O')) {
                index += 2;
                while (index < raw.length() &&
                       static_cast<unsigned char>(raw[index]) >= 0x20 &&
                       static_cast<unsigned char>(raw[index]) <= 0x3F) {
                    ++index;
                }
            }
        } else if (character >= 32 && character != 127) {
            sanitized.push_back(static_cast<char>(character));
        }
    }
    return shouldTrim ? trim(sanitized) : sanitized;
}

bool Util::confirm(const string& prompt) {
    string response = readLine(prompt);
    return !response.empty() && toLowerChar(response[0]) == 'y';
}

void Util::pause() {
    readLine("Press Enter to continue...", false);
    clearScreen();
}

void Util::showMessage(const string& message, bool isError) {
    clearScreen();
    (isError ? cerr : cout) << message << "\n\n";
    pause();
}

static int utf8DisplayLength(const char* text, size_t byteLength) {
    int count = 0;
    for (size_t index = 0; index < byteLength; ++index) {
        if ((static_cast<unsigned char>(text[index]) & 0xC0) != 0x80) ++count;
    }
    return count;
}

static int utf8DisplayLength(const string& text) {
    return utf8DisplayLength(text.data(), text.length());
}

size_t Util::utf8Length(const string& text) {
    return static_cast<size_t>(utf8DisplayLength(text));
}

static string formatHeader(const string& title, int width, char fillChar) {
    int neededWidth = utf8DisplayLength(title) + 2;
    int padding = (width > neededWidth) ? (width - neededWidth) : 0;
    int leftPad = padding / 2;
    return string(leftPad, fillChar) + " " + title + " " + string(padding - leftPad, fillChar) + "\n";
}

void Util::showCard(const string& title, const string& body, int width) {
    clearScreen();
    int effectiveWidth = (std::max)(width, utf8DisplayLength(title) + 4);
    cout << formatHeader(title, effectiveWidth, '=') << body << string(effectiveWidth, '=') << "\n";
    pause();
}

void Util::printDivider(int width) {
    cout << string(width, '-') << "\n";
}

void Util::printHeader(const string& title, int width, char fillChar) {
    cout << formatHeader(title, width, fillChar);
}

string Util::trim(const string& text) {
    size_t start = text.find_first_not_of(" \t\r\n");
    return (start == string::npos) ? "" : text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

string Util::pad(string text, int width, bool alignRight) {
    int missing = width - utf8DisplayLength(text);
    if (missing <= 0) return text;
    return alignRight ? (string(static_cast<size_t>(missing), ' ') + text)
                      : (text + string(static_cast<size_t>(missing), ' '));
}

string Util::truncateUtf8(const string& text, size_t maxChars) {
    if (static_cast<size_t>(utf8DisplayLength(text)) <= maxChars) return text;
    size_t targetChars = (maxChars <= 3) ? maxChars : (maxChars - 3);
    size_t seenChars = 0;
    size_t byteCut = 0;
    while (byteCut < text.length()) {
        if ((static_cast<unsigned char>(text[byteCut]) & 0xC0) != 0x80) {
            if (seenChars == targetChars) break;
            ++seenChars;
        }
        ++byteCut;
    }
    return (maxChars <= 3) ? text.substr(0, byteCut) : (text.substr(0, byteCut) + "...");
}

string Util::formatNumber(double value, int decimals) {
    if ((value - value) != 0.0 || value > 1e13 || value < -1e13) value = 0.0;
    int fixedDecimals = (decimals < 0) ? 2 : std::clamp(decimals, 0, 4);
    static constexpr long long scales[] = { 1, 10, 100, 1000, 10000 };
    long long scale = scales[fixedDecimals];
    long long scaled = static_cast<long long>((value < 0.0 ? -value : value) * scale + 0.5);
    string text = ((value < 0.0 && scaled > 0) ? "-" : "") + to_string(scaled / scale);
    if (fixedDecimals > 0) {
        string fraction = to_string(scaled % scale);
        text += "." + string(static_cast<size_t>(fixedDecimals) - fraction.length(), '0') + fraction;
        if (decimals < 0) {
            while (text.back() == '0') text.pop_back();
            if (text.back() == '.') text.pop_back();
        }
    }
    return text;
}

double Util::roundTwoDecimals(double value) {
    return static_cast<long long>(value * 100.0 + 0.5) / 100.0;
}

void Util::showQueryError(const string& errorContext, const char* message, int errorNumber) {
    if (errorContext.empty()) return;
    if (errorNumber == 1062) {
        showMessage("[ERROR] " + errorContext + ": Duplicate value already exists.", true);
    } else {
        showMessage(string("[ERROR] ") + errorContext + ": " + message, true);
    }
}

string Util::promptTextUpdate(const string& header, const string& currentLabel,
                              const string& currentValue, const string& prompt,
                              bool allowZeroCancel, size_t maxLength, char fillChar) {
    printHeader(header, 55, fillChar);
    if (!currentValue.empty()) cout << "Current " << currentLabel << ": " << currentValue << "\n\n";
    string newValue = readLine(prompt);
    if (newValue.empty() || (allowZeroCancel && newValue == "0") ||
        (!currentValue.empty() && newValue == currentValue)) {
        return "";
    }
    if (maxLength > 0 && utf8Length(newValue) > maxLength) {
        showMessage("[ERROR] " + currentLabel + " must be at most " + to_string(maxLength) + " characters.");
        return "";
    }
    return newValue;
}

string Util::promptReasonConfirm(const string& header, const string& warning,
                                 const string& reasonPrompt, const string& confirmPrompt,
                                 int width, size_t maxLength) {
    printHeader(header, width, '-');
    if (!warning.empty()) cout << warning << "\n\n";
    string reason = readLine(reasonPrompt);
    if (reason.empty() || reason == "0") return "";
    if (maxLength > 0 && utf8Length(reason) > maxLength) {
        showMessage("[ERROR] Reason must be at most " + to_string(maxLength) + " characters.");
        return "";
    }
    return confirm(confirmPrompt) ? reason : "";
}

// --- Interactive Select Menu ---

static void renderMenu(const string& title, const vector<const Util::MenuItem*>& activeItems,
                       int width, const string& headerText,
                       int selected, bool horizontal, const char* footerHint = "") {
    if (!title.empty()) width = (std::max)(width, utf8DisplayLength(title) + 4);
    string frame;
    if (!title.empty()) frame += formatHeader(title, width, '=');
    if (!headerText.empty()) frame += headerText + string(width, title.empty() ? '=' : '-') + "\n";

    int optionCount = static_cast<int>(activeItems.size());
    if (horizontal) {
        string buttonRow;
        for (int index = 0; index < optionCount; ++index) {
            if (index > 0) buttonRow += "    ";
            const string& label = activeItems[index]->label;
            if (selected < 0) buttonRow += to_string(index + 1) + ". " + label;
            else buttonRow += (index == selected ? "[> " + label + " <]" : " [ " + label + " ] ");
        }
        int leftPadding = (width > utf8DisplayLength(buttonRow))
                              ? (width - utf8DisplayLength(buttonRow)) / 2 : 0;
        frame += string(leftPadding, ' ') + buttonRow + "\n";
    } else {
        for (int index = 0; index < optionCount; ++index) {
            frame += string(selected < 0 ? "" : (index == selected ? "  > " : "    "))
                   + to_string(index + 1) + ". " + activeItems[index]->label + "\n";
        }
    }
    frame += string(width, '=') + "\n" + footerHint;
    clearScreen();
    cout << frame << flush;
}

int Util::selectMenuItems(const string& title, const MenuItem items[], int itemCount,
                          int width, const string& headerText, bool horizontal) {
    vector<const MenuItem*> activeItems;
    activeItems.reserve(static_cast<size_t>(std::max(0, itemCount)));
    for (int index = 0; index < itemCount; ++index) {
        if (!items[index].label.empty()) activeItems.push_back(&items[index]);
    }
    if (activeItems.empty()) return 0;

    RawModeGuard rawGuard;
    int optionCount = static_cast<int>(activeItems.size());
    if (!rawGuard.isActive()) {
        while (true) {
            renderMenu(title, activeItems, width, headerText, -1, horizontal);
            int choice = -1;
            parseNumber(readLine("Enter your choice: "), choice);
            if (choice >= 1 && choice <= optionCount) {
                clearScreen();
                return activeItems[choice - 1]->action;
            }
        }
    }

    int selected = 0;
    bool needsRedraw = true;
    while (true) {
        if (needsRedraw) {
            renderMenu(title, activeItems, width, headerText, selected, horizontal,
                       horizontal ? "[Left/Right] Navigate  [Enter] Select\n" : "[Arrows] Navigate  [Enter] Select\n");
            needsRedraw = false;
        }
        int key = readKey(rawGuard);
        bool isNext = (key == KEY_DOWN || (horizontal && key == KEY_RIGHT));
        if (isNext || key == KEY_UP || (horizontal && key == KEY_LEFT)) {
            selected = (selected + (isNext ? 1 : optionCount - 1)) % optionCount;
            needsRedraw = true;
        } else if (key == KEY_ENTER) {
            clearScreen();
            return activeItems[selected]->action;
        }
    }
}

// --- Paginated Table ---

struct SavedPageState {
    string title;
    int page = 0;
    int selected = 0;
    string searchQuery;
};

static vector<SavedPageState> savedPageStates;

static string toLowerText(string text) {
    for (char& character : text) character = toLowerChar(character);
    return text;
}

static bool matchLowerChar(char leftChar, char rightChar) {
    return toLowerChar(leftChar) == rightChar;
}

static void rebuildMatches(const mysqlpp::StoreQueryResult& result, int displayColumns,
                           const string& rawQuery, SavedPageState& state, vector<int>& matchedRows) {
    state.searchQuery = Util::trim(rawQuery);
    string lowerQuery = toLowerText(state.searchQuery);
    matchedRows.clear();

    for (int row = 0, totalRows = static_cast<int>(result.size()); row < totalRows; ++row) {
        bool matched = lowerQuery.empty();
        for (int column = 0; !matched && column < displayColumns; ++column) {
            const mysqlpp::String& cell = result[row][column];
            if (cell.is_null() || cell.length() < lowerQuery.length()) continue;
            const char* cellText = cell.c_str();
            const char* cellEnd = cellText + cell.length();
            matched = (std::search(cellText, cellEnd, lowerQuery.begin(), lowerQuery.end(), matchLowerChar) != cellEnd);
        }
        if (matched) matchedRows.push_back(row);
    }
}

static void appendPadded(string& target, const char* text, size_t textLength, int width) {
    target.append(text, textLength);
    int displayLength = utf8DisplayLength(text, textLength);
    if (displayLength < width) target.append(static_cast<size_t>(width - displayLength), ' ');
}

static string formatTableBody(const mysqlpp::StoreQueryResult& result, const int* rows,
                              int rowCount, int displayColumns, int selected,
                              int& minWidth, const string& emptyText = "") {
    int columnWidths[16] = {0};
    int tableWidth = 2;
    for (int column = 0; column < displayColumns; ++column) {
        columnWidths[column] = utf8DisplayLength(result.field_name(column));
        for (int index = 0; index < rowCount; ++index) {
            const mysqlpp::String& cell = result[(rows != nullptr) ? rows[index] : index][column];
            int cellLength = cell.is_null() ? 1 : utf8DisplayLength(cell.c_str(), cell.length());
            columnWidths[column] = (std::max)(columnWidths[column], cellLength);
        }
        tableWidth += columnWidths[column] + 2;
    }
    minWidth = (std::max)(minWidth, tableWidth);

    string body;
    body.reserve(static_cast<size_t>(rowCount + 3) * static_cast<size_t>(minWidth + 2));
    body += "  ";
    for (int column = 0; column < displayColumns; ++column) {
        const string& fieldName = result.field_name(column);
        appendPadded(body, fieldName.data(), fieldName.length(), columnWidths[column] + 2);
    }
    body += "\n";
    body.append(static_cast<size_t>(minWidth), '-');
    body += "\n";

    if (rowCount == 0) {
        body += "  " + emptyText + "\n";
    } else {
        for (int index = 0; index < rowCount; ++index) {
            const mysqlpp::Row& row = result[(rows != nullptr) ? rows[index] : index];
            body += (index == selected) ? "> " : "  ";
            for (int column = 0; column < displayColumns; ++column) {
                const mysqlpp::String& cell = row[column];
                appendPadded(body, cell.is_null() ? "-" : cell.c_str(),
                             cell.is_null() ? 1 : cell.length(), columnWidths[column] + 2);
            }
            body += "\n";
        }
    }
    return body;
}

string Util::formatTablePreview(const mysqlpp::StoreQueryResult& result, int displayColumns,
                                int& minWidth, const char* itemWord) {
    int totalRows = static_cast<int>(result.size());
    int shownRows = (std::min)(totalRows, std::clamp(Settings::pageSize, 1, 100));
    string body = formatTableBody(
        result, nullptr, shownRows,
        std::clamp(displayColumns, 0, (std::min)(16, static_cast<int>(result.num_fields()))), -1, minWidth);
    if (shownRows < totalRows) body += "  ... and " + to_string(totalRows - shownRows) + " more " + itemWord + "(s)\n";
    return body;
}

static void renderPageTable(const mysqlpp::StoreQueryResult& result, const int* rows,
                            int rowCount, int totalMatches, int totalPages, int displayColumns,
                            const SavedPageState& state, const Util::PageConfig& config,
                            int minWidth, const string& footerLine, bool boxedFooter) {
    string headerTitle = (totalPages > 1)
        ? (config.title + " (Page " + to_string(state.page + 1) + "/" + to_string(totalPages) + ")")
        : config.title;
    string filterBanner = state.searchQuery.empty()
        ? ""
        : ("  Search: \"" + state.searchQuery + "\" (" + to_string(totalMatches) + " match(es))");
    string emptyText = !state.searchQuery.empty()
        ? ("No matching records found for \"" + state.searchQuery + "\".")
        : (!config.emptyMessage.empty() ? config.emptyMessage : "No records found.");

    int totalWidth = (std::max)(minWidth, utf8DisplayLength(headerTitle) + 4);
    if (!filterBanner.empty()) totalWidth = (std::max)(totalWidth, utf8DisplayLength(filterBanner) + 2);
    if (rowCount == 0) totalWidth = (std::max)(totalWidth, utf8DisplayLength(emptyText) + 4);

    string tableBody = formatTableBody(result, rows, rowCount, displayColumns, state.selected, totalWidth, emptyText);
    string frame = formatHeader(headerTitle, totalWidth, '=');
    if (!filterBanner.empty()) frame += filterBanner + "\n" + string(totalWidth, '-') + "\n";
    frame += tableBody
           + string(totalWidth, boxedFooter ? '-' : '=') + "\n" + footerLine;
    if (boxedFooter && !footerLine.empty()) frame += string(totalWidth, '=') + "\n";

    clearScreen();
    cout << frame << flush;
}

void Util::clearPageState(const string& title) {
    if (title.empty()) {
        savedPageStates.clear();
        return;
    }
    for (size_t index = 0; index < savedPageStates.size(); ++index) {
        if (savedPageStates[index].title == title) {
            savedPageStates.erase(savedPageStates.begin() + static_cast<ptrdiff_t>(index));
            return;
        }
    }
}

static Util::PageChoice finishPaginate(SavedPageState& state, int action, int rowIndex = -1, int returnID = 0) {
    if (action == Util::PAGE_CANCEL) Util::clearPageState(string(state.title));
    clearScreen();
    return { action, returnID, rowIndex };
}

static void applySearch(const mysqlpp::StoreQueryResult& result, int displayColumns,
                        const string& keyword, SavedPageState& state, vector<int>& matchedRows,
                        bool isReadOnly, bool interactive, bool& needsRedraw) {
    rebuildMatches(result, displayColumns, keyword, state, matchedRows);
    state.page = 0;
    state.selected = (isReadOnly || !interactive) ? -1 : 0;
    needsRedraw = true;
}

Util::PageChoice Util::paginate(const mysqlpp::StoreQueryResult& result, const PageConfig& config) {
    if (!result) return {};
    if (result.empty() && !config.allowAdd) {
        clearPageState(config.title);
        if (!config.emptyMessage.empty()) showMessage(config.emptyMessage);
        return {};
    }

    bool isReadOnly = config.actionLabel.empty();
    SavedPageState localState = { config.title, 0, isReadOnly ? -1 : 0, "" };
    SavedPageState* statePtr = &localState;
    if (!isReadOnly && !config.resetOnSelect) {
        statePtr = nullptr;
        for (SavedPageState& entry : savedPageStates) {
            if (entry.title == config.title) { statePtr = &entry; break; }
        }
        if (statePtr == nullptr) {
            savedPageStates.push_back({ config.title, 0, 0, "" });
            statePtr = &savedPageStates.back();
        }
    }
    SavedPageState& state = *statePtr;
    if (result.empty()) state = { state.title, 0, 0, "" };

    int totalColumns = static_cast<int>(result.num_fields());
    int displayColumns = std::clamp((config.columnCount > 0 && config.columnCount <= totalColumns) ? config.columnCount : totalColumns, 0, 16);
    int pageSize = std::clamp(Settings::pageSize, 1, 100);

    vector<int> matchedRows;
    matchedRows.reserve(result.size());
    rebuildMatches(result, displayColumns, state.searchQuery, state, matchedRows);

    RawModeGuard rawGuard;
    bool interactive = rawGuard.isActive();
    bool needsRedraw = true;

    while (true) {
        int matchCount = static_cast<int>(matchedRows.size());
        int totalPages = (std::max)(1, (matchCount + pageSize - 1) / pageSize);
        state.page = std::clamp(state.page, 0, totalPages - 1);
        int startIndex = state.page * pageSize;
        int rowsOnPage = std::clamp(matchCount - startIndex, 0, pageSize);
        const int* pageRows = (rowsOnPage > 0) ? (matchedRows.data() + startIndex) : nullptr;

        if (!interactive) {
            state.selected = -1;
            string footer = (totalPages > 1 ? "[1] Prev | [2] Next | " : "")
                          + string(!result.empty() ? "[S] Search | " : "")
                          + (isReadOnly ? "[0/Enter] Back"
                                        : ((config.allowAdd ? ("[A] " + config.addLabel + " | ") : "")
                                           + (rowsOnPage > 0 ? ("[E] " + config.actionLabel + " | ") : "")
                                           + (config.allowDelete && rowsOnPage > 0 ? "[D] Delete | " : "") + "[0] Cancel"));
            renderPageTable(result, pageRows, rowsOnPage, matchCount, totalPages, displayColumns,
                            state, config, (std::max)(74, static_cast<int>(footer.length())), footer + "\n", true);

            string command = toLowerText(readLine("Enter your choice: "));
            if (command == "1" && state.page > 0) state.page--;
            else if (command == "2" && state.page + 1 < totalPages) state.page++;
            else if (command == "s" && !result.empty()) {
                applySearch(result, displayColumns, readLine("Enter search keyword (leave blank to clear): "),
                            state, matchedRows, isReadOnly, interactive, needsRedraw);
            }
            else if (isReadOnly && (command == "0" || command.empty())) return finishPaginate(state, PAGE_CANCEL);
            else if (!isReadOnly && command == "a" && config.allowAdd) return finishPaginate(state, PAGE_ADD);
            else if (!isReadOnly && (command == "e" || (command == "d" && config.allowDelete)) && rowsOnPage > 0) {
                string idInput = readLine("Enter ID (or 0 to cancel): ");
                if (idInput.empty() || idInput == "0") continue;
                int targetID = 0;
                if (!parseNumber(idInput, targetID) || targetID <= 0) {
                    showMessage("[ERROR] Invalid ID.");
                    continue;
                }
                int matchedRow = -1;
                for (int index = 0; index < matchCount && matchedRow < 0; ++index) {
                    if (static_cast<int>(result[matchedRows[index]][0]) == targetID) matchedRow = matchedRows[index];
                }
                if (matchedRow >= 0) return finishPaginate(state, command == "d" ? PAGE_DELETE : PAGE_SELECT, matchedRow, targetID);
                showMessage("[ERROR] ID #" + to_string(targetID) + " does not exist in the current list.");
            } else if (!isReadOnly && command == "0") {
                return finishPaginate(state, PAGE_CANCEL);
            }
            continue;
        }

        state.selected = isReadOnly ? -1 : (rowsOnPage == 0 ? 0 : std::clamp(state.selected, 0, rowsOnPage - 1));
        if (needsRedraw) {
            string hint = isReadOnly
                ? ((totalPages > 1 ? "[Arrows] Page  " : "") + string(!result.empty() ? "[S] Search  " : "")
                   + (state.searchQuery.empty() ? "[Enter/Esc] Back" : "[Enter] Back  [Esc] Clear Search"))
                : ((rowsOnPage > 0 ? "[Arrows] Navigate  " : "") + string(!result.empty() ? "[S] Search  " : "")
                   + (config.allowAdd ? ("[A] " + config.addLabel + "  ") : "")
                   + (rowsOnPage > 0 ? ("[Enter] " + config.actionLabel + "  ") : "")
                   + (config.allowDelete && rowsOnPage > 0 ? "[D] Delete  " : "")
                   + "[Esc] " + (state.searchQuery.empty() ? "Cancel" : "Clear Search"));
            renderPageTable(result, pageRows, rowsOnPage, matchCount, totalPages, displayColumns,
                            state, config, (std::max)(60, static_cast<int>(hint.length())), hint + "\n", false);
            needsRedraw = false;
        }

        int key = readKey(rawGuard);
        if (!isReadOnly && (key == KEY_UP || key == KEY_DOWN) && rowsOnPage > 0) {
            int nextGlobalIndex = (startIndex + state.selected + (key == KEY_DOWN ? 1 : matchCount - 1)) % matchCount;
            state.page = nextGlobalIndex / pageSize;
            state.selected = nextGlobalIndex % pageSize;
            needsRedraw = true;
        } else if ((key == KEY_LEFT || key == KEY_RIGHT || (isReadOnly && (key == KEY_UP || key == KEY_DOWN))) && totalPages > 1) {
            state.page = (state.page + ((key == KEY_RIGHT || key == KEY_DOWN) ? 1 : totalPages - 1)) % totalPages;
            state.selected = isReadOnly ? -1 : 0;
            needsRedraw = true;
        } else if (key == KEY_SEARCH && !result.empty()) {
            rawGuard.restore();
            applySearch(result, displayColumns, readLine("\nSearch keyword (leave blank to clear): "),
                        state, matchedRows, isReadOnly, interactive, needsRedraw);
            rawGuard.enable();
        } else if (!isReadOnly && key == KEY_ADD && config.allowAdd) {
            return finishPaginate(state, PAGE_ADD);
        } else if (key == KEY_ENTER && isReadOnly) {
            return finishPaginate(state, PAGE_CANCEL);
        } else if (!isReadOnly && (key == KEY_ENTER || (key == KEY_DELETE && config.allowDelete)) && rowsOnPage > 0) {
            int rowIndex = pageRows[state.selected];
            return finishPaginate(state, key == KEY_DELETE ? PAGE_DELETE : PAGE_SELECT, rowIndex, static_cast<int>(result[rowIndex][0]));
        } else if (key == KEY_ESCAPE) {
            if (state.searchQuery.empty()) return finishPaginate(state, PAGE_CANCEL);
            rawGuard.clearPending();
            applySearch(result, displayColumns, "", state, matchedRows, isReadOnly, interactive, needsRedraw);
        }
    }
}
