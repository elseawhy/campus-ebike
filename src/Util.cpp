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
    bool isActive() const {
        return true;
    }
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
            termios rawTerm = originalTerm;
            rawTerm.c_lflag &= ~(ICANON | ECHO);
            rawTerm.c_cc[VMIN] = 1;
            rawTerm.c_cc[VTIME] = 0;
            tcsetattr(STDIN_FILENO, TCSANOW, &rawTerm);
            active = true;
        }
    }
    ~RawModeGuard() {
        restore();
    }
    bool isActive() const {
        return active;
    }
    void restore() {
        if (active) {
            tcsetattr(STDIN_FILENO, TCSANOW, &originalTerm);
            active = false;
        }
    }

private:
    termios originalTerm{};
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
    string text = Util::trim(Util::readLine(prompt));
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
    return parseNumericInput<double>(prompt, [](const string& text, size_t* length) { return stod(text, length); });
}

string Util::readPassword(const string& prompt) {
    cout << prompt << flush;

    RawModeGuard rawGuard;
    if (!rawGuard.isActive()) return readLine();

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

static int readKey() {
    RawModeGuard rawGuard;
    if (!rawGuard.isActive()) return 0;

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
    char key[3] = {0, 0, 0};
    ssize_t bytesRead = read(STDIN_FILENO, key, sizeof(key));
    if (bytesRead == 3 && key[0] == 27 && key[1] == '[') {
        switch (key[2]) {
            case 'A': return KEY_UP;
            case 'B': return KEY_DOWN;
            case 'C': return KEY_RIGHT;
            case 'D': return KEY_LEFT;
            default:  return 0;
        }
    }
    if (bytesRead != 1) return 0;
    firstByte = static_cast<unsigned char>(key[0]);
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

string Util::readLine(const string& prompt) {
    if (!prompt.empty()) cout << prompt;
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
    return !response.empty() && toLowerChar(response[0]) == 'y';
}

void Util::pause() {
    readLine("Press Enter to continue...");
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
    int fixedDecimals = (decimals < 0) ? 2 : decimals;
    long long scale = (fixedDecimals == 1) ? 10 : 100;
    long long scaled = static_cast<long long>((value < 0.0 ? -value : value) * scale + 0.5);
    long long fraction = scaled % scale;
    string text = ((value < 0.0 && scaled > 0) ? "-" : "") + to_string(scaled / scale) + "."
                + ((fixedDecimals == 2 && fraction < 10) ? "0" : "") + to_string(fraction);
    if (decimals < 0) {
        while (text.back() == '0') text.pop_back();
        if (text.back() == '.') text.pop_back();
    }
    return text;
}

// --- Interactive Select Menu ---

static void renderMenu(const string& title, const string* const optionPointers[],
                       int optionCount, int width, const string& headerText,
                       int selected, bool horizontal, const char* footerHint = "") {
    string frame;
    if (!title.empty()) frame += formatHeader(title, width, '=');
    if (!headerText.empty()) frame += headerText + string(width, title.empty() ? '=' : '-') + "\n";
    if (horizontal) {
        string buttonRow;
        for (int i = 0; i < optionCount; ++i) {
            if (i > 0) buttonRow += "    ";
            if (selected < 0) buttonRow += to_string(i + 1) + ". " + *optionPointers[i];
            else buttonRow += (i == selected ? "[> " + *optionPointers[i] + " <]" : " [ " + *optionPointers[i] + " ] ");
        }
        int leftPadding = (width > static_cast<int>(buttonRow.length()))
                              ? (width - static_cast<int>(buttonRow.length())) / 2 : 0;
        frame += string(leftPadding, ' ') + buttonRow + "\n";
    } else {
        for (int i = 0; i < optionCount; ++i) {
            frame += string(selected < 0 ? "" : (i == selected ? "  > " : "    "))
                   + to_string(i + 1) + ". " + *optionPointers[i] + "\n";
        }
    }
    frame += string(width, '=') + "\n" + footerHint;
    clearScreen();
    cout << frame << flush;
}

static int selectMenuCore(const string& title, const string* const optionPointers[],
                          int optionCount, int width, const string& headerText, bool horizontal) {
    if (optionCount <= 0) return 0;

    if (!isInteractive()) {
        while (true) {
            renderMenu(title, optionPointers, optionCount, width, headerText, -1, horizontal);
            int choice = Util::getInput("Enter your choice: ");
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
            renderMenu(title, optionPointers, optionCount, width, headerText, selected, horizontal,
                       horizontal ? "[Left/Right] Navigate  [Enter] Select\n" : "[Arrows] Navigate  [Enter] Select\n");
            needsRedraw = false;
        }
        int key = readKey();
        bool isNext = (key == KEY_DOWN || (horizontal && key == KEY_RIGHT));
        if (isNext || key == KEY_UP || (horizontal && key == KEY_LEFT)) {
            selected = (selected + (isNext ? 1 : optionCount - 1)) % optionCount;
            needsRedraw = true;
        } else if (key == KEY_ENTER) {
            clearScreen();
            return selected + 1;
        }
    }
}

int Util::selectMenuWithCount(const string& title, const string options[],
                              int optionCount, int width, const string& headerText, bool horizontal) {
    const string* optionPointers[16];
    int count = (optionCount < 16) ? optionCount : 16;
    for (int i = 0; i < count; ++i) optionPointers[i] = &options[i];
    return selectMenuCore(title, optionPointers, count, width, headerText, horizontal);
}

int Util::selectMenuItems(const string& title, const MenuItem items[],
                          int itemCount, int width, const string& headerText) {
    const string* optionPointers[16];
    int actions[16];
    int activeCount = 0;
    for (int i = 0; i < itemCount && activeCount < 16; ++i) {
        if (!items[i].label.empty()) {
            optionPointers[activeCount] = &items[i].label;
            actions[activeCount++] = items[i].action;
        }
    }
    int choice = selectMenuCore(title, optionPointers, activeCount, width, headerText, false);
    return (choice > 0) ? actions[choice - 1] : 0;
}

// --- Paginated Table ---

struct SavedPageState {
    string title;
    int page = 0;
    int selected = 0;
    string searchQuery;
};

static string toLowerText(string text) {
    for (char& character : text) character = toLowerChar(character);
    return text;
}

static void rebuildMatches(const mysqlpp::StoreQueryResult& result, int displayColumns,
                           const string& lowerQuery, vector<int>& matchedRows) {
    matchedRows.clear();
    for (int row = 0, totalRows = static_cast<int>(result.size()); row < totalRows; ++row) {
        bool matched = lowerQuery.empty();
        for (int column = 0; !matched && column < displayColumns; ++column) {
            const mysqlpp::String& cell = result[row][column];
            if (cell.is_null() || cell.length() < lowerQuery.length()) continue;
            const char* text = cell.c_str();
            size_t limit = cell.length() - lowerQuery.length();
            for (size_t offset = 0; !matched && offset <= limit; ++offset) {
                size_t matchOffset = 0;
                while (matchOffset < lowerQuery.length() &&
                       toLowerChar(text[offset + matchOffset]) == lowerQuery[matchOffset]) {
                    matchOffset++;
                }
                if (matchOffset == lowerQuery.length()) matched = true;
            }
        }
        if (matched) matchedRows.push_back(row);
    }
}

struct PageSlice {
    const int* rows;
    int count;
    int totalMatches;
    int totalPages;
    int displayColumns;
};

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

    string body = "  ";
    for (int column = 0; column < displayColumns; ++column) {
        body += Util::padRight(result.field_name(column), columnWidths[column] + 2);
    }
    body += "\n" + string(minWidth, '-') + "\n";

    if (rowCount == 0) {
        body += "  " + emptyText + "\n";
    } else {
        for (int index = 0; index < rowCount; ++index) {
            int rowIndex = (rows != nullptr) ? rows[index] : index;
            body += (index == selected) ? "> " : "  ";
            for (int column = 0; column < displayColumns; ++column) {
                const mysqlpp::String& cell = result[rowIndex][column];
                body += Util::padRight(cell.is_null() ? "-" : cell.c_str(), columnWidths[column] + 2);
            }
            body += "\n";
        }
    }
    return body;
}

string Util::formatTablePreview(const mysqlpp::StoreQueryResult& result,
                                int displayColumns, int& minWidth) {
    int totalRows = static_cast<int>(result.size());
    int shownRows = (std::min)(totalRows, std::clamp(Settings::pageSize > 0 ? Settings::pageSize : 15, 1, 100));
    string body = formatTableBody(result, nullptr, shownRows, std::clamp(displayColumns, 0, 16), -1, minWidth);
    if (shownRows < totalRows) body += "  ... and " + to_string(totalRows - shownRows) + " more bike(s)\n";
    return body;
}

static void renderPageTable(const mysqlpp::StoreQueryResult& result, const PageSlice& slice,
                            const SavedPageState& state, const Util::PageConfig& config,
                            int minWidth, const string& footerLine = "") {
    string headerTitle = (slice.totalPages > 1)
        ? (config.title + " (Page " + to_string(state.page + 1) + "/" + to_string(slice.totalPages) + ")")
        : config.title;
    string filterBanner = state.searchQuery.empty()
        ? ""
        : ("  Search: \"" + state.searchQuery + "\" (" + to_string(slice.totalMatches) + " match(es))");
    string emptyText = !state.searchQuery.empty()
        ? ("No matching records found for \"" + state.searchQuery + "\".")
        : (!config.emptyMessage.empty() ? config.emptyMessage : "No records found.");

    int totalWidth = (std::max)(minWidth, static_cast<int>(headerTitle.length()) + 4);
    if (!filterBanner.empty()) totalWidth = (std::max)(totalWidth, static_cast<int>(filterBanner.length()) + 2);

    string tableBody = formatTableBody(result, slice.rows, slice.count, slice.displayColumns, state.selected, totalWidth, emptyText);
    string frame = formatHeader(headerTitle, totalWidth, '=');
    if (!filterBanner.empty()) frame += filterBanner + "\n" + string(totalWidth, '-') + "\n";
    frame += tableBody + string(totalWidth, (state.selected < 0) ? '-' : '=') + "\n" + footerLine;
    if (state.selected < 0 && !footerLine.empty()) frame += string(totalWidth, '=') + "\n";

    clearScreen();
    cout << frame << flush;
}

static void applySearchFilter(const mysqlpp::StoreQueryResult& result, int displayColumns,
                              const string& rawQuery, SavedPageState& state, vector<int>& matchedRows) {
    state.searchQuery = Util::trim(rawQuery);
    rebuildMatches(result, displayColumns, toLowerText(state.searchQuery), matchedRows);
    state.page = 0;
    state.selected = 0;
}

static Util::PageChoice finishPaginate(SavedPageState& state, int action, int rowIndex = -1, int returnID = 0) {
    if (action == Util::PAGE_CANCEL) state = { state.title, 0, 0, "" };
    clearScreen();
    return { action, returnID, rowIndex };
}

Util::PageChoice Util::paginate(const mysqlpp::StoreQueryResult& result, const PageConfig& config) {
    if (!result) return {};
    if (config.actionLabel.empty()) {
        SavedPageState state = { config.title, 0, -1, "" };
        PageSlice slice = { nullptr, static_cast<int>(result.size()), 0, 1,
                            std::clamp(static_cast<int>(result.num_fields()), 0, 16) };
        renderPageTable(result, slice, state, config, 60);
        pause();
        return {};
    }
    if (result.empty() && !config.allowAdd) {
        if (!config.emptyMessage.empty()) showMessage(config.emptyMessage);
        return {};
    }

    static SavedPageState savedStates[16];
    static int savedCount = 0;
    static int nextEvictSlot = 0;
    int stateSlot = -1;
    for (int i = 0; i < savedCount && stateSlot < 0; ++i) {
        if (savedStates[i].title == config.title) stateSlot = i;
    }
    if (stateSlot < 0) {
        stateSlot = (savedCount < 16) ? savedCount++ : (nextEvictSlot++ % 16);
        savedStates[stateSlot] = { config.title, 0, 0, "" };
    }
    SavedPageState& state = savedStates[stateSlot];
    int totalColumns = static_cast<int>(result.num_fields());
    int displayColumns = std::clamp((config.columnCount > 0 && config.columnCount <= totalColumns) ? config.columnCount : totalColumns, 0, 16);
    int pageSize = std::clamp(Settings::pageSize > 0 ? Settings::pageSize : 10, 1, 100);

    vector<int> matchedRows;
    matchedRows.reserve(result.size());
    rebuildMatches(result, displayColumns, toLowerText(state.searchQuery), matchedRows);

    bool needsRedraw = true;
    while (true) {
        int matchCount = static_cast<int>(matchedRows.size());
        int totalPages = (std::max)(1, (matchCount + pageSize - 1) / pageSize);
        state.page = std::clamp(state.page, 0, totalPages - 1);
        int startIndex = state.page * pageSize;
        int rowsOnPage = std::clamp(matchCount - startIndex, 0, pageSize);
        PageSlice slice = { (rowsOnPage > 0) ? (matchedRows.data() + startIndex) : nullptr,
                            rowsOnPage, matchCount, totalPages, displayColumns };

        if (!isInteractive()) {
            state.selected = -1;
            string footer = (totalPages > 1 ? "[1] Prev | [2] Next | " : "")
                          + string("[S] Search | ")
                          + (config.allowAdd ? ("[A] " + config.addLabel + " | ") : "")
                          + "[E] " + config.actionLabel + " | "
                          + (config.allowDelete ? "[D] Delete | " : "")
                          + "[0] Cancel";
            renderPageTable(result, slice, state, config, (std::max)(74, static_cast<int>(footer.length())), footer + "\n");

            string command = toLowerText(trim(readLine("Enter your choice: ")));
            if (command == "1" && state.page > 0) state.page--;
            else if (command == "2" && state.page + 1 < totalPages) state.page++;
            else if (command == "s") {
                applySearchFilter(result, displayColumns, readLine("Enter search keyword (leave blank to clear): "), state, matchedRows);
            } else if (command == "a" && config.allowAdd) {
                return finishPaginate(state, PAGE_ADD);
            } else if (command == "e" || (command == "d" && config.allowDelete)) {
                if (matchCount == 0) {
                    showMessage("[INFO] No records available.");
                    continue;
                }
                int targetID = getInput("Enter ID (or 0 to cancel): ");
                if (targetID <= 0) continue;
                int matchedRow = -1;
                for (int i = 0; i < matchCount && matchedRow < 0; ++i) {
                    if (static_cast<int>(result[matchedRows[i]][0]) == targetID) matchedRow = matchedRows[i];
                }
                if (matchedRow >= 0) return finishPaginate(state, command == "d" ? PAGE_DELETE : PAGE_SELECT, matchedRow, targetID);
                showMessage("[ERROR] ID #" + to_string(targetID) + " does not exist in the current list.");
            } else if (command == "0") {
                return finishPaginate(state, PAGE_CANCEL);
            }
            continue;
        }

        state.selected = (rowsOnPage == 0) ? 0 : std::clamp(state.selected, 0, rowsOnPage - 1);
        if (needsRedraw) {
            string hint;
            if (rowsOnPage > 0) hint += "[Arrows] Navigate  ";
            if (!result.empty()) hint += "[S] Search  ";
            if (config.allowAdd) hint += "[A] " + config.addLabel + "  ";
            if (rowsOnPage > 0) hint += "[Enter] " + config.actionLabel + "  ";
            if (config.allowDelete && rowsOnPage > 0) hint += "[D] Delete  ";
            hint += "[Esc] " + string(state.searchQuery.empty() ? "Cancel" : "Clear Search");

            renderPageTable(result, slice, state, config, (std::max)(60, static_cast<int>(hint.length())), hint + "\n");
            needsRedraw = false;
        }

        int key = readKey();
        if ((key == KEY_UP || key == KEY_DOWN) && rowsOnPage > 0) {
            int nextGlobalIndex = (startIndex + state.selected + (key == KEY_DOWN ? 1 : matchCount - 1)) % matchCount;
            state.page = nextGlobalIndex / pageSize;
            state.selected = nextGlobalIndex % pageSize;
            needsRedraw = true;
        } else if ((key == KEY_LEFT || key == KEY_RIGHT) && totalPages > 1) {
            state.page = (state.page + (key == KEY_RIGHT ? 1 : totalPages - 1)) % totalPages;
            state.selected = 0;
            needsRedraw = true;
        } else if (key == KEY_SEARCH && !result.empty()) {
            applySearchFilter(result, displayColumns, readLine("\nSearch keyword (leave blank to clear): "), state, matchedRows);
            needsRedraw = true;
        } else if (key == KEY_ADD && config.allowAdd) {
            return finishPaginate(state, PAGE_ADD);
        } else if ((key == KEY_ENTER || (key == KEY_DELETE && config.allowDelete)) && rowsOnPage > 0) {
            int rowIndex = slice.rows[state.selected];
            return finishPaginate(state, key == KEY_DELETE ? PAGE_DELETE : PAGE_SELECT, rowIndex, static_cast<int>(result[rowIndex][0]));
        } else if (key == KEY_ESCAPE) {
            if (!state.searchQuery.empty()) {
                applySearchFilter(result, displayColumns, "", state, matchedRows);
                needsRedraw = true;
            } else {
                return finishPaginate(state, PAGE_CANCEL);
            }
        }
    }
}
