#include "Util.h"
#include "Settings.h"
#include <iostream>

using namespace std;

// --- Terminal & Input Primitives ---

static const int KEY_UP     = 1;
static const int KEY_DOWN   = 2;
static const int KEY_LEFT   = 3;
static const int KEY_RIGHT  = 4;
static const int KEY_ENTER  = 5;
static const int KEY_ESCAPE = 6;
static const int KEY_SEARCH = 7;
static const int KEY_ADD    = 8;
static const int KEY_DELETE = 9;

#ifdef _WIN32
#include <conio.h>

void Util::clearScreen() {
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

void Util::clearScreen() {
    if (isInteractive()) cout << "\033[2J\033[H" << flush;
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

static int parseValue(const string& text, size_t* parsedLength, int) {
    return stoi(text, parsedLength);
}

static double parseValue(const string& text, size_t* parsedLength, double) {
    return stod(text, parsedLength);
}

template <typename ValueType>
static bool parseExact(const string& text, ValueType& outValue) {
    if (text.empty()) return false;
    try {
        size_t parsedLength = 0;
        ValueType parsed = parseValue(text, &parsedLength, ValueType{});
        if (parsedLength != text.size()) return false;
        outValue = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

bool Util::parseInput(const string& text, int& outValue) {
    return parseExact(text, outValue);
}

bool Util::parseInput(const string& text, double& outValue) {
    return parseExact(text, outValue);
}

string Util::readPassword(const string& prompt) {
    if (!prompt.empty()) cout << prompt << flush;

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

    switch (Util::toLowerChar(static_cast<char>(firstByte))) {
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

void Util::showError(const string& context, const mysqlpp::Exception& exception) {
    showMessage("[ERROR] " + context + ": " + exception.what(), true);
}

void Util::showCard(const string& title, const string& body, int width) {
    clearScreen();
    printHeader(title, width, '=');
    cout << body;
    printDivider(width, '=');
    pause();
}

void Util::printDivider(int width, char fillChar) {
    cout << string(width, fillChar) << "\n";
}

void Util::printHeader(const string& title, int width, char fillChar) {
    int padding = (width > static_cast<int>(title.length()) + 2) ? (width - static_cast<int>(title.length()) - 2) : 0;
    int leftPad = padding / 2;
    cout << string(leftPad, fillChar) << " " << title << " " << string(padding - leftPad, fillChar) << "\n";
}

char Util::toLowerChar(char character) {
    return (character >= 'A' && character <= 'Z') ? static_cast<char>(character + ('a' - 'A')) : character;
}

string Util::trim(const string& text) {
    size_t start = text.find_first_not_of(" \t\r\n");
    return (start == string::npos) ? "" : text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

string Util::padRight(string text, int width) {
    if (static_cast<int>(text.length()) < width) text.resize(width, ' ');
    return text;
}

string Util::formatFixed(double value, int decimals, bool showPlus) {
    long long scale = (decimals == 1) ? 10 : 100;
    long long scaled = static_cast<long long>((value < 0.0 ? -value : value) * scale + 0.5);
    string sign = (value < 0.0 && scaled > 0) ? "-" : (showPlus ? "+" : "");
    long long fraction = scaled % scale;
    string fractionText = (decimals == 2 && fraction < 10) ? ("0" + to_string(fraction)) : to_string(fraction);
    return sign + to_string(scaled / scale) + "." + fractionText;
}

string Util::formatNumber(double value) {
    string text = formatFixed(value);
    while (text.back() == '0') text.pop_back();
    if (text.back() == '.') text.pop_back();
    return text;
}

string Util::formatDuration(long long seconds) {
    return to_string(seconds / 3600) + "h "
         + to_string((seconds % 3600) / 60) + "m "
         + to_string(seconds % 60) + "s";
}

// --- Interactive Select Menu ---

static void renderMenu(const string& title,
                       const string* const optionPointers[],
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
        cout << (selected < 0 ? "" : (i == selected ? "  > " : "    ")) << (i + 1) << ". " << *optionPointers[i] << "\n";
    }
    Util::printDivider(width, '=');
}

static int selectMenuCore(const string& title,
                          const string* const optionPointers[],
                          int optionCount,
                          int width,
                          const string& headerText) {
    if (optionCount <= 0) return 0;

    if (!isInteractive()) {
        while (true) {
            renderMenu(title, optionPointers, optionCount, width, headerText, -1);
            int choice = Util::getInput("Enter your choice: ");
            if (choice >= 1 && choice <= optionCount) {
                Util::clearScreen();
                return choice;
            }
        }
    }

    int selected = 0;
    bool needsRedraw = true;
    while (true) {
        if (needsRedraw) {
            renderMenu(title, optionPointers, optionCount, width, headerText, selected);
            cout << "[Arrows] Navigate  [Enter] Select\n";
            needsRedraw = false;
        }
        int key = readKey();
        if (key == KEY_UP || key == KEY_DOWN) {
            selected = (selected + (key == KEY_DOWN ? 1 : optionCount - 1)) % optionCount;
            needsRedraw = true;
        } else if (key == KEY_ENTER) {
            Util::clearScreen();
            return selected + 1;
        }
    }
}

int Util::selectMenuWithCount(const string& title,
                              const string options[],
                              int optionCount,
                              int width,
                              const string& headerText) {
    const string* optionPointers[16];
    int count = (optionCount < 16) ? optionCount : 16;
    for (int i = 0; i < count; ++i) optionPointers[i] = &options[i];
    return selectMenuCore(title, optionPointers, count, width, headerText);
}

int Util::selectMenuItems(const string& title,
                          const MenuItem items[],
                          int itemCount,
                          int width,
                          const string& headerText) {
    const string* optionPointers[16];
    int actions[16];
    int activeCount = 0;
    for (int i = 0; i < itemCount && activeCount < 16; ++i) {
        if (!items[i].label.empty()) {
            optionPointers[activeCount] = &items[i].label;
            actions[activeCount++] = items[i].action;
        }
    }
    int choice = selectMenuCore(title, optionPointers, activeCount, width, headerText);
    return (choice > 0) ? actions[choice - 1] : 0;
}

// --- Paginated Table ---

struct MatchedRowBuffer {
    int* rows = nullptr;
    int count = 0;

    explicit MatchedRowBuffer(int capacity)
        : rows(capacity > 0 ? new int[capacity] : nullptr) {}
    ~MatchedRowBuffer() {
        delete[] rows;
    }
    MatchedRowBuffer(const MatchedRowBuffer&) = delete;
    MatchedRowBuffer& operator=(const MatchedRowBuffer&) = delete;
};

struct SavedPageState {
    string title;
    int page = 0;
    int selected = 0;
    string searchQuery;
};

static int maxInt(int first, int second) {
    return (first > second) ? first : second;
}
static int clampInt(int value, int minValue, int maxValue) {
    return (value < minValue) ? minValue : ((value > maxValue) ? maxValue : value);
}

static SavedPageState& getSavedState(const string& title) {
    static SavedPageState savedStates[16];
    static int savedCount = 0;
    static int nextEvictSlot = 0;

    for (int i = 0; i < savedCount; ++i) {
        if (savedStates[i].title == title) return savedStates[i];
    }
    int slot = (savedCount < 16) ? savedCount++ : (nextEvictSlot++ % 16);
    savedStates[slot] = { title, 0, 0, "" };
    return savedStates[slot];
}

static string toLowerText(string text) {
    for (char& character : text) character = Util::toLowerChar(character);
    return text;
}

static bool containsIgnoreCase(const mysqlpp::String& cell, const string& lowerQuery) {
    if (cell.is_null() || cell.length() < lowerQuery.length()) return false;
    const char* text = cell.c_str();
    size_t limit = cell.length() - lowerQuery.length();
    for (size_t offset = 0; offset <= limit; ++offset) {
        size_t matchOffset = 0;
        while (matchOffset < lowerQuery.length() &&
               Util::toLowerChar(text[offset + matchOffset]) == lowerQuery[matchOffset]) {
            matchOffset++;
        }
        if (matchOffset == lowerQuery.length()) return true;
    }
    return false;
}

static void rebuildMatches(const mysqlpp::StoreQueryResult& result,
                           int displayColumns,
                           const string& lowerQuery,
                           MatchedRowBuffer& matches) {
    matches.count = 0;
    for (int row = 0, totalRows = static_cast<int>(result.size()); row < totalRows; ++row) {
        bool matched = lowerQuery.empty();
        for (int column = 0; !matched && column < displayColumns; ++column) {
            matched = containsIgnoreCase(result[row][column], lowerQuery);
        }
        if (matched) matches.rows[matches.count++] = row;
    }
}

static int renderPageTable(const mysqlpp::StoreQueryResult& result,
                           const int* pageRows,
                           int rowsOnPage,
                           int totalMatches,
                           int currentPage,
                           int totalPages,
                           int displayColumns,
                           const string& title,
                           const string& searchQuery,
                           int selected,
                           int minWidth,
                           const string& emptyMessage = "") {
    int columnWidths[16] = {0};
    int tableWidth = 2;
    for (int column = 0; column < displayColumns; ++column) {
        columnWidths[column] = static_cast<int>(result.field_name(column).length());
        for (int index = 0; index < rowsOnPage; ++index) {
            int rowIndex = (pageRows != nullptr) ? pageRows[index] : index;
            int cellLength = result[rowIndex][column].is_null() ? 1 : static_cast<int>(result[rowIndex][column].length());
            columnWidths[column] = maxInt(columnWidths[column], cellLength);
        }
        tableWidth += columnWidths[column] + 2;
    }

    string headerTitle = (totalPages > 1)
        ? (title + " (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")")
        : title;
    string filterBanner = searchQuery.empty()
        ? ""
        : ("  Search: \"" + searchQuery + "\" (" + to_string(totalMatches) + " match(es))");

    int totalWidth = maxInt(tableWidth, maxInt(minWidth, static_cast<int>(headerTitle.length()) + 4));
    if (!filterBanner.empty()) {
        totalWidth = maxInt(totalWidth, static_cast<int>(filterBanner.length()) + 2);
    }

    Util::clearScreen();
    Util::printHeader(headerTitle, totalWidth, '=');
    if (!filterBanner.empty()) {
        cout << filterBanner << "\n";
        Util::printDivider(totalWidth, '-');
    }
    cout << "  ";
    for (int column = 0; column < displayColumns; ++column) {
        cout << Util::padRight(result.field_name(column), columnWidths[column] + 2);
    }
    cout << "\n";
    Util::printDivider(totalWidth, '-');

    if (rowsOnPage == 0) {
        cout << "  "
             << (!searchQuery.empty()
                 ? ("No matching records found for \"" + searchQuery + "\".")
                 : (!emptyMessage.empty() ? emptyMessage : "No records found."))
             << "\n";
    } else {
        for (int index = 0; index < rowsOnPage; ++index) {
            int rowIndex = (pageRows != nullptr) ? pageRows[index] : index;
            cout << ((index == selected) ? "> " : "  ");
            for (int column = 0; column < displayColumns; ++column) {
                const mysqlpp::String& cell = result[rowIndex][column];
                cout << Util::padRight(cell.is_null() ? "-" : cell.c_str(), columnWidths[column] + 2);
            }
            cout << "\n";
        }
    }

    Util::printDivider(totalWidth, (selected < 0) ? '-' : '=');
    return totalWidth;
}

void Util::printTable(const mysqlpp::StoreQueryResult& result,
                      const string& title,
                      const string& emptyMessage) {
    renderPageTable(result, nullptr, static_cast<int>(result.size()), 0, 0, 1,
                    clampInt(static_cast<int>(result.num_fields()), 0, 16), title, "", -1, 60, emptyMessage);
    pause();
}

static void applySearchFilter(const mysqlpp::StoreQueryResult& result,
                              int displayColumns,
                              const string& rawQuery,
                              SavedPageState& state,
                              MatchedRowBuffer& matches,
                              bool& needsRedraw) {
    state.searchQuery = Util::trim(rawQuery);
    rebuildMatches(result, displayColumns, toLowerText(state.searchQuery), matches);
    state.page = 0;
    state.selected = 0;
    needsRedraw = true;
}

static int finishPaginate(SavedPageState& state,
                          int* selectedRow,
                          int* outAction,
                          int action,
                          int rowIndex = -1,
                          int returnID = 0) {
    if (action == Util::PAGE_CANCEL) state = { state.title, 0, 0, "" };
    if (rowIndex >= 0 && selectedRow != nullptr) *selectedRow = rowIndex;
    if (outAction != nullptr) *outAction = action;
    Util::clearScreen();
    return returnID;
}

int Util::paginate(const mysqlpp::StoreQueryResult& result,
                   const string& title,
                   const string& actionLabel,
                   int columnCount,
                   int* selectedRow,
                   int* outAction,
                   bool allowAdd,
                   bool allowDelete,
                   const string& emptyMessage) {
    if (outAction != nullptr) *outAction = PAGE_CANCEL;
    if (!result) return 0;
    if (result.empty() && !allowAdd) {
        if (!emptyMessage.empty()) showMessage(emptyMessage);
        return 0;
    }

    SavedPageState& state = getSavedState(title);
    int totalColumns = static_cast<int>(result.num_fields());
    int displayColumns = clampInt((columnCount > 0 && columnCount <= totalColumns) ? columnCount : totalColumns, 0, 16);
    int pageSize = clampInt(Settings::pageSize > 0 ? Settings::pageSize : 10, 1, 100);

    MatchedRowBuffer matches(static_cast<int>(result.size()));
    rebuildMatches(result, displayColumns, toLowerText(state.searchQuery), matches);

    bool needsRedraw = true;
    while (true) {
        int totalMatches = matches.count;
        int totalPages = maxInt(1, (totalMatches + pageSize - 1) / pageSize);
        state.page = clampInt(state.page, 0, totalPages - 1);
        int startIndex = state.page * pageSize;
        int rowsOnPage = clampInt(totalMatches - startIndex, 0, pageSize);
        const int* pageRows = (rowsOnPage > 0) ? (matches.rows + startIndex) : nullptr;

        if (!isInteractive()) {
            string footer = (totalPages > 1 ? "[1] Prev | [2] Next | " : "")
                          + string("[S] Search | ")
                          + (allowAdd ? "[A] Add | " : "")
                          + "[E] " + actionLabel + " | "
                          + (allowDelete ? "[D] Delete | " : "")
                          + "[0] Cancel";
            int totalWidth = renderPageTable(result, pageRows, rowsOnPage, totalMatches, state.page, totalPages,
                                             displayColumns, title, state.searchQuery, -1,
                                             maxInt(74, static_cast<int>(footer.length())), emptyMessage);
            cout << footer << "\n";
            printDivider(totalWidth, '=');

            string command = toLowerText(trim(readLine("Enter your choice: ")));
            if (command == "1" && totalPages > 1 && state.page > 0) state.page--;
            else if (command == "2" && totalPages > 1 && state.page + 1 < totalPages) state.page++;
            else if (command == "s") {
                applySearchFilter(result, displayColumns, readLine("Enter search keyword (leave blank to clear): "),
                                  state, matches, needsRedraw);
            } else if (command == "a" && allowAdd) {
                return finishPaginate(state, selectedRow, outAction, PAGE_ADD);
            } else if (command == "e" || (command == "d" && allowDelete)) {
                if (totalMatches == 0) {
                    showMessage("[INFO] No records available.");
                    continue;
                }
                int targetID = getInput("Enter ID (or 0 to cancel): ");
                if (targetID <= 0) continue;
                int matchedRow = -1;
                for (int i = 0; i < matches.count && matchedRow < 0; ++i) {
                    if (static_cast<int>(result[matches.rows[i]][0]) == targetID) matchedRow = matches.rows[i];
                }
                if (matchedRow >= 0) {
                    return finishPaginate(state, selectedRow, outAction, command == "d" ? PAGE_DELETE : PAGE_SELECT, matchedRow, targetID);
                }
                showMessage("[ERROR] ID #" + to_string(targetID) + " does not exist in the current list.");
            } else if (command == "0") {
                return finishPaginate(state, selectedRow, outAction, PAGE_CANCEL);
            }
            continue;
        }

        state.selected = (rowsOnPage == 0) ? 0 : clampInt(state.selected, 0, rowsOnPage - 1);
        if (needsRedraw) {
            string hint;
            if (rowsOnPage > 0) hint += "[Arrows] Navigate  ";
            if (!result.empty()) hint += "[S] Search  ";
            if (allowAdd) hint += "[A] Add  ";
            if (rowsOnPage > 0) hint += "[Enter] " + actionLabel + "  ";
            if (allowDelete && rowsOnPage > 0) hint += "[D] Delete  ";
            hint += "[Esc] " + string(state.searchQuery.empty() ? "Cancel" : "Clear Search");

            renderPageTable(result, pageRows, rowsOnPage, totalMatches, state.page, totalPages,
                            displayColumns, title, state.searchQuery, state.selected,
                            maxInt(60, static_cast<int>(hint.length())), emptyMessage);
            cout << hint << "\n";
            needsRedraw = false;
        }

        int key = readKey();
        if ((key == KEY_UP || key == KEY_DOWN) && rowsOnPage > 0) {
            int nextGlobalIndex = (startIndex + state.selected + (key == KEY_DOWN ? 1 : totalMatches - 1)) % totalMatches;
            state.page = nextGlobalIndex / pageSize;
            state.selected = nextGlobalIndex % pageSize;
            needsRedraw = true;
        } else if ((key == KEY_LEFT || key == KEY_RIGHT) && totalPages > 1) {
            state.page = (state.page + (key == KEY_RIGHT ? 1 : totalPages - 1)) % totalPages;
            state.selected = 0;
            needsRedraw = true;
        } else if (key == KEY_SEARCH && !result.empty()) {
            applySearchFilter(result, displayColumns, readLine("\nSearch keyword (leave blank to clear): "),
                              state, matches, needsRedraw);
        } else if (key == KEY_ADD && allowAdd) {
            return finishPaginate(state, selectedRow, outAction, PAGE_ADD);
        } else if ((key == KEY_ENTER || (key == KEY_DELETE && allowDelete)) && rowsOnPage > 0) {
            int rowIndex = pageRows[state.selected];
            return finishPaginate(state, selectedRow, outAction, key == KEY_DELETE ? PAGE_DELETE : PAGE_SELECT,
                                  rowIndex, static_cast<int>(result[rowIndex][0]));
        } else if (key == KEY_ESCAPE) {
            if (!state.searchQuery.empty()) {
                applySearchFilter(result, displayColumns, "", state, matches, needsRedraw);
            } else {
                return finishPaginate(state, selectedRow, outAction, PAGE_CANCEL);
            }
        }
    }
}
