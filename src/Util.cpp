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
    if (system("cls") != 0) return;
}

struct RawModeGuard {
    bool active = true;
    void enable() {
    }
    void restore() {
    }
    void clearPending() {
    }
};

static unsigned char readRawByte() {
    int keyCode = _getch();
    if (keyCode < 0) throw Util::ExitSignal{};
    return static_cast<unsigned char>(keyCode);
}

#else
#include <termios.h>
#include <unistd.h>

static void clearScreen() {
    if (isatty(STDOUT_FILENO)) cout << "\033[2J\033[H";
}

static ssize_t readRetry(void* buffer, size_t size) {
    ssize_t bytesRead = read(STDIN_FILENO, buffer, size);
    while (bytesRead == -1 && errno == EINTR) bytesRead = read(STDIN_FILENO, buffer, size);
    return bytesRead;
}

struct RawModeGuard {
    RawModeGuard() {
        if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &originalTerm) == 0) enable();
    }
    ~RawModeGuard() {
        restore();
    }
    void enable(cc_t minBytes = 1) {
        termios mode = originalTerm;
        mode.c_lflag &= ~(ICANON | ECHO | ISIG);
        mode.c_cc[VMIN] = minBytes;
        mode.c_cc[VTIME] = !minBytes;
        tcsetattr(STDIN_FILENO, TCSANOW, &mode);
        active = true;
    }
    void restore() {
        clearPending();
        if (active) {
            tcsetattr(STDIN_FILENO, TCSANOW, &originalTerm);
            active = false;
        }
    }
    void clearPending() {
        pendingStart = pendingEnd = 0;
    }
    bool readTimedByte(unsigned char& outByte) {
        if (pendingStart < pendingEnd) return (outByte = static_cast<unsigned char>(pendingBuffer[pendingStart++]), true);
        enable(0);
        ssize_t bytesRead = readRetry(&outByte, 1);
        enable(1);
        return bytesRead == 1;
    }

    char pendingBuffer[16] = {};
    ssize_t pendingStart = 0, pendingEnd = 0;
    bool active = false;
    termios originalTerm{};
};

#endif

string Util::readPassword(const string& prompt) {
    cout << prompt << flush;

    RawModeGuard rawGuard;
    string password;
    if (rawGuard.active) while (true) {
        unsigned char character = 0;
#ifdef _WIN32
        character = readRawByte();
        if (character == 0 || character == 224) {
            readRawByte();
            continue;
        }
#else
        if (readRetry(&character, 1) <= 0) throw ExitSignal{};
#endif
        if (character == 27) {
#ifndef _WIN32
            while (rawGuard.readTimedByte(character) && character == 27) continue;
            if (character == 27) continue;
            if (character == '[' || character == 'O') {
                while (rawGuard.readTimedByte(character) && character >= 0x20 && character <= 0x3F) continue;
                continue;
            }
#else
            continue;
#endif
        }
        if (character == '\n' || character == '\r' || (character == 4 && !password.empty())) break;
        if ((character == 127 || character == '\b') && !password.empty()) {
            password.pop_back();
            cout << "\b \b" << flush;
        } else if (character == 3 || character == 4) throw ExitSignal{};
        else if (character >= 32 && character <= 126) {
            password.push_back(static_cast<char>(character));
            cout << '*' << flush;
        }
    } else for (unsigned char character : readLine()) if (character >= 32 && character <= 126) password.push_back(static_cast<char>(character));
    cout << "\n";
    return password;
}

static int readKey(RawModeGuard& rawGuard) {
    unsigned char firstByte = 0;
#ifdef _WIN32
    firstByte = readRawByte();
    if (firstByte == 0 || firstByte == 224) {
        firstByte = readRawByte();
        return firstByte == 72 ? KEY_UP : firstByte == 80 ? KEY_DOWN : firstByte == 75 ? KEY_LEFT : firstByte == 77 ? KEY_RIGHT : 0;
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
        if (!rawGuard.readTimedByte(firstByte)) return KEY_ESCAPE;
        if (firstByte == '[' || firstByte == 'O') {
            int parameterBytes = 0;
            while (rawGuard.readTimedByte(firstByte) && firstByte >= 0x20 && firstByte <= 0x3F) ++parameterBytes;
            static constexpr int arrowKeys[] = { KEY_UP, KEY_DOWN, KEY_RIGHT, KEY_LEFT };
            return (parameterBytes == 0 && firstByte >= 'A' && firstByte <= 'D') ? arrowKeys[firstByte - 'A'] : 0;
        }
        if (!fromBuffer) {
            rawGuard.pendingBuffer[0] = static_cast<char>(firstByte);
            rawGuard.pendingStart = rawGuard.pendingEnd = 1;
        }
        --rawGuard.pendingStart;
        return KEY_ESCAPE;
    }
    firstByte = static_cast<unsigned char>(rawGuard.pendingBuffer[rawGuard.pendingStart++]);
#endif

    if (firstByte == 3 || firstByte == 4) throw Util::ExitSignal{};
    int mappedKey = (firstByte == '\r' || firstByte == '\n') ? KEY_ENTER
                  : (firstByte == 27) ? KEY_ESCAPE
                  : (firstByte == 's' || firstByte == 'S' || firstByte == '/') ? KEY_SEARCH
                  : (firstByte == 'a' || firstByte == 'A') ? KEY_ADD
                  : (firstByte == 'd' || firstByte == 'D') ? KEY_DELETE
                  : (firstByte >= '1' && firstByte <= '9') ? firstByte : 0;
    if (mappedKey != 0) rawGuard.clearPending();
    return mappedKey;
}

string Util::readLine(const string& prompt) {
    if (!prompt.empty()) cout << prompt;
    string raw;
    if (!getline(cin, raw)) {
        if (cin.eof()) throw ExitSignal{};
        cin.clear();
        return "";
    }
    size_t writeIndex = 0;
    for (size_t index = 0; index < raw.length(); ++index) {
        unsigned char character = static_cast<unsigned char>(raw[index]);
        if (character == '\t') raw[writeIndex++] = ' ';
        else if (character == 27 && index + 1 < raw.length() && (raw[index + 1] == '[' || raw[index + 1] == 'O'))
            for (index += 2; index < raw.length() && raw[index] >= 0x20 && raw[index] <= 0x3F; ++index)
                continue;
        else if (character >= 32 && character != 127) raw[writeIndex++] = static_cast<char>(character);
    }
    raw.resize(writeIndex);
    return prompt.empty() ? raw : trim(raw);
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

static string formatHeader(const string& title, int width) {
    int padding = (std::max)(0, (width < 0 ? -width : width) - Util::utf8Length(title) - 2);
    return string(padding / 2, width < 0 ? '-' : '=') + " " + title + " " + string(padding - padding / 2, width < 0 ? '-' : '=') + "\n";
}

void Util::showCard(const string& title, const string& body) {
    clearScreen();
    int width = (std::max)((title[0] == 'A' || title[0] == 'D') ? 55 : ((title[0] == 'B' && title[5] == 'I') ? 62 : ((title[0] == 'B' && (title[5] == 'U' || title[5] == 'W')) ? 64 : 60)), utf8Length(title) + 4);
    cout << formatHeader(title, width) << body << string(width, '=') << "\n";
    pause();
}

void Util::printHeader(const string& title, int width, const string& body) {
    cout << formatHeader(title, width) << body << ((!body.empty() && body.rfind("WARNING:", 0) != 0 && body.find("\n\n") == string::npos) ? string(width < 0 ? -width : width, '-') + "\n" : "");
}

string Util::formatNumber(double value, int decimals) {
    if ((value - value) != 0.0 || value > 1e13 || value < -1e13) value = 0.0;
    int fixedDecimals = (decimals < 0) ? 2 : std::clamp(decimals, 0, 4);
    static constexpr long long scales[] = { 1, 10, 100, 1000, 10000 };
    long long scale = scales[fixedDecimals], scaled = static_cast<long long>((value < 0.0 ? -value : value) * scale + 0.5);
    string text = ((value < 0.0 && scaled > 0) ? "-" : "") + to_string(scaled / scale);
    if (fixedDecimals > 0 && (decimals >= 0 || scaled % scale > 0)) {
        string fraction = to_string(scaled % scale);
        text += "." + string(static_cast<size_t>(fixedDecimals) - fraction.length(), '0') + fraction;
        if (decimals < 0) while (text.back() == '0') text.pop_back();
    }
    return text;
}

// --- Interactive Select Menu ---

struct SavedMenuState {
    string title;
    int lastAction = 0;
};

static vector<SavedMenuState> savedMenuStates;

static void saveMenuState(const string& title, int action) {
    for (SavedMenuState& entry : savedMenuStates)
        if (entry.title == title) {
            entry.lastAction = action;
            return;
        }
    savedMenuStates.push_back({ title, action });
}

static void clearMenuState(const string& title = "") {
    if (title.empty()) savedMenuStates.clear();
    else for (auto entry = savedMenuStates.begin(); entry != savedMenuStates.end(); ++entry)
        if (entry->title == title) {
            savedMenuStates.erase(entry);
            return;
        }
}

static int selectMenuItems(const string& title, const Util::MenuItem items[], int itemCount, int width, const string& headerText) {
    const Util::MenuItem* activeItems[16];
    int optionCount = 0;
    for (int index = 0; index < itemCount && optionCount < 16; ++index)
        if (!items[index].label.empty()) activeItems[optionCount++] = &items[index];
    if (optionCount == 0) return 0;

    RawModeGuard rawGuard;
    bool horizontal = (width < 0);
    int selected = rawGuard.active ? 0 : -1, maxQuickKey = (std::min)(optionCount, 9);
    if (selected >= 0 && !title.empty())
        for (const SavedMenuState& entry : savedMenuStates)
            if (entry.title == title) {
                for (int index = 0; index < optionCount; ++index)
                    if (activeItems[index]->action == entry.lastAction) {
                        selected = index;
                        break;
                    }
                break;
            }
    string escapeLabel = title.empty() ? "Exit" : ((title[0] == 'C' && title[1] == 'a') ? "Logout" : ((title[0] == 'A' || title[0] == 'U' || title[0] == 'C' || title.rfind("Select ", 0) == 0) ? "Cancel" : "Back")),
           footer = (selected < 0) ? "" : ((optionCount > 1 ? (string(horizontal ? "[Left/Right]" : "[Arrows]") + " Navigate  ") : "")
                    + "[1" + (maxQuickKey > 1 ? ("-" + to_string(maxQuickKey)) : "") + "/Enter] Select  [Esc] " + escapeLabel + "\n");
    width = (std::max)({ horizontal ? -width : width, title.empty() ? 0 : Util::utf8Length(title) + 4,
                         footer.empty() ? 0 : static_cast<int>(footer.length()) - 1 });
    while (true) {
        string menuBody;
        for (int index = 0; index < optionCount; ++index) {
            string numberedLabel = to_string(index + 1) + ". " + activeItems[index]->label;
            if (horizontal)
                menuBody += (index > 0 ? "    " : "") + ((selected < 0) ? numberedLabel
                                                                        : (index == selected ? "[> " + numberedLabel + " <]" : " [ " + numberedLabel + " ] "));
            else menuBody += string(selected < 0 ? "" : (index == selected ? "  > " : "    ")) + numberedLabel + "\n";
        }
        clearScreen();
        cout << (title.empty() ? "" : formatHeader(title, width))
             << (headerText.empty() ? "" : (headerText + string(width, title.empty() ? '=' : '-') + "\n"))
             << (horizontal ? (string((std::max)(0, width - Util::utf8Length(menuBody)) / 2, ' ') + menuBody + "\n") : menuBody)
             << string(width, '=') << "\n" << footer << flush;

        if (selected < 0) {
            string prompt = "Enter your choice (or 0 to " + escapeLabel + "): ";
            if (int choice = 0; Util::parseBounded(Util::readLine(prompt), choice, 0, optionCount)) {
                clearScreen();
                return choice == 0 ? 0 : activeItems[choice - 1]->action;
            }
        } else while (true) {
            int key = readKey(rawGuard);
            bool isNext = (key == KEY_DOWN || (horizontal && key == KEY_RIGHT));
            if (optionCount > 1 && (isNext || key == KEY_UP || (horizontal && key == KEY_LEFT))) {
                selected = (selected + (isNext ? 1 : optionCount - 1)) % optionCount;
                break;
            }
            if (key == KEY_ENTER || (key >= '1' && key <= '9' && (key - '1') < optionCount)) {
                int chosenAction = activeItems[key == KEY_ENTER ? selected : (key - '1')]->action;
                if (!title.empty()) saveMenuState(title, chosenAction);
                clearScreen();
                return chosenAction;
            }
            if (key == KEY_ESCAPE) {
                if (!title.empty()) {
                    if (escapeLabel == "Logout") saveMenuState(title, activeItems[selected]->action);
                    else clearMenuState(title);
                }
                clearScreen();
                return 0;
            }
        }
    }
}

int Util::selectMenu(const string& title, initializer_list<MenuItem> items, int width, const string& headerText) {
    return selectMenuItems(title, items.begin(), static_cast<int>(items.size()), width, headerText);
}

int Util::selectMenu(const string& title, initializer_list<string> options, int width, const string& headerText) {
    MenuItem items[16];
    int count = (std::min)(16, static_cast<int>(options.size()));
    for (int index = 0; index < count; ++index)
        items[index] = { index + 1, options.begin()[index] };
    return selectMenuItems(title, items, count, width, headerText);
}

// --- Paginated Table ---

struct SavedPageState {
    string title, searchQuery = "";
    int page = 0, selected = 0;
};

static vector<SavedPageState> savedPageStates;

static string toLowerText(string text) {
    for (char& character : text) if (character >= 'A' && character <= 'Z') character += 'a' - 'A';
    return text;
}

static void rebuildMatches(const mysqlpp::StoreQueryResult& result, int displayColumns,
                           const string& rawQuery, SavedPageState& state, vector<int>& matchedRows) {
    if (&rawQuery != &state.searchQuery) {
        state.searchQuery = rawQuery;
        state.page = state.selected = 0;
    }
    string lowerQuery = toLowerText(state.searchQuery);
    matchedRows.clear();

    for (int row = 0, totalRows = static_cast<int>(result.size()); row < totalRows; ++row) {
        bool matched = lowerQuery.empty();
        for (int column = 0; !matched && column < displayColumns; ++column)
            if (const mysqlpp::String& cell = result[row][column]; !cell.is_null())
                matched = (toLowerText(string(cell)).find(lowerQuery) != string::npos);
        if (matched) matchedRows.push_back(row);
    }
}

string Util::formatTableBody(const mysqlpp::StoreQueryResult& result, int& minWidth, const int* rows,
                             int rowCount, int displayColumns, int selected, const string& emptyText) {
    bool isPreview = (rowCount < 0);
    int totalRows = static_cast<int>(result.size()), columnWidths[16] = {0}, tableWidth = 2;
    if (isPreview) rowCount = (std::min)(totalRows, std::clamp(Settings::pageSize, 1, 100));
    displayColumns = (std::min)(displayColumns, static_cast<int>(result.num_fields()));
    for (int column = 0; column < displayColumns; ++column) {
        columnWidths[column] = (std::max)(1, utf8Length(result.field_name(column)));
        for (int index = 0; index < rowCount; ++index)
            if (const mysqlpp::String& cell = result[(rows != nullptr) ? rows[index] : index][column]; !cell.is_null())
                columnWidths[column] = (std::max)(columnWidths[column], utf8Length(string(cell)));
        tableWidth += columnWidths[column] + 2;
    }
    minWidth = (std::max)({ minWidth, tableWidth, rowCount == 0 ? utf8Length(emptyText) + 4 : 0 });

    string body = "  ";
    for (int column = 0; column < displayColumns; ++column)
        body += pad(result.field_name(column), columnWidths[column] + 2);
    body += "\n" + string(static_cast<size_t>(minWidth), '-') + "\n";

    if (rowCount == 0) body += "  " + emptyText + "\n";
    else for (int index = 0; index < rowCount; ++index) {
        const mysqlpp::Row& row = result[(rows != nullptr) ? rows[index] : index];
        body += (index == selected) ? "> " : "  ";
        for (int column = 0; column < displayColumns; ++column)
            body += pad(row[column].is_null() ? "-" : string(row[column]), columnWidths[column] + 2);
        body += "\n";
    }
    return body + (isPreview && rowCount < totalRows ? ("  ... and " + to_string(totalRows - rowCount) + " more bike(s)\n") : "");
}

void Util::clearPageState(const string& title) {
    if (title.empty()) {
        savedPageStates.clear();
        savedMenuStates.clear();
    } else for (auto entry = savedPageStates.begin(); entry != savedPageStates.end(); ++entry)
        if (entry->title == title) {
            savedPageStates.erase(entry);
            return;
        }
}

static Util::PageChoice finishPaginate(SavedPageState& state, Util::PageChoice choice = {}) {
    if (choice.action == Util::PAGE_CANCEL) Util::clearPageState(state.title);
    clearScreen();
    return choice;
}

Util::PageChoice Util::paginate(const mysqlpp::StoreQueryResult& result, const PageConfig& config) {
    if (!result) return {};
    bool allowAdd = !config.addLabel.empty(), isReadOnly = config.actionLabel.empty();
    if (result.empty() && !allowAdd) {
        clearPageState(config.title);
        if (!config.emptyMessage.empty()) showMessage(config.emptyMessage);
        return {};
    }

    SavedPageState localState = { config.title }, *state = &localState;
    if (!isReadOnly && config.columnCount >= 0) {
        for (SavedPageState& entry : savedPageStates)
            if (entry.title == config.title) {
                state = &entry;
                break;
            }
        if (state == &localState) state = &savedPageStates.emplace_back(localState);
    }
    if (result.empty()) *state = localState;

    int displayColumns = (std::min)({ 16, static_cast<int>(result.num_fields()), config.columnCount != 0 ? (config.columnCount < 0 ? -config.columnCount : config.columnCount) : 16 }),
        pageSize = std::clamp(Settings::pageSize, 1, 100);
    vector<int> matchedRows;
    rebuildMatches(result, displayColumns, state->searchQuery, *state, matchedRows);

    RawModeGuard rawGuard;
    const char* separator = rawGuard.active ? "  " : " | ";
    while (true) {
        int matchCount = static_cast<int>(matchedRows.size()), totalPages = (std::max)(1, (matchCount + pageSize - 1) / pageSize);
        state->page = std::clamp(state->page, 0, totalPages - 1);
        int startIndex = state->page * pageSize, rowsOnPage = std::clamp(matchCount - startIndex, 0, pageSize);
        const int* pageRows = (rowsOnPage > 0) ? (matchedRows.data() + startIndex) : nullptr;
        state->selected = (!rawGuard.active || isReadOnly) ? -1 : (rowsOnPage == 0 ? 0 : std::clamp(state->selected, 0, rowsOnPage - 1));
        string footer = (!rawGuard.active ? (totalPages > 1 ? "[1] Prev | [2] Next | " : "") : (isReadOnly ? (totalPages > 1 ? "[Arrows] Page  " : "") : (rowsOnPage > 0 ? "[Arrows] Navigate  " : "")))
                      + (!result.empty() ? (string("[S] Search") + separator) : "")
                      + (isReadOnly ? (!rawGuard.active ? "[0/Enter] Back" : (state->searchQuery.empty() ? "[Enter/Esc] Back" : "[Enter] Back  [Esc] Clear Search"))
                                    : ((allowAdd ? ("[A] " + config.addLabel + separator) : "")
                                       + (rowsOnPage > 0 ? (string(rawGuard.active ? "[Enter] " : "[E] ") + config.actionLabel + separator) : "")
                                       + (config.allowDelete && rowsOnPage > 0 ? (string("[D] Delete") + separator) : "")
                                       + (!rawGuard.active ? "[0] Cancel" : (string("[Esc] ") + (state->searchQuery.empty() ? "Cancel" : "Clear Search")))));

        string headerTitle = (totalPages > 1) ? (config.title + " (Page " + to_string(state->page + 1) + "/" + to_string(totalPages) + ")") : config.title;
        string filterBanner = state->searchQuery.empty() ? "" : ("  Search: \"" + state->searchQuery + "\" (" + to_string(matchCount) + " match(es))");
        int totalWidth = (std::max)({ rawGuard.active ? 60 : 74, static_cast<int>(footer.length()), utf8Length(headerTitle) + 4,
                                      filterBanner.empty() ? 0 : utf8Length(filterBanner) + 2 });
        string tableBody = formatTableBody(result, totalWidth, pageRows, rowsOnPage, displayColumns, state->selected,
            !state->searchQuery.empty() ? ("No matching records found for \"" + state->searchQuery + "\".") : (!config.emptyMessage.empty() ? config.emptyMessage : "No records found."));
        clearScreen();
        cout << formatHeader(headerTitle, totalWidth) << (filterBanner.empty() ? "" : (filterBanner + "\n" + string(totalWidth, '-') + "\n"))
             << tableBody << string(totalWidth, rawGuard.active ? '=' : '-') << "\n" << footer << "\n" << (rawGuard.active ? "" : (string(totalWidth, '=') + "\n")) << flush;

        if (!rawGuard.active) {
            string command = toLowerText(readLine("Enter your choice: "));
            if (command == "1" && state->page > 0) state->page--;
            else if (command == "2" && state->page + 1 < totalPages) state->page++;
            else if (command == "s" && !result.empty()) rebuildMatches(result, displayColumns, readLine("Enter search keyword (leave blank to clear): "), *state, matchedRows);
            else if (command == "0" || (isReadOnly && command.empty())) return finishPaginate(*state);
            else if (!isReadOnly && command == "a" && allowAdd) return finishPaginate(*state, { PAGE_ADD });
            else if (!isReadOnly && (command == "e" || (command == "d" && config.allowDelete)) && rowsOnPage > 0) {
                int action = (command == "d") ? PAGE_DELETE : PAGE_SELECT, targetID = 0;
                if ((command = readLine("Enter ID (or 0 to cancel): ")).empty() || command == "0") continue;
                if (parseNumber(command, targetID) && targetID > 0)
                    for (int rowIndex : matchedRows)
                        if (static_cast<int>(result[rowIndex][0]) == targetID) return finishPaginate(*state, { action, targetID, rowIndex });
                showMessage(targetID > 0 ? ("[ERROR] ID #" + to_string(targetID) + " does not exist in the current list.") : "[ERROR] Invalid ID.");
            }
        } else while (true) {
            int key = readKey(rawGuard);
            if (!isReadOnly && (key == KEY_UP || key == KEY_DOWN) && rowsOnPage > 0) {
                int nextGlobalIndex = (startIndex + state->selected + (key == KEY_DOWN ? 1 : matchCount - 1)) % matchCount;
                state->page = nextGlobalIndex / pageSize;
                state->selected = nextGlobalIndex % pageSize;
            } else if ((key == KEY_LEFT || key == KEY_RIGHT || (isReadOnly && (key == KEY_UP || key == KEY_DOWN))) && totalPages > 1) {
                state->page = (state->page + ((key == KEY_RIGHT || key == KEY_DOWN) ? 1 : totalPages - 1)) % totalPages;
                state->selected = 0;
            } else if (key == KEY_SEARCH && !result.empty()) {
                rawGuard.restore();
                rebuildMatches(result, displayColumns, readLine("\nSearch keyword (leave blank to clear): "), *state, matchedRows);
                rawGuard.enable();
            } else if (!isReadOnly && key == KEY_ADD && allowAdd) return finishPaginate(*state, { PAGE_ADD });
            else if ((key == KEY_ENTER && isReadOnly) || (key == KEY_ESCAPE && state->searchQuery.empty())) return finishPaginate(*state);
            else if (!isReadOnly && (key == KEY_ENTER || (key == KEY_DELETE && config.allowDelete)) && rowsOnPage > 0)
                return finishPaginate(*state, { key == KEY_DELETE ? PAGE_DELETE : PAGE_SELECT, static_cast<int>(result[pageRows[state->selected]][0]), pageRows[state->selected] });
            else if (key == KEY_ESCAPE) {
                rawGuard.clearPending();
                rebuildMatches(result, displayColumns, "", *state, matchedRows);
            } else continue;
            break;
        }
    }
}
