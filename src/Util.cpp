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

static void clearScreen() { if (system("cls") != 0) {} }

struct RawModeGuard {
    bool isActive() const { return true; }
    void enable() {}
    void restore() {}
    void clearPending() {}
};

static unsigned char readRawByte() {
    int keyCode = _getch();
    if (keyCode < 0) throw Util::ExitSignal{};
    return static_cast<unsigned char>(keyCode);
}

#else
#include <termios.h>
#include <unistd.h>

static void clearScreen() { if (isatty(STDOUT_FILENO)) cout << "\033[2J\033[H"; }

static ssize_t readRetry(void* buffer, size_t size) {
    ssize_t bytesRead;
    do bytesRead = read(STDIN_FILENO, buffer, size); while (bytesRead == -1 && errno == EINTR);
    return bytesRead;
}

class RawModeGuard {
public:
    RawModeGuard() {
        if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &originalTerm) == 0) { hasSavedTerm = true; enable(); }
    }
    ~RawModeGuard() { restore(); }
    bool isActive() const { return active; }
    void enable() { if (hasSavedTerm && !active) { applyTerm(1, 0); active = true; } }
    void restore() {
        clearPending();
        if (active) { tcsetattr(STDIN_FILENO, TCSANOW, &originalTerm); active = false; }
    }
    void clearPending() { pendingStart = pendingEnd = 0; }
    bool readTimedByte(unsigned char& outByte) {
        if (!active) return false;
        applyTerm(0, 1);
        ssize_t bytesRead = readRetry(&outByte, 1);
        applyTerm(1, 0);
        return bytesRead == 1;
    }
    bool readPendingOrTimed(unsigned char& outByte) {
        if (pendingStart < pendingEnd) { outByte = static_cast<unsigned char>(pendingBuffer[pendingStart++]); return true; }
        return readTimedByte(outByte);
    }

    char pendingBuffer[16] = {};
    ssize_t pendingStart = 0, pendingEnd = 0;

private:
    void applyTerm(cc_t minBytes, cc_t timeout) {
        termios mode = originalTerm;
        mode.c_lflag &= ~(ICANON | ECHO | ISIG);
        mode.c_cc[VMIN] = minBytes;
        mode.c_cc[VTIME] = timeout;
        tcsetattr(STDIN_FILENO, TCSANOW, &mode);
    }

    termios originalTerm{};
    bool hasSavedTerm = false, active = false;
};

#endif

static char toLowerChar(char character) { return (character >= 'A' && character <= 'Z') ? static_cast<char>(character + ('a' - 'A')) : character; }

static bool parseExact(const string& text, int* outInt, double* outDouble) {
    if (text.empty()) return false;
    bool hasDigit = false, hasDot = false;
    for (size_t index = (text[0] == '+' || text[0] == '-') ? 1 : 0; index < text.size(); ++index) {
        char character = text[index];
        if (character >= '0' && character <= '9') hasDigit = true;
        else if (outDouble != nullptr && character == '.' && !hasDot) hasDot = true;
        else return false;
    }
    if (!hasDigit) return false;
    try {
        if (outInt != nullptr) *outInt = stoi(text);
        else *outDouble = stod(text);
        return true;
    } catch (...) { return false; }
}

bool Util::parseNumber(const string& text, int& outValue) { return parseExact(text, &outValue, nullptr); }
bool Util::parseNumber(const string& text, double& outValue) { return parseExact(text, nullptr, &outValue); }

string Util::readPassword(const string& prompt) {
    cout << prompt << flush;

    RawModeGuard rawGuard;
    string password;
    if (!rawGuard.isActive()) {
        for (unsigned char character : readLine("", false)) if (character >= 32 && character <= 126) password.push_back(static_cast<char>(character));
        cout << "\n";
        return password;
    }

    while (true) {
        unsigned char character = 0;
#ifdef _WIN32
        character = readRawByte();
        if (character == 0 || character == 224) { readRawByte(); continue; }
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
                while (rawGuard.readTimedByte(nextByte) && nextByte >= 0x20 && nextByte <= 0x3F) {}
                continue;
            }
            character = nextByte;
#else
            continue;
#endif
        }
        if (character == '\n' || character == '\r' || (character == 4 && !password.empty())) break;
        if (character == 127 || character == '\b') {
            if (!password.empty()) { password.pop_back(); cout << "\b \b" << flush; }
        } else if (character == 3 || (character == 4 && password.empty())) throw ExitSignal{};
        else if (character >= 32 && character <= 126) { password.push_back(static_cast<char>(character)); cout << '*' << flush; }
    }
    cout << "\n";
    return password;
}

static int readKey(RawModeGuard& rawGuard) {
    unsigned char firstByte = 0;
#ifdef _WIN32
    firstByte = readRawByte();
    if (firstByte == 0 || firstByte == 224) {
        switch (readRawByte()) {
            case 72: return KEY_UP;    case 80: return KEY_DOWN;
            case 75: return KEY_LEFT;  case 77: return KEY_RIGHT;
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
        if (!rawGuard.readPendingOrTimed(nextByte)) {
            rawGuard.clearPending();
            return KEY_ESCAPE;
        }
        if (nextByte == '[' || nextByte == 'O') {
            int parameterBytes = 0;
            while (rawGuard.readPendingOrTimed(nextByte)) {
                if (nextByte >= 0x20 && nextByte <= 0x3F) { ++parameterBytes; continue; }
                if (parameterBytes == 0 && nextByte >= 'A' && nextByte <= 'D') {
                    static constexpr int arrowKeys[] = { KEY_UP, KEY_DOWN, KEY_RIGHT, KEY_LEFT };
                    return arrowKeys[nextByte - 'A'];
                }
                break;
            }
            return 0;
        }
        if (fromBuffer) --rawGuard.pendingStart;
        else { rawGuard.pendingBuffer[0] = static_cast<char>(nextByte); rawGuard.pendingStart = 0; rawGuard.pendingEnd = 1; }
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
    if (!getline(cin, raw)) { if (cin.eof()) throw ExitSignal{}; cin.clear(); return ""; }
    size_t writeIndex = 0;
    for (size_t index = 0; index < raw.length(); ++index) {
        unsigned char character = static_cast<unsigned char>(raw[index]);
        if (character == '\t') raw[writeIndex++] = ' ';
        else if (character == 27) {
            if (index + 1 < raw.length() && (raw[index + 1] == '[' || raw[index + 1] == 'O')) {
                index += 2;
                while (index < raw.length() && static_cast<unsigned char>(raw[index]) >= 0x20 &&
                       static_cast<unsigned char>(raw[index]) <= 0x3F) ++index;
            }
        } else if (character >= 32 && character != 127) raw[writeIndex++] = static_cast<char>(character);
    }
    raw.resize(writeIndex);
    return shouldTrim ? trim(raw) : raw;
}

bool Util::confirm(const string& prompt) {
    string response = readLine(prompt);
    return !response.empty() && toLowerChar(response[0]) == 'y';
}

bool Util::confirm(const string& header, const string& body, const string& prompt,
                   int width, char fillChar, bool showDivider) {
    printHeader(header, width, fillChar, body, showDivider);
    return confirm(prompt);
}

void Util::pause() { readLine("Press Enter to continue...", false); clearScreen(); }
void Util::showMessage(const string& message, bool isError) { clearScreen(); (isError ? cerr : cout) << message << "\n\n"; pause(); }

static int utf8DisplayLength(const char* text, size_t byteLength) {
    int count = 0;
    for (size_t index = 0; index < byteLength; ++index) {
        if ((static_cast<unsigned char>(text[index]) & 0xC0) != 0x80) ++count;
    }
    return count;
}

int Util::utf8Length(const string& text) { return utf8DisplayLength(text.data(), text.length()); }

static string formatHeader(const string& title, int width, char fillChar) {
    int padding = (std::max)(0, width - Util::utf8Length(title) - 2);
    return string(padding / 2, fillChar) + " " + title + " " + string(padding - padding / 2, fillChar) + "\n";
}

void Util::showCard(const string& title, const string& body, int width) {
    clearScreen();
    width = (std::max)(width, utf8Length(title) + 4);
    cout << formatHeader(title, width, '=') << body << string(width, '=') << "\n";
    pause();
}

void Util::printHeader(const string& title, int width, char fillChar, const string& body, bool showDivider) {
    cout << formatHeader(title, width, fillChar) << body;
    if (showDivider) cout << string(width, '-') << "\n";
}

string Util::trim(const string& text) {
    size_t start = text.find_first_not_of(" \t\r\n");
    return (start == string::npos) ? "" : text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

string Util::pad(string text, int width, bool alignRight) {
    int missing = width - utf8Length(text);
    return (missing <= 0) ? text
        : (alignRight ? (string(static_cast<size_t>(missing), ' ') + text)
                      : (text + string(static_cast<size_t>(missing), ' ')));
}

string Util::truncateUtf8(const string& text, int maxChars) {
    if (utf8Length(text) <= maxChars) return text;
    int targetChars = (maxChars <= 3) ? maxChars : (maxChars - 3), seenChars = 0;
    size_t byteCut = 0;
    while (byteCut < text.length()) {
        if ((static_cast<unsigned char>(text[byteCut]) & 0xC0) != 0x80) {
            if (seenChars == targetChars) break;
            ++seenChars;
        }
        ++byteCut;
    }
    return text.substr(0, byteCut) + (maxChars <= 3 ? "" : "...");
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

void Util::showQueryError(const string& errorContext, const char* message, int errorNumber) {
    if (!errorContext.empty()) showMessage("[ERROR] " + errorContext + ": " + (errorNumber == 1062 ? "Duplicate value already exists." : message), true);
}

string Util::promptTextUpdate(const string& header, const string& currentLabel,
                              const string& currentValue, const string& prompt,
                              bool allowZeroCancel, int maxLength, char fillChar) {
    if (!header.empty()) printHeader(header, 55, fillChar, currentValue.empty() ? "" : ("Current " + currentLabel + ": " + currentValue + "\n\n"));
    string newValue = readLine(prompt);
    if (newValue.empty() || (allowZeroCancel && newValue == "0") || (!currentValue.empty() && newValue == currentValue)) return "";
    if (maxLength > 0 && utf8Length(newValue) > maxLength) {
        showMessage("[ERROR] " + currentLabel + " must be at most " + to_string(maxLength) + " characters.");
        return "";
    }
    return newValue;
}

string Util::promptReasonConfirm(const string& header, const string& warning,
                                 const string& reasonPrompt, const string& confirmPrompt, int width) {
    printHeader(header, width, '-', warning + "\n\n");
    string reason = promptTextUpdate("", "Reason", "", reasonPrompt, true, 255);
    return (!reason.empty() && confirm(confirmPrompt)) ? reason : "";
}

// --- Interactive Select Menu ---

int Util::selectMenuItems(const string& title, const MenuItem items[], int itemCount,
                          int width, const string& headerText, bool horizontal) {
    const MenuItem* activeItems[16];
    int optionCount = 0;
    for (int index = 0; index < itemCount && optionCount < 16; ++index) {
        if (!items[index].label.empty()) activeItems[optionCount++] = &items[index];
    }
    if (optionCount == 0) return 0;

    RawModeGuard rawGuard;
    int selected = rawGuard.isActive() ? 0 : -1;
    if (!title.empty()) width = (std::max)(width, utf8Length(title) + 4);
    while (true) {
        string frame;
        if (!title.empty()) frame += formatHeader(title, width, '=');
        if (!headerText.empty()) frame += headerText + string(width, title.empty() ? '=' : '-') + "\n";
        if (horizontal) {
            string buttonRow;
            for (int index = 0; index < optionCount; ++index) {
                if (index > 0) buttonRow += "    ";
                const string& label = activeItems[index]->label;
                buttonRow += (selected < 0) ? (to_string(index + 1) + ". " + label)
                                            : (index == selected ? "[> " + label + " <]" : " [ " + label + " ] ");
            }
            frame += string((std::max)(0, width - utf8Length(buttonRow)) / 2, ' ') + buttonRow + "\n";
        } else {
            for (int index = 0; index < optionCount; ++index) {
                frame += string(selected < 0 ? "" : (index == selected ? "  > " : "    "))
                       + to_string(index + 1) + ". " + activeItems[index]->label + "\n";
            }
        }
        frame += string(width, '=') + "\n"
               + (selected < 0 ? "" : (horizontal ? "[Left/Right] Navigate  [Enter] Select\n" : "[Arrows] Navigate  [Enter] Select\n"));
        clearScreen();
        cout << frame << flush;

        if (selected < 0) {
            int choice = -1;
            if (parseNumber(readLine("Enter your choice: "), choice) && choice >= 1 && choice <= optionCount) {
                clearScreen();
                return activeItems[choice - 1]->action;
            }
            continue;
        }
        while (true) {
            int key = readKey(rawGuard);
            bool isNext = (key == KEY_DOWN || (horizontal && key == KEY_RIGHT));
            if (isNext || key == KEY_UP || (horizontal && key == KEY_LEFT)) {
                selected = (selected + (isNext ? 1 : optionCount - 1)) % optionCount;
                break;
            }
            if (key == KEY_ENTER) { clearScreen(); return activeItems[selected]->action; }
        }
    }
}

// --- Paginated Table ---

struct SavedPageState { string title; int page = 0, selected = 0; string searchQuery; };

static vector<SavedPageState> savedPageStates;

static string toLowerText(string text) {
    for (char& character : text) character = toLowerChar(character);
    return text;
}

static bool matchLowerChar(char leftChar, char rightChar) { return toLowerChar(leftChar) == rightChar; }

static void rebuildMatches(const mysqlpp::StoreQueryResult& result, int displayColumns,
                           const string& rawQuery, SavedPageState& state, vector<int>& matchedRows,
                           bool resetCursor = false) {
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
    if (resetCursor) state.page = state.selected = 0;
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
        columnWidths[column] = Util::utf8Length(result.field_name(column));
        for (int index = 0; index < rowCount; ++index) {
            const mysqlpp::String& cell = result[(rows != nullptr) ? rows[index] : index][column];
            columnWidths[column] = (std::max)(columnWidths[column], cell.is_null() ? 1 : utf8DisplayLength(cell.c_str(), cell.length()));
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
    body += "\n" + string(static_cast<size_t>(minWidth), '-') + "\n";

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
    int totalRows = static_cast<int>(result.size()), shownRows = (std::min)(totalRows, std::clamp(Settings::pageSize, 1, 100));
    string body = formatTableBody(
        result, nullptr, shownRows,
        std::clamp(displayColumns, 0, (std::min)(16, static_cast<int>(result.num_fields()))), -1, minWidth);
    if (shownRows < totalRows) body += "  ... and " + to_string(totalRows - shownRows) + " more " + itemWord + "(s)\n";
    return body;
}

void Util::clearPageState(const string& title) {
    if (title.empty()) { savedPageStates.clear(); return; }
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
        for (SavedPageState& entry : savedPageStates) {
            if (entry.title == config.title) { statePtr = &entry; break; }
        }
        if (statePtr == &localState) {
            savedPageStates.push_back(localState);
            statePtr = &savedPageStates.back();
        }
    }
    SavedPageState& state = *statePtr;
    if (result.empty()) state = { state.title, 0, 0, "" };

    int displayColumns = (std::min)(16, (config.columnCount > 0)
        ? (std::min)(config.columnCount, static_cast<int>(result.num_fields()))
        : static_cast<int>(result.num_fields()));
    int pageSize = std::clamp(Settings::pageSize, 1, 100);

    vector<int> matchedRows;
    matchedRows.reserve(result.size());
    rebuildMatches(result, displayColumns, state.searchQuery, state, matchedRows);

    RawModeGuard rawGuard;
    bool isRaw = rawGuard.isActive();
    const char* separator = isRaw ? "  " : " | ";
    while (true) {
        int matchCount = static_cast<int>(matchedRows.size()), totalPages = (std::max)(1, (matchCount + pageSize - 1) / pageSize);
        state.page = std::clamp(state.page, 0, totalPages - 1);
        int startIndex = state.page * pageSize, rowsOnPage = std::clamp(matchCount - startIndex, 0, pageSize);
        const int* pageRows = (rowsOnPage > 0) ? (matchedRows.data() + startIndex) : nullptr;

        state.selected = (!isRaw || isReadOnly) ? -1 : (rowsOnPage == 0 ? 0 : std::clamp(state.selected, 0, rowsOnPage - 1));
        string footer = (!isRaw ? (totalPages > 1 ? "[1] Prev | [2] Next | " : "")
                                : (isReadOnly ? (totalPages > 1 ? "[Arrows] Page  " : "") : (rowsOnPage > 0 ? "[Arrows] Navigate  " : "")))
                      + (!result.empty() ? (string("[S] Search") + separator) : "")
                      + (isReadOnly
                          ? (!isRaw ? "[0/Enter] Back"
                                    : (state.searchQuery.empty() ? "[Enter/Esc] Back" : "[Enter] Back  [Esc] Clear Search"))
                          : ((config.allowAdd ? ("[A] " + config.addLabel + separator) : "")
                             + (rowsOnPage > 0 ? (string(isRaw ? "[Enter] " : "[E] ") + config.actionLabel + separator) : "")
                             + (config.allowDelete && rowsOnPage > 0 ? (string("[D] Delete") + separator) : "")
                             + (!isRaw ? "[0] Cancel" : (string("[Esc] ") + (state.searchQuery.empty() ? "Cancel" : "Clear Search")))));

        string headerTitle = (totalPages > 1)
            ? (config.title + " (Page " + to_string(state.page + 1) + "/" + to_string(totalPages) + ")")
            : config.title;
        string filterBanner = state.searchQuery.empty()
            ? ""
            : ("  Search: \"" + state.searchQuery + "\" (" + to_string(matchCount) + " match(es))");
        string emptyText = !state.searchQuery.empty()
            ? ("No matching records found for \"" + state.searchQuery + "\".")
            : (!config.emptyMessage.empty() ? config.emptyMessage : "No records found.");
        int totalWidth = (std::max)((std::max)(isRaw ? 60 : 74, static_cast<int>(footer.length())), utf8Length(headerTitle) + 4);
        if (!filterBanner.empty()) totalWidth = (std::max)(totalWidth, utf8Length(filterBanner) + 2);
        if (rowsOnPage == 0) totalWidth = (std::max)(totalWidth, utf8Length(emptyText) + 4);
        string tableBody = formatTableBody(result, pageRows, rowsOnPage, displayColumns, state.selected, totalWidth, emptyText);
        clearScreen();
        cout << formatHeader(headerTitle, totalWidth, '=')
             << (filterBanner.empty() ? "" : (filterBanner + "\n" + string(totalWidth, '-') + "\n"))
             << tableBody << string(totalWidth, isRaw ? '=' : '-') << "\n" << footer << "\n"
             << (isRaw ? "" : (string(totalWidth, '=') + "\n")) << flush;

        if (!isRaw) {
            string command = toLowerText(readLine("Enter your choice: "));
            if (command == "1" && state.page > 0) state.page--;
            else if (command == "2" && state.page + 1 < totalPages) state.page++;
            else if (command == "s" && !result.empty()) rebuildMatches(result, displayColumns, readLine("Enter search keyword (leave blank to clear): "), state, matchedRows, true);
            else if (command == "0" || (isReadOnly && command.empty())) return finishPaginate(state, PAGE_CANCEL);
            else if (!isReadOnly && command == "a" && config.allowAdd) return finishPaginate(state, PAGE_ADD);
            else if (!isReadOnly && (command == "e" || (command == "d" && config.allowDelete)) && rowsOnPage > 0) {
                int action = (command == "d") ? PAGE_DELETE : PAGE_SELECT;
                command = readLine("Enter ID (or 0 to cancel): ");
                if (command.empty() || command == "0") continue;
                int targetID = 0;
                if (!parseNumber(command, targetID) || targetID <= 0) { showMessage("[ERROR] Invalid ID."); continue; }
                for (int index = 0; index < matchCount; ++index) {
                    if (static_cast<int>(result[matchedRows[index]][0]) == targetID) return finishPaginate(state, action, matchedRows[index], targetID);
                }
                showMessage("[ERROR] ID #" + to_string(targetID) + " does not exist in the current list.");
            }
            continue;
        }

        while (true) {
            int key = readKey(rawGuard);
            if (!isReadOnly && (key == KEY_UP || key == KEY_DOWN) && rowsOnPage > 0) {
                int nextGlobalIndex = (startIndex + state.selected + (key == KEY_DOWN ? 1 : matchCount - 1)) % matchCount;
                state.page = nextGlobalIndex / pageSize;
                state.selected = nextGlobalIndex % pageSize;
                break;
            } else if ((key == KEY_LEFT || key == KEY_RIGHT || (isReadOnly && (key == KEY_UP || key == KEY_DOWN))) && totalPages > 1) {
                state.page = (state.page + ((key == KEY_RIGHT || key == KEY_DOWN) ? 1 : totalPages - 1)) % totalPages;
                state.selected = isReadOnly ? -1 : 0;
                break;
            } else if (key == KEY_SEARCH && !result.empty()) {
                rawGuard.restore();
                rebuildMatches(result, displayColumns, readLine("\nSearch keyword (leave blank to clear): "), state, matchedRows, true);
                rawGuard.enable();
                break;
            } else if (!isReadOnly && key == KEY_ADD && config.allowAdd) return finishPaginate(state, PAGE_ADD);
            else if (key == KEY_ENTER && isReadOnly) return finishPaginate(state, PAGE_CANCEL);
            else if (!isReadOnly && (key == KEY_ENTER || (key == KEY_DELETE && config.allowDelete)) && rowsOnPage > 0) {
                int rowIndex = pageRows[state.selected];
                return finishPaginate(state, key == KEY_DELETE ? PAGE_DELETE : PAGE_SELECT, rowIndex, static_cast<int>(result[rowIndex][0]));
            } else if (key == KEY_ESCAPE) {
                if (state.searchQuery.empty()) return finishPaginate(state, PAGE_CANCEL);
                rawGuard.clearPending();
                rebuildMatches(result, displayColumns, "", state, matchedRows, true);
                break;
            }
        }
    }
}
