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

static bool isInteractive() {
    return true;
}

struct RawModeGuard {
    bool isActive() const { return true; }
    void enable() {}
    void restore() {}
};

static bool readRawByte(unsigned char& outByte) {
    outByte = static_cast<unsigned char>(_getch());
    return true;
}

#else
#include <termios.h>
#include <unistd.h>

static bool isInteractive() {
    return isatty(STDIN_FILENO) != 0;
}

static void clearScreen() {
    if (isInteractive()) cout << "\033[2J\033[H";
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
        rawTerm.c_lflag &= ~(ICANON | ECHO);
        rawTerm.c_cc[VMIN] = 1;
        rawTerm.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &rawTerm);
        active = true;
    }
    void restore() {
        if (active) {
            tcsetattr(STDIN_FILENO, TCSANOW, &originalTerm);
            active = false;
        }
    }

private:
    termios originalTerm{};
    bool hasSavedTerm = false;
    bool active = false;
};

static bool readRawByte(unsigned char& outByte) {
    return read(STDIN_FILENO, &outByte, 1) == 1;
}
#endif

static char toLowerChar(char character) {
    return (character >= 'A' && character <= 'Z') ? static_cast<char>(character + ('a' - 'A')) : character;
}

template <typename ValueType, typename ParseFunc>
static ValueType parseNumericInput(const string& prompt, ParseFunc parseFunc) {
    string text = Util::readLine(prompt);
    if (text.empty()) return static_cast<ValueType>(-1);
    try {
        size_t parsedLength = 0;
        ValueType parsed = parseFunc(text, &parsedLength);
        return (parsedLength == text.size()) ? parsed : static_cast<ValueType>(-1);
    } catch (...) {
        return static_cast<ValueType>(-1);
    }
}

template <>
int Util::getInput<int>(const string& prompt) {
    return parseNumericInput<int>(prompt, [](const string& text, size_t* length) { return stoi(text, length); });
}

template <>
double Util::getInput<double>(const string& prompt) {
    double parsed = parseNumericInput<double>(prompt, [](const string& text, size_t* length) { return stod(text, length); });
    return ((parsed - parsed) == 0.0) ? parsed : -1.0;
}

string Util::readPassword(const string& prompt) {
    cout << prompt << flush;

    RawModeGuard rawGuard;
    if (!rawGuard.isActive()) return readLine("", false);

    string password;
    unsigned char character = 0;
    while (readRawByte(character) && character != '\n' && character != '\r') {
        if (character == 127 || character == '\b') {
            if (!password.empty()) {
                password.pop_back();
                cout << "\b \b" << flush;
            }
        } else if (character == 3 || (character == 4 && password.empty())) {
            rawGuard.restore();
            exit(0);
        } else if (character == 4) {
            break;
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
    if (!readRawByte(firstByte)) return 0;
    if (firstByte == 0 || firstByte == 224) {
        unsigned char code = 0;
        if (!readRawByte(code)) return 0;
        switch (code) {
            case 72: return KEY_UP;
            case 80: return KEY_DOWN;
            case 75: return KEY_LEFT;
            case 77: return KEY_RIGHT;
            default: return 0;
        }
    }
#else
    char keyBuffer[3] = {0, 0, 0};
    ssize_t bytesRead = read(STDIN_FILENO, keyBuffer, sizeof(keyBuffer));
    if (bytesRead <= 0) {
        rawGuard.restore();
        exit(0);
    }
    if (bytesRead == 3 && keyBuffer[0] == 27 && keyBuffer[1] == '[') {
        switch (keyBuffer[2]) {
            case 'A': return KEY_UP;
            case 'B': return KEY_DOWN;
            case 'C': return KEY_RIGHT;
            case 'D': return KEY_LEFT;
            default:  return 0;
        }
    }
    if (bytesRead != 1) return 0;
    firstByte = static_cast<unsigned char>(keyBuffer[0]);
#endif

    switch (toLowerChar(static_cast<char>(firstByte))) {
        case '\r': case '\n': return KEY_ENTER;
        case 27:  return KEY_ESCAPE;
        case 's': case '/': return KEY_SEARCH;
        case 'a': return KEY_ADD;
        case 'd': return KEY_DELETE;
        case 3:   rawGuard.restore(); exit(0);
        default:  return 0;
    }
}

string Util::readLine(const string& prompt, bool shouldTrim) {
    if (!prompt.empty()) cout << prompt;
    string line;
    if (!getline(cin, line)) {
        if (cin.eof()) exit(0);
        cin.clear();
        return "";
    }
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return shouldTrim ? trim(line) : line;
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

static string formatHeader(const string& title, int width, char fillChar) {
    int neededWidth = static_cast<int>(title.length()) + 2;
    int padding = (width > neededWidth) ? (width - neededWidth) : 0;
    int leftPad = padding / 2;
    return string(leftPad, fillChar) + " " + title + " " + string(padding - leftPad, fillChar) + "\n";
}

void Util::showCard(const string& title, const string& body, int width) {
    clearScreen();
    cout << formatHeader(title, width, '=') << body << string(width, '=') << "\n";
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

string Util::padRight(string text, int width) {
    if (static_cast<int>(text.length()) < width) text.resize(width, ' ');
    return text;
}

string Util::formatNumber(double value, int decimals) {
    if ((value - value) != 0.0 || value > 1e13 || value < -1e13) value = 0.0;
    int fixedDecimals = (decimals < 0) ? 2 : std::clamp(decimals, 0, 4);
    long long scale = 1;
    for (int step = 0; step < fixedDecimals; ++step) scale *= 10;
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

string Util::promptTextUpdate(const string& header, const string& currentLabel,
                              const string& currentValue, const string& prompt,
                              bool allowZeroCancel) {
    printHeader(header, 55, '-');
    cout << "Current " << currentLabel << ": " << currentValue << "\n\n";
    string newValue = readLine(prompt);
    if (newValue.empty() || (allowZeroCancel && newValue == "0") || newValue == currentValue) return "";
    return newValue;
}

string Util::promptReasonConfirm(const string& header, const string& warning,
                                 const string& reasonPrompt, const string& confirmPrompt, int width) {
    printHeader(header, width, '-');
    if (!warning.empty()) cout << warning << "\n\n";
    string reason = readLine(reasonPrompt);
    if (reason.empty() || reason == "0" || !confirm(confirmPrompt)) return "";
    return reason;
}

// --- Interactive Select Menu ---

static void renderMenu(const string& title, const vector<const Util::MenuItem*>& activeItems,
                       int width, const string& headerText,
                       int selected, bool horizontal, const char* footerHint = "") {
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
        int leftPadding = (width > static_cast<int>(buttonRow.length()))
                              ? (width - static_cast<int>(buttonRow.length())) / 2 : 0;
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

    int optionCount = static_cast<int>(activeItems.size());
    if (!isInteractive()) {
        while (true) {
            renderMenu(title, activeItems, width, headerText, -1, horizontal);
            int choice = getInput("Enter your choice: ");
            if (choice >= 1 && choice <= optionCount) {
                clearScreen();
                return activeItems[choice - 1]->action;
            }
        }
    }

    RawModeGuard rawGuard;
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

static SavedPageState savedPageStates[16];
static int savedPageCount = 0;
static int nextEvictSlot = 0;

static string toLowerText(string text) {
    for (char& character : text) character = toLowerChar(character);
    return text;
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
            matched = (std::search(cellText, cellEnd, lowerQuery.begin(), lowerQuery.end(),
                                   [](char leftChar, char rightChar) {
                                       return toLowerChar(leftChar) == rightChar;
                                   }) != cellEnd);
        }
        if (matched) matchedRows.push_back(row);
    }
}

static void appendPadded(string& target, const char* text, size_t textLength, int width) {
    target.append(text, textLength);
    if (static_cast<int>(textLength) < width) target.append(static_cast<size_t>(width - static_cast<int>(textLength)), ' ');
}

static string formatTableBody(const mysqlpp::StoreQueryResult& result, const int* rows,
                              int rowCount, int displayColumns, int selected,
                              int& minWidth, const string& emptyText = "") {
    int columnWidths[16] = {0};
    int tableWidth = 2;
    for (int column = 0; column < displayColumns; ++column) {
        columnWidths[column] = static_cast<int>(result.field_name(column).length());
        for (int index = 0; index < rowCount; ++index) {
            int rowIndex = (rows != nullptr) ? rows[index] : index;
            int cellLength = result[rowIndex][column].is_null() ? 1 : static_cast<int>(result[rowIndex][column].length());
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
            int rowIndex = (rows != nullptr) ? rows[index] : index;
            body += (index == selected) ? "> " : "  ";
            for (int column = 0; column < displayColumns; ++column) {
                const mysqlpp::String& cell = result[rowIndex][column];
                if (cell.is_null()) appendPadded(body, "-", 1, columnWidths[column] + 2);
                else appendPadded(body, cell.c_str(), cell.length(), columnWidths[column] + 2);
            }
            body += "\n";
        }
    }
    return body;
}

string Util::formatTablePreview(const mysqlpp::StoreQueryResult& result, int displayColumns,
                                int& minWidth, const char* itemWord) {
    int totalRows = static_cast<int>(result.size());
    int shownRows = (std::min)(totalRows, std::clamp(Settings::pageSize > 0 ? Settings::pageSize : 10, 1, 100));
    string body = formatTableBody(result, nullptr, shownRows, std::clamp(displayColumns, 0, 16), -1, minWidth);
    if (shownRows < totalRows) body += "  ... and " + to_string(totalRows - shownRows) + " more " + itemWord + "(s)\n";
    return body;
}

static void renderPageTable(const mysqlpp::StoreQueryResult& result, const int* rows,
                            int rowCount, int totalMatches, int totalPages, int displayColumns,
                            const SavedPageState& state, const Util::PageConfig& config,
                            int minWidth, const string& footerLine) {
    string headerTitle = (totalPages > 1)
        ? (config.title + " (Page " + to_string(state.page + 1) + "/" + to_string(totalPages) + ")")
        : config.title;
    string filterBanner = state.searchQuery.empty()
        ? ""
        : ("  Search: \"" + state.searchQuery + "\" (" + to_string(totalMatches) + " match(es))");
    string emptyText = !state.searchQuery.empty()
        ? ("No matching records found for \"" + state.searchQuery + "\".")
        : (!config.emptyMessage.empty() ? config.emptyMessage : "No records found.");

    int totalWidth = (std::max)(minWidth, static_cast<int>(headerTitle.length()) + 4);
    if (!filterBanner.empty()) totalWidth = (std::max)(totalWidth, static_cast<int>(filterBanner.length()) + 2);

    string tableBody = formatTableBody(result, rows, rowCount, displayColumns, state.selected, totalWidth, emptyText);
    string frame = formatHeader(headerTitle, totalWidth, '=');
    if (!filterBanner.empty()) frame += filterBanner + "\n" + string(totalWidth, '-') + "\n";
    frame += tableBody + string(totalWidth, (state.selected < 0) ? '-' : '=') + "\n" + footerLine;
    if (state.selected < 0 && !footerLine.empty()) frame += string(totalWidth, '=') + "\n";

    clearScreen();
    cout << frame << flush;
}

void Util::clearPageState(const string& title) {
    if (title.empty()) {
        savedPageCount = 0;
        nextEvictSlot = 0;
        return;
    }
    for (int index = 0; index < savedPageCount; ++index) {
        if (savedPageStates[index].title == title) {
            savedPageStates[index] = { title, 0, 0, "" };
            return;
        }
    }
}

static Util::PageChoice finishPaginate(SavedPageState& state, const Util::PageConfig& config,
                                       int action, int rowIndex = -1, int returnID = 0) {
    if (action == Util::PAGE_CANCEL || (action == Util::PAGE_SELECT && config.resetOnSelect)) {
        state = { state.title, 0, 0, "" };
    }
    clearScreen();
    return { action, returnID, rowIndex };
}

Util::PageChoice Util::paginate(const mysqlpp::StoreQueryResult& result, const PageConfig& config) {
    if (!result) return {};
    if (result.empty() && !config.allowAdd) {
        if (!config.emptyMessage.empty()) showMessage(config.emptyMessage);
        return {};
    }

    bool isReadOnly = config.actionLabel.empty();
    SavedPageState localState = { config.title, 0, -1, "" };
    SavedPageState* statePtr = &localState;
    if (!isReadOnly) {
        int stateSlot = -1;
        for (int index = 0; index < savedPageCount && stateSlot < 0; ++index) {
            if (savedPageStates[index].title == config.title) stateSlot = index;
        }
        if (stateSlot < 0) {
            stateSlot = (savedPageCount < 16) ? savedPageCount++ : (nextEvictSlot++ % 16);
            savedPageStates[stateSlot] = { config.title, 0, 0, "" };
        }
        statePtr = &savedPageStates[stateSlot];
    }
    SavedPageState& state = *statePtr;

    int totalColumns = static_cast<int>(result.num_fields());
    int displayColumns = std::clamp((config.columnCount > 0 && config.columnCount <= totalColumns) ? config.columnCount : totalColumns, 0, 16);
    int pageSize = std::clamp(Settings::pageSize > 0 ? Settings::pageSize : 10, 1, 100);

    vector<int> matchedRows;
    matchedRows.reserve(result.size());
    rebuildMatches(result, displayColumns, state.searchQuery, state, matchedRows);

    bool interactive = isInteractive();
    RawModeGuard rawGuard;
    if (!interactive) rawGuard.restore();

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
                          + string("[S] Search | ");
            if (isReadOnly) {
                footer += "[0/Enter] Back";
            } else {
                footer += (config.allowAdd ? ("[A] " + config.addLabel + " | ") : "")
                        + "[E] " + config.actionLabel + " | "
                        + (config.allowDelete ? "[D] Delete | " : "")
                        + "[0] Cancel";
            }
            renderPageTable(result, pageRows, rowsOnPage, matchCount, totalPages, displayColumns,
                            state, config, (std::max)(74, static_cast<int>(footer.length())), footer + "\n");

            string command = toLowerText(readLine("Enter your choice: "));
            if (command == "1" && state.page > 0) state.page--;
            else if (command == "2" && state.page + 1 < totalPages) state.page++;
            else if (command == "s") {
                rebuildMatches(result, displayColumns, readLine("Enter search keyword (leave blank to clear): "), state, matchedRows);
                state.page = 0;
                state.selected = -1;
            } else if (isReadOnly) {
                if (command == "0" || command.empty()) return finishPaginate(state, config, PAGE_CANCEL);
            } else if (command == "a" && config.allowAdd) {
                return finishPaginate(state, config, PAGE_ADD);
            } else if (command == "e" || (command == "d" && config.allowDelete)) {
                if (matchCount == 0) {
                    showMessage("[INFO] No records available.");
                    continue;
                }
                int targetID = getInput("Enter ID (or 0 to cancel): ");
                if (targetID <= 0) continue;
                int matchedRow = -1;
                for (int index = 0; index < matchCount && matchedRow < 0; ++index) {
                    if (static_cast<int>(result[matchedRows[index]][0]) == targetID) matchedRow = matchedRows[index];
                }
                if (matchedRow >= 0) return finishPaginate(state, config, command == "d" ? PAGE_DELETE : PAGE_SELECT, matchedRow, targetID);
                showMessage("[ERROR] ID #" + to_string(targetID) + " does not exist in the current list.");
            } else if (command == "0") {
                return finishPaginate(state, config, PAGE_CANCEL);
            }
            continue;
        }

        state.selected = (isReadOnly || rowsOnPage == 0) ? (isReadOnly ? -1 : 0) : std::clamp(state.selected, 0, rowsOnPage - 1);
        if (needsRedraw) {
            string hint;
            if (isReadOnly) {
                if (totalPages > 1) hint += "[Arrows] Page  ";
                if (!result.empty()) hint += "[S] Search  ";
                hint += state.searchQuery.empty() ? "[Enter/Esc] Back" : "[Enter] Back  [Esc] Clear Search";
            } else {
                if (rowsOnPage > 0) hint += "[Arrows] Navigate  ";
                if (!result.empty()) hint += "[S] Search  ";
                if (config.allowAdd) hint += "[A] " + config.addLabel + "  ";
                if (rowsOnPage > 0) hint += "[Enter] " + config.actionLabel + "  ";
                if (config.allowDelete && rowsOnPage > 0) hint += "[D] Delete  ";
                hint += "[Esc] " + string(state.searchQuery.empty() ? "Cancel" : "Clear Search");
            }
            renderPageTable(result, pageRows, rowsOnPage, matchCount, totalPages, displayColumns,
                            state, config, (std::max)(60, static_cast<int>(hint.length())), hint + "\n");
            needsRedraw = false;
        }

        int key = readKey(rawGuard);
        if (!isReadOnly && (key == KEY_UP || key == KEY_DOWN) && rowsOnPage > 0) {
            int nextGlobalIndex = (startIndex + state.selected + (key == KEY_DOWN ? 1 : matchCount - 1)) % matchCount;
            state.page = nextGlobalIndex / pageSize;
            state.selected = nextGlobalIndex % pageSize;
            needsRedraw = true;
        } else if ((key == KEY_LEFT || key == KEY_RIGHT || (isReadOnly && (key == KEY_UP || key == KEY_DOWN))) && totalPages > 1) {
            bool moveForward = (key == KEY_RIGHT || key == KEY_DOWN);
            state.page = (state.page + (moveForward ? 1 : totalPages - 1)) % totalPages;
            state.selected = isReadOnly ? -1 : 0;
            needsRedraw = true;
        } else if (key == KEY_SEARCH && !result.empty()) {
            rawGuard.restore();
            rebuildMatches(result, displayColumns, readLine("\nSearch keyword (leave blank to clear): "), state, matchedRows);
            rawGuard.enable();
            state.page = 0;
            state.selected = isReadOnly ? -1 : 0;
            needsRedraw = true;
        } else if (!isReadOnly && key == KEY_ADD && config.allowAdd) {
            return finishPaginate(state, config, PAGE_ADD);
        } else if (key == KEY_ENTER && isReadOnly) {
            return finishPaginate(state, config, PAGE_CANCEL);
        } else if (!isReadOnly && (key == KEY_ENTER || (key == KEY_DELETE && config.allowDelete)) && rowsOnPage > 0) {
            int rowIndex = pageRows[state.selected];
            return finishPaginate(state, config, key == KEY_DELETE ? PAGE_DELETE : PAGE_SELECT, rowIndex, static_cast<int>(result[rowIndex][0]));
        } else if (key == KEY_ESCAPE) {
            if (!state.searchQuery.empty()) {
                rebuildMatches(result, displayColumns, "", state, matchedRows);
                state.page = 0;
                state.selected = isReadOnly ? -1 : 0;
                needsRedraw = true;
            } else {
                return finishPaginate(state, config, PAGE_CANCEL);
            }
        }
    }
}
