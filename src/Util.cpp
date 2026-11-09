#include "Util.h"
#include "Settings.h"
#include <iostream>
#include <iomanip>

using namespace std;

void Util::clearScreen() {
#ifdef _WIN32
    if (system("cls") != 0) {}
#else
    if (system("clear") != 0) {}
#endif
}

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

void Util::invalidChoice() {
    clearScreen();
    cout << "Invalid choice. Please try again.\n\n";
}

void Util::pause(const string& prompt) {
    cout << prompt;
    if (cin.rdbuf()->in_avail() > 0 && cin.peek() == '\n') {
        cin.get();
    }
    string dummy;
    getline(cin, dummy);
    clearScreen();
}

void Util::printDivider(int width, char ch) {
    cout << string(width, ch) << "\n";
}

void Util::printHeader(const string& title, int width, char ch) {
    int titleLen = title.length();
    int padding = (width > titleLen + 2) ? (width - titleLen - 2) : 0;
    int leftPad = padding / 2;
    int rightPad = padding - leftPad;

    cout << string(leftPad, ch) << " " << title << " " << string(rightPad, ch) << "\n";
}

int Util::paginate(const mysqlpp::StoreQueryResult& result,
                   int& currentPage,
                   const string& title,
                   const string& actionLabel,
                   const string& idPrompt,
                   int columnCount) {
    if (!result || result.empty()) {
        return 0;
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
    if (currentPage >= totalPages) currentPage = totalPages - 1;

    int startIndex = currentPage * pageSize;
    int endIndex = (startIndex + pageSize < totalRows) ? (startIndex + pageSize) : totalRows;

    // Calculate dynamic column widths and total table width in a single pass
    int columnWidth[16] = {0};
    int tableWidth = 0;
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

    int minWidth = static_cast<int>(26 + actionLabel.length()); // [1] Prev | [2] Next | [3] <actionLabel> | [4] Cancel
    if (minWidth < 70) minWidth = 70;
    int totalWidth = tableWidth > minWidth ? tableWidth : minWidth;

    static string notice = "";

    // Print Header
    clearScreen();
    if (!notice.empty()) {
        cout << notice << "\n";
        notice = "";
    }
    string headerTitle = (totalPages > 1)
        ? (title + " (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")")
        : title;
    printHeader(headerTitle, totalWidth, '=');
    for (int col = 0; col < displayCols; ++col) {
        cout << left << setw(columnWidth[col] + 2) << result.field_name(col);
    }
    cout << "\n";
    printDivider(totalWidth, '-');

    // Print Rows
    for (int row = startIndex; row < endIndex; ++row) {
        for (int col = 0; col < displayCols; ++col) {
            cout << left << setw(columnWidth[col] + 2) 
                 << (result[row][col].is_null() ? "-" : result[row][col].c_str());
        }
        cout << "\n";
    }

    // Print Navigation Footer
    printDivider(totalWidth, '-');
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
            if (currentPage > 0) {
                currentPage--;
            } else {
                notice = "Notice: You are already on the first page.\n";
            }
            return -1;
        case 2:
            if (currentPage + 1 < totalPages) {
                currentPage++;
            } else {
                notice = "Notice: You are already on the last page.\n";
            }
            return -1;
        case 3: {
            int id = getInput(idPrompt);
            if (id <= 0) {
                return -1;
            }
            // Check if entered ID exists in column 0
            bool exists = false;
            for (int row = 0; row < totalRows; ++row) {
                if (static_cast<int>(result[row][0]) == id) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                clearScreen();
                cout << "[ERROR] ID #" << id << " does not exist. Please select from the list.\n\n";
                pause();
                return -1;
            }
            clearScreen();
            return id;
        }
        case 4:
            clearScreen();
            return 0;
        default:
            notice = "Invalid choice. Please try again.\n";
            return -1;
    }
}
