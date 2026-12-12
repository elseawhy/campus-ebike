#include "Util.h"
#include "Settings.h"
#include <iostream>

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

static char toLowerChar(char character) {
    return (character >= 'A' && character <= 'Z') ? static_cast<char>(character + ('a' - 'A')) : character;
}

template <>
int Util::getInput<int>(const string& prompt) {
    string text = trim(readLine(prompt));
    if (text.empty()) return -1;
    try {
        size_t parsedLength = 0;
        int parsed = stoi(text, &parsedLength);
        return (parsedLength == text.size()) ? parsed : -1;
    } catch (...) {
        return -1;
    }
}

template <>
double Util::getInput<double>(const string& prompt) {
    string text = trim(readLine(prompt));
    if (text.empty()) return -1.0;
    try {
        size_t parsedLength = 0;
        double parsed = stod(text, &parsedLength);
        return (parsedLength == text.size()) ? parsed : -1.0;
    } catch (...) {
        return -1.0;
    }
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
    int neededWidth = static_cast<int>(title.length()) + 2;
    int padding = (width > neededWidth) ? (width - neededWidth) : 0;
    int leftPad = padding / 2;
    cout << string(leftPad, fillChar) << " " << title << " " << string(padding - leftPad, fillChar) << "\n";
}

string Util::trim(const string& text) {
    size_t start = text.find_first_not_of(" \t\r\n");
    return (start == string::npos) ? "" : text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

string Util::padRight(string text, int width) {
    if (static_cast<int>(text.length()) < width) text.resize(width, ' ');
    return text;
}

string Util::formatNumber(double value, int decimals, bool showPlus) {
    int fixedDecimals = (decimals < 0) ? 2 : decimals;
    long long scale = (fixedDecimals == 1) ? 10 : 100;
    long long scaled = static_cast<long long>((value < 0.0 ? -value : value) * scale + 0.5);
    string sign = (value < 0.0 && scaled > 0) ? "-" : (showPlus ? "+" : "");
    long long fraction = scaled % scale;
    string fractionText = (fixedDecimals == 2 && fraction < 10) ? ("0" + to_string(fraction)) : to_string(fraction);
    string text = sign + to_string(scaled / scale) + "." + fractionText;
    if (decimals < 0) {
        while (text.back() == '0') text.pop_back();
        if (text.back() == '.') text.pop_back();
    }
    return text;
}

// --- Interactive Select Menu ---

static void renderMenu(const string& title, const string* const optionPointers[],
                       int optionCount, int width, const string& headerText, int selected, bool horizontal) {
    clearScreen();
    if (!title.empty()) Util::printHeader(title, width, '=');
    if (!headerText.empty()) {
        cout << headerText;
        Util::printDivider(width, '-');
    }
    if (horizontal) {
        string buttonRow;
        for (int i = 0; i < optionCount; ++i) {
            if (i > 0) buttonRow += "    ";
            if (selected < 0) buttonRow += to_string(i + 1) + ". " + *optionPointers[i];
            else buttonRow += (i == selected ? "[> " + *optionPointers[i] + " <]" : " [ " + *optionPointers[i] + " ] ");
        }
        int leftPadding = (width > static_cast<int>(buttonRow.length()))
                              ? (width - static_cast<int>(buttonRow.length())) / 2 : 0;
        cout << string(leftPadding, ' ') << buttonRow << "\n";
    } else {
        for (int i = 0; i < optionCount; ++i) {
            cout << (selected < 0 ? "" : (i == selected ? "  > " : "    ")) << (i + 1) << ". " << *optionPointers[i] << "\n";
        }
    }
    Util::printDivider(width, '=');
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
            renderMenu(title, optionPointers, optionCount, width, headerText, selected, horizontal);
            cout << (horizontal ? "[Left/Right] Navigate  [Enter] Select\n" : "[Arrows] Navigate  [Enter] Select\n");
            needsRedraw = false;
        }
        int key = readKey();
        bool isPrevious = (key == KEY_UP || (horizontal && key == KEY_LEFT));
        bool isNext = (key == KEY_DOWN || (horizontal && key == KEY_RIGHT));
        if (isPrevious || isNext) {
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
                          int itemCount, int width, const string& headerText, bool horizontal) {
    const string* optionPointers[16];
    int actions[16];
    int activeCount = 0;
    for (int i = 0; i < itemCount && activeCount < 16; ++i) {
        if (!items[i].label.empty()) {
            optionPointers[activeCount] = &items[i].label;
            actions[activeCount++] = items[i].action;
        }
    }
    int choice = selectMenuCore(title, optionPointers, activeCount, width, headerText, horizontal);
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

static string toLowerText(string text) {
    for (char& character : text) character = toLowerChar(character);
    return text;
}

static void rebuildMatches(const mysqlpp::StoreQueryResult& result, int displayColumns,
                           const string& lowerQuery, MatchedRowBuffer& matches) {
    matches.count = 0;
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
        if (matched) matches.rows[matches.count++] = row;
    }
}

struct PageSlice {
    const int* rows;
    int count;
    int totalMatches;
    int totalPages;
    int displayColumns;
};

static int renderPageTable(const mysqlpp::StoreQueryResult& result, const PageSlice& slice,
                           const SavedPageState& state, const Util::PageConfig& config,
                           int selected, int minWidth) {
    int columnWidths[16] = {0};
    int tableWidth = 2;
    for (int column = 0; column < slice.displayColumns; ++column) {
        columnWidths[column] = static_cast<int>(result.field_name(column).length());
        for (int index = 0; index < slice.count; ++index) {
            int rowIndex = (slice.rows != nullptr) ? slice.rows[index] : index;
            int cellLength = result[rowIndex][column].is_null() ? 1 : static_cast<int>(result[rowIndex][column].length());
            columnWidths[column] = maxInt(columnWidths[column], cellLength);
        }
        tableWidth += columnWidths[column] + 2;
    }

    string headerTitle = (slice.totalPages > 1)
        ? (config.title + " (Page " + to_string(state.page + 1) + "/" + to_string(slice.totalPages) + ")")
        : config.title;
    string filterBanner = state.searchQuery.empty()
        ? ""
        : ("  Search: \"" + state.searchQuery + "\" (" + to_string(slice.totalMatches) + " match(es))");

    int totalWidth = maxInt(tableWidth, maxInt(minWidth, static_cast<int>(headerTitle.length()) + 4));
    if (!filterBanner.empty()) totalWidth = maxInt(totalWidth, static_cast<int>(filterBanner.length()) + 2);

    clearScreen();
    Util::printHeader(headerTitle, totalWidth, '=');
    if (!filterBanner.empty()) {
        cout << filterBanner << "\n";
        Util::printDivider(totalWidth, '-');
    }
    cout << "  ";
    for (int column = 0; column < slice.displayColumns; ++column) {
        cout << Util::padRight(result.field_name(column), columnWidths[column] + 2);
    }
    cout << "\n";
    Util::printDivider(totalWidth, '-');

    if (slice.count == 0) {
        cout << "  "
             << (!state.searchQuery.empty()
                 ? ("No matching records found for \"" + state.searchQuery + "\".")
                 : (!config.emptyMessage.empty() ? config.emptyMessage : "No records found."))
             << "\n";
    } else {
        for (int index = 0; index < slice.count; ++index) {
            int rowIndex = (slice.rows != nullptr) ? slice.rows[index] : index;
            cout << ((index == selected) ? "> " : "  ");
            for (int column = 0; column < slice.displayColumns; ++column) {
                const mysqlpp::String& cell = result[rowIndex][column];
                cout << Util::padRight(cell.is_null() ? "-" : cell.c_str(), columnWidths[column] + 2);
            }
            cout << "\n";
        }
    }

    Util::printDivider(totalWidth, (selected < 0) ? '-' : '=');
    return totalWidth;
}

static void applySearchFilter(const mysqlpp::StoreQueryResult& result, int displayColumns,
                              const string& rawQuery, SavedPageState& state, MatchedRowBuffer& matches) {
    state.searchQuery = Util::trim(rawQuery);
    rebuildMatches(result, displayColumns, toLowerText(state.searchQuery), matches);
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
                            clampInt(static_cast<int>(result.num_fields()), 0, 16) };
        renderPageTable(result, slice, state, config, -1, 60);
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
    int displayColumns = clampInt((config.columnCount > 0 && config.columnCount <= totalColumns) ? config.columnCount : totalColumns, 0, 16);
    int pageSize = clampInt(Settings::pageSize > 0 ? Settings::pageSize : 10, 1, 100);

    MatchedRowBuffer matches(static_cast<int>(result.size()));
    rebuildMatches(result, displayColumns, toLowerText(state.searchQuery), matches);

    bool needsRedraw = true;
    while (true) {
        int totalPages = maxInt(1, (matches.count + pageSize - 1) / pageSize);
        state.page = clampInt(state.page, 0, totalPages - 1);
        int startIndex = state.page * pageSize;
        int rowsOnPage = clampInt(matches.count - startIndex, 0, pageSize);
        PageSlice slice = { (rowsOnPage > 0) ? (matches.rows + startIndex) : nullptr,
                            rowsOnPage, matches.count, totalPages, displayColumns };

        if (!isInteractive()) {
            string footer = (totalPages > 1 ? "[1] Prev | [2] Next | " : "")
                          + string("[S] Search | ")
                          + (config.allowAdd ? ("[A] " + config.addLabel + " | ") : "")
                          + "[E] " + config.actionLabel + " | "
                          + (config.allowDelete ? "[D] Delete | " : "")
                          + "[0] Cancel";
            int totalWidth = renderPageTable(result, slice, state, config, -1, maxInt(74, static_cast<int>(footer.length())));
            cout << footer << "\n";
            printDivider(totalWidth, '=');

            string command = toLowerText(trim(readLine("Enter your choice: ")));
            if (command == "1" && state.page > 0) state.page--;
            else if (command == "2" && state.page + 1 < totalPages) state.page++;
            else if (command == "s") {
                applySearchFilter(result, displayColumns, readLine("Enter search keyword (leave blank to clear): "), state, matches);
            } else if (command == "a" && config.allowAdd) {
                return finishPaginate(state, PAGE_ADD);
            } else if (command == "e" || (command == "d" && config.allowDelete)) {
                if (matches.count == 0) {
                    showMessage("[INFO] No records available.");
                    continue;
                }
                int targetID = getInput("Enter ID (or 0 to cancel): ");
                if (targetID <= 0) continue;
                int matchedRow = -1;
                for (int i = 0; i < matches.count && matchedRow < 0; ++i) {
                    if (static_cast<int>(result[matches.rows[i]][0]) == targetID) matchedRow = matches.rows[i];
                }
                if (matchedRow >= 0) return finishPaginate(state, command == "d" ? PAGE_DELETE : PAGE_SELECT, matchedRow, targetID);
                showMessage("[ERROR] ID #" + to_string(targetID) + " does not exist in the current list.");
            } else if (command == "0") {
                return finishPaginate(state, PAGE_CANCEL);
            }
            continue;
        }

        state.selected = (rowsOnPage == 0) ? 0 : clampInt(state.selected, 0, rowsOnPage - 1);
        if (needsRedraw) {
            string hint;
            if (rowsOnPage > 0) hint += "[Arrows] Navigate  ";
            if (!result.empty()) hint += "[S] Search  ";
            if (config.allowAdd) hint += "[A] " + config.addLabel + "  ";
            if (rowsOnPage > 0) hint += "[Enter] " + config.actionLabel + "  ";
            if (config.allowDelete && rowsOnPage > 0) hint += "[D] Delete  ";
            hint += "[Esc] " + string(state.searchQuery.empty() ? "Cancel" : "Clear Search");

            renderPageTable(result, slice, state, config, state.selected, maxInt(60, static_cast<int>(hint.length())));
            cout << hint << "\n";
            needsRedraw = false;
        }

        int key = readKey();
        if ((key == KEY_UP || key == KEY_DOWN) && rowsOnPage > 0) {
            int nextGlobalIndex = (startIndex + state.selected + (key == KEY_DOWN ? 1 : matches.count - 1)) % matches.count;
            state.page = nextGlobalIndex / pageSize;
            state.selected = nextGlobalIndex % pageSize;
            needsRedraw = true;
        } else if ((key == KEY_LEFT || key == KEY_RIGHT) && totalPages > 1) {
            state.page = (state.page + (key == KEY_RIGHT ? 1 : totalPages - 1)) % totalPages;
            state.selected = 0;
            needsRedraw = true;
        } else if (key == KEY_SEARCH && !result.empty()) {
            applySearchFilter(result, displayColumns, readLine("\nSearch keyword (leave blank to clear): "), state, matches);
            needsRedraw = true;
        } else if (key == KEY_ADD && config.allowAdd) {
            return finishPaginate(state, PAGE_ADD);
        } else if ((key == KEY_ENTER || (key == KEY_DELETE && config.allowDelete)) && rowsOnPage > 0) {
            int rowIndex = slice.rows[state.selected];
            return finishPaginate(state, key == KEY_DELETE ? PAGE_DELETE : PAGE_SELECT, rowIndex, static_cast<int>(result[rowIndex][0]));
        } else if (key == KEY_ESCAPE) {
            if (!state.searchQuery.empty()) {
                applySearchFilter(result, displayColumns, "", state, matches);
                needsRedraw = true;
            } else {
                return finishPaginate(state, PAGE_CANCEL);
            }
        }
    }
}
