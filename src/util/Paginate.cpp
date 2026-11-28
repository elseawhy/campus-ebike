#include "util/Util.h"
#include "Settings.h"
#include <iostream>
#include <iomanip>

using namespace std;

static int renderPageTable(const mysqlpp::StoreQueryResult& result,
                           int currentPage,
                           int totalPages,
                           int startIndex,
                           int endIndex,
                           int displayCols,
                           const string& title,
                           int selected,
                           int minWidth) {
    int columnWidth[16] = {0};
    int tableWidth = 2; // 2-char cursor prefix
    for (int col = 0; col < displayCols; ++col) {
        columnWidth[col] = static_cast<int>(result.field_name(col).length());
        for (int row = startIndex; row < endIndex; ++row) {
            int cellLength = result[row][col].is_null() ? 1 : static_cast<int>(result[row][col].length());
            if (cellLength > columnWidth[col]) {
                columnWidth[col] = cellLength;
            }
        }
        tableWidth += columnWidth[col] + 2;
    }

    string headerTitle = (totalPages > 1)
        ? (title + " (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")")
        : title;

    int headerMin = static_cast<int>(headerTitle.length()) + 4;
    if (headerMin > minWidth) minWidth = headerMin;
    int totalWidth = (tableWidth > minWidth) ? tableWidth : minWidth;

    Util::clearScreen();
    Util::printHeader(headerTitle, totalWidth, '=');
    cout << "  ";
    for (int col = 0; col < displayCols; ++col) {
        cout << left << setw(columnWidth[col] + 2) << result.field_name(col);
    }
    cout << "\n";
    Util::printDivider(totalWidth, '-');

    for (int row = startIndex; row < endIndex; ++row) {
        int pageRow = row - startIndex;
        cout << ((pageRow == selected) ? "> " : "  ");
        for (int col = 0; col < displayCols; ++col) {
            cout << left << setw(columnWidth[col] + 2)
                 << (result[row][col].is_null() ? "-" : string(result[row][col]));
        }
        cout << "\n";
    }

    Util::printDivider(totalWidth, (selected < 0) ? '-' : '=');
    return totalWidth;
}

int Util::paginate(const mysqlpp::StoreQueryResult& result,
                   const string& title,
                   const string& actionLabel,
                   int columnCount) {
    if (!result || result.empty()) {
        return 0;
    }

    static int currentPage = 0;
    static string lastTitle;
    if (title != lastTitle) {
        currentPage = 0;
        lastTitle = title;
    }

    int totalRows = static_cast<int>(result.size());
    int totalColumns = static_cast<int>(result.num_fields());
    int displayCols = (columnCount > 0 && columnCount <= totalColumns)
                      ? columnCount
                      : totalColumns;
    if (displayCols > 16) displayCols = 16;

    const int pageSize = (Settings::pageSize > 0) ? Settings::pageSize : 10;
    int totalPages = (totalRows + pageSize - 1) / pageSize;
    if (totalPages == 0) totalPages = 1;
    if (currentPage < 0) currentPage = 0;
    if (currentPage >= totalPages) currentPage = totalPages - 1;

    if (!isInteractive()) {
        while (true) {
            int startIndex = currentPage * pageSize;
            int endIndex = (startIndex + pageSize < totalRows) ? (startIndex + pageSize) : totalRows;

            int minWidth = static_cast<int>(26 + actionLabel.length());
            if (minWidth < 70) minWidth = 70;
            int totalWidth = renderPageTable(result, currentPage, totalPages, startIndex, endIndex, displayCols, title, -1, minWidth);

            if (totalPages > 1) {
                cout << "[1] Previous Page | [2] Next Page | [3] " << actionLabel << " | [4] Cancel\n";
            } else {
                cout << "[1] " << actionLabel << " | [2] Cancel\n";
            }
            printDivider(totalWidth, '=');

            int choice = getInput();
            if (totalPages <= 1) {
                if (choice == 1) choice = 3;
                else if (choice == 2) choice = 4;
                else choice = -1;
            }

            switch (choice) {
                case 1:
                    if (currentPage > 0) currentPage--;
                    break;
                case 2:
                    if (currentPage + 1 < totalPages) currentPage++;
                    break;
                case 3: {
                    int id = getInput("Enter ID to select (or 0 to cancel): ");
                    if (id <= 0) break;
                    for (int row = 0; row < totalRows; ++row) {
                        if (static_cast<int>(result[row][0]) == id) {
                            clearScreen();
                            return id;
                        }
                    }
                    clearScreen();
                    cout << "[ERROR] ID #" << id << " does not exist. Please select from the list.\n\n";
                    pause();
                    break;
                }
                case 4:
                    clearScreen();
                    return 0;
                default:
                    break;
            }
        }
    }

    int selected = 0;
    bool needsRedraw = true;

    while (true) {
        int startIndex = currentPage * pageSize;
        int endIndex = (startIndex + pageSize < totalRows) ? (startIndex + pageSize) : totalRows;
        int rowsOnPage = endIndex - startIndex;

        if (needsRedraw) {
            string hint = (totalPages > 1)
                ? ("Up/Down: Move | Left/Right: Page | Enter: " + actionLabel + " | Esc: Cancel")
                : ("Up/Down: Move | Enter: " + actionLabel + " | Esc: Cancel");
            int minWidth = static_cast<int>(hint.length());
            if (minWidth < 60) minWidth = 60;

            renderPageTable(result, currentPage, totalPages, startIndex, endIndex, displayCols, title, selected, minWidth);
            cout << hint << "\n";
            needsRedraw = false;
        }

        int key = readKey();

        if (key == KEY_UP) {
            selected = (selected - 1 + rowsOnPage) % rowsOnPage;
            needsRedraw = true;
        } else if (key == KEY_DOWN) {
            selected = (selected + 1) % rowsOnPage;
            needsRedraw = true;
        } else if (key == KEY_LEFT) {
            if (currentPage > 0) {
                currentPage--;
                selected = 0;
                needsRedraw = true;
            }
        } else if (key == KEY_RIGHT) {
            if (currentPage + 1 < totalPages) {
                currentPage++;
                selected = 0;
                needsRedraw = true;
            }
        } else if (key == KEY_ENTER) {
            clearScreen();
            return static_cast<int>(result[startIndex + selected][0]);
        } else if (key == KEY_ESCAPE) {
            clearScreen();
            return 0;
        }
    }
}
