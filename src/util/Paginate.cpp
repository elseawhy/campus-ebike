#include "util/Util.h"
#include "Settings.h"
#include <iomanip>
#include <iostream>

using namespace std;

static string toLowerText(string text) {
    for (char& character : text) {
        character = Util::toLowerChar(character);
    }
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

static bool rowMatches(const mysqlpp::StoreQueryResult& result,
                       int row,
                       int displayColumns,
                       const string& lowerQuery) {
    if (lowerQuery.empty()) return true;
    for (int column = 0; column < displayColumns; ++column) {
        if (containsIgnoreCase(result[row][column], lowerQuery)) {
            return true;
        }
    }
    return false;
}

static int collectPageRows(const mysqlpp::StoreQueryResult& result,
                           int displayColumns,
                           const string& lowerQuery,
                           int& currentPage,
                           int pageSize,
                           int pageRows[],
                           int& totalMatches,
                           int& totalPages) {
    if (currentPage < 0) currentPage = 0;
    int totalRows = static_cast<int>(result.size());
    int startIndex = currentPage * pageSize;
    totalMatches = 0;
    int rowsOnPage = 0;

    for (int row = 0; row < totalRows; ++row) {
        if (!rowMatches(result, row, displayColumns, lowerQuery)) continue;
        if (totalMatches >= startIndex && rowsOnPage < pageSize) {
            pageRows[rowsOnPage++] = row;
        }
        totalMatches++;
    }

    totalPages = (totalMatches > 0) ? ((totalMatches + pageSize - 1) / pageSize) : 1;
    if (currentPage >= totalPages) {
        currentPage = totalPages - 1;
        return collectPageRows(result, displayColumns, lowerQuery, currentPage, pageSize, pageRows, totalMatches, totalPages);
    }
    return rowsOnPage;
}

static int renderPageTable(const mysqlpp::StoreQueryResult& result,
                           const int pageRows[],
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
    int columnWidth[16] = {0};
    int tableWidth = 2; // 2-char cursor prefix
    for (int column = 0; column < displayColumns; ++column) {
        columnWidth[column] = static_cast<int>(result.field_name(column).length());
        for (int index = 0; index < rowsOnPage; ++index) {
            int rowIndex = (pageRows != nullptr) ? pageRows[index] : index;
            int cellLength = result[rowIndex][column].is_null() ? 1 : static_cast<int>(result[rowIndex][column].length());
            if (cellLength > columnWidth[column]) {
                columnWidth[column] = cellLength;
            }
        }
        tableWidth += columnWidth[column] + 2;
    }

    string headerTitle = (totalPages > 1)
        ? (title + " (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")")
        : title;
    string filterBanner = searchQuery.empty()
        ? ""
        : ("  Search: \"" + searchQuery + "\" (" + to_string(totalMatches) + " match(es))");

    if (static_cast<int>(headerTitle.length()) + 4 > minWidth) minWidth = static_cast<int>(headerTitle.length()) + 4;
    if (!filterBanner.empty() && static_cast<int>(filterBanner.length()) + 2 > minWidth) {
        minWidth = static_cast<int>(filterBanner.length()) + 2;
    }
    int totalWidth = (tableWidth > minWidth) ? tableWidth : minWidth;

    Util::clearScreen();
    Util::printHeader(headerTitle, totalWidth, '=');
    if (!filterBanner.empty()) {
        cout << filterBanner << "\n";
        Util::printDivider(totalWidth, '-');
    }
    cout << "  ";
    for (int column = 0; column < displayColumns; ++column) {
        cout << left << setw(columnWidth[column] + 2) << result.field_name(column);
    }
    cout << "\n";
    Util::printDivider(totalWidth, '-');

    if (rowsOnPage == 0) {
        if (!emptyMessage.empty()) {
            cout << "  " << emptyMessage << "\n";
        } else {
            cout << "  No matching records found for \"" << searchQuery << "\".\n";
        }
    } else {
        for (int index = 0; index < rowsOnPage; ++index) {
            int rowIndex = (pageRows != nullptr) ? pageRows[index] : index;
            cout << ((index == selected) ? "> " : "  ");
            for (int column = 0; column < displayColumns; ++column) {
                cout << left << setw(columnWidth[column] + 2)
                     << (result[rowIndex][column].is_null() ? "-" : string(result[rowIndex][column]));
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
    int displayColumns = static_cast<int>(result.num_fields());
    if (displayColumns > 16) displayColumns = 16;
    renderPageTable(result, nullptr, static_cast<int>(result.size()), 0, 0, 1,
                    displayColumns, title, "", -1, 60, emptyMessage);
    pause();
}

int Util::paginate(const mysqlpp::StoreQueryResult& result,
                   const string& title,
                   const string& actionLabel,
                   int columnCount,
                   int* selectedRow) {
    if (!result || result.empty()) {
        return 0;
    }

    static int currentPage = 0;
    static string lastTitle;
    if (title != lastTitle) {
        currentPage = 0;
        lastTitle = title;
    }

    int totalColumns = static_cast<int>(result.num_fields());
    int displayColumns = (columnCount > 0 && columnCount <= totalColumns) ? columnCount : totalColumns;
    if (displayColumns > 16) displayColumns = 16;

    const int maxPageSize = 100;
    int pageSize = (Settings::pageSize > 0) ? Settings::pageSize : 10;
    if (pageSize > maxPageSize) pageSize = maxPageSize;

    int pageRows[maxPageSize];
    string searchQuery;
    string lowerQuery;

    if (!isInteractive()) {
        while (true) {
            int totalMatches = 0;
            int totalPages = 1;
            int rowsOnPage = collectPageRows(result, displayColumns, lowerQuery, currentPage, pageSize, pageRows, totalMatches, totalPages);

            int minWidth = static_cast<int>(38 + actionLabel.length());
            if (minWidth < 74) minWidth = 74;
            int totalWidth = renderPageTable(result, pageRows, rowsOnPage, totalMatches, currentPage, totalPages, displayColumns, title, searchQuery, -1, minWidth);

            if (totalPages > 1) {
                cout << "[1] Previous Page | [2] Next Page | [3] Search | [4] " << actionLabel << " | [5] Cancel\n";
            } else {
                cout << "[1] Search | [2] " << actionLabel << " | [3] Cancel\n";
            }
            printDivider(totalWidth, '=');

            int choice = getInput();
            if (totalPages <= 1) {
                choice = (choice >= 1 && choice <= 3) ? (choice + 2) : -1;
            }

            switch (choice) {
                case 1:
                    if (currentPage > 0) currentPage--;
                    break;
                case 2:
                    if (currentPage + 1 < totalPages) currentPage++;
                    break;
                case 3:
                    searchQuery = trim(readLine("Enter search keyword (leave blank to clear): "));
                    lowerQuery = toLowerText(searchQuery);
                    currentPage = 0;
                    break;
                case 4: {
                    if (totalMatches == 0) {
                        cout << "[INFO] No records match the current search.\n\n";
                        pause();
                        break;
                    }
                    int id = getInput("Enter ID to select (or 0 to cancel): ");
                    if (id <= 0) break;
                    for (int row = 0; row < static_cast<int>(result.size()); ++row) {
                        if (rowMatches(result, row, displayColumns, lowerQuery) &&
                            static_cast<int>(result[row][0]) == id) {
                            if (selectedRow != nullptr) *selectedRow = row;
                            clearScreen();
                            return id;
                        }
                    }
                    clearScreen();
                    cout << "[ERROR] ID #" << id << " does not exist in the current list.\n\n";
                    pause();
                    break;
                }
                case 5:
                    clearScreen();
                    return 0;
                default:
                    break;
            }
        }
    }

    int selected = 0;
    int totalMatches = 0;
    int totalPages = 1;
    int rowsOnPage = 0;
    bool needsCollect = true;
    bool needsRedraw = true;

    while (true) {
        if (needsCollect) {
            rowsOnPage = collectPageRows(result, displayColumns, lowerQuery, currentPage, pageSize, pageRows, totalMatches, totalPages);
            if (rowsOnPage == 0) selected = 0;
            else if (selected >= rowsOnPage) selected = rowsOnPage - 1;
            needsCollect = false;
        }

        if (needsRedraw) {
            string escLabel = searchQuery.empty() ? "Cancel" : "Clear Search";
            string hint = (rowsOnPage == 0)
                ? ("S: Search | Esc: " + escLabel)
                : (string("Up/Down: Move | ") + (totalPages > 1 ? "Left/Right: Page | " : "")
                   + "S: Search | Enter: " + actionLabel + " | Esc: " + escLabel);

            int minWidth = (static_cast<int>(hint.length()) > 60) ? static_cast<int>(hint.length()) : 60;
            renderPageTable(result, pageRows, rowsOnPage, totalMatches, currentPage, totalPages, displayColumns, title, searchQuery, selected, minWidth);
            cout << hint << "\n";
            needsRedraw = false;
        }

        int key = readKey();

        if (key == KEY_UP && rowsOnPage > 0) {
            selected = (selected - 1 + rowsOnPage) % rowsOnPage;
            needsRedraw = true;
        } else if (key == KEY_DOWN && rowsOnPage > 0) {
            selected = (selected + 1) % rowsOnPage;
            needsRedraw = true;
        } else if (key == KEY_LEFT && currentPage > 0) {
            currentPage--;
            selected = 0;
            needsCollect = true;
            needsRedraw = true;
        } else if (key == KEY_RIGHT && currentPage + 1 < totalPages) {
            currentPage++;
            selected = 0;
            needsCollect = true;
            needsRedraw = true;
        } else if (key == KEY_SEARCH) {
            searchQuery = trim(readLine("\nSearch keyword (leave blank to clear): "));
            lowerQuery = toLowerText(searchQuery);
            currentPage = 0;
            selected = 0;
            needsCollect = true;
            needsRedraw = true;
        } else if (key == KEY_ENTER && rowsOnPage > 0) {
            int rowIndex = pageRows[selected];
            if (selectedRow != nullptr) *selectedRow = rowIndex;
            clearScreen();
            return static_cast<int>(result[rowIndex][0]);
        } else if (key == KEY_ESCAPE) {
            if (!searchQuery.empty()) {
                searchQuery.clear();
                lowerQuery.clear();
                currentPage = 0;
                selected = 0;
                needsCollect = true;
                needsRedraw = true;
            } else {
                clearScreen();
                return 0;
            }
        }
    }
}
