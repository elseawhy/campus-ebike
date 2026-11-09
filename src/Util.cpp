#include "Util.h"
#include <iostream>
#include <iomanip>
#include <limits>

using namespace std;

void Util::clearScreen() {
#ifdef _WIN32
    if (system("cls") != 0) {}
#else
    if (system("clear") != 0) {}
#endif
}

int Util::getChoice(const string& prompt) {
    if (!prompt.empty()) {
        cout << prompt;
    }
    int choice;
    if (!(cin >> choice)) {
        if (cin.eof()) exit(0);
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        return -1;
    }
    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    return choice;
}

double Util::getDouble(const string& prompt) {
    if (!prompt.empty()) {
        cout << prompt;
    }
    double value;
    if (!(cin >> value)) {
        if (cin.eof()) exit(0);
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        return -1.0;
    }
    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    return value;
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
                   size_t& currentPage,
                   const string& title,
                   const string& actionLabel,
                   const string& idPrompt,
                   size_t displayColumnCount) {
    if (!result || result.empty()) {
        return 0;
    }

    size_t totalRows = result.size();
    size_t totalColumns = result.num_fields();
    size_t columnsToDisplay = (displayColumnCount > 0 && displayColumnCount <= totalColumns)
                              ? displayColumnCount
                              : totalColumns;
    if (columnsToDisplay > 16) columnsToDisplay = 16;

    size_t totalPages = (totalRows + PAGE_SIZE - 1) / PAGE_SIZE;
    if (totalPages == 0) totalPages = 1;
    if (currentPage >= totalPages) currentPage = totalPages - 1;

    size_t startIndex = currentPage * PAGE_SIZE;
    size_t endIndex = (startIndex + PAGE_SIZE < totalRows) ? (startIndex + PAGE_SIZE) : totalRows;

    // Calculate dynamic column widths and total table width in a single pass
    size_t columnWidth[16] = {0};
    size_t tableWidth = 0;
    for (size_t col = 0; col < columnsToDisplay; ++col) {
        columnWidth[col] = result.field_name(static_cast<int>(col)).length();
        for (size_t row = startIndex; row < endIndex; ++row) {
            size_t cellLength = result[row][col].is_null() ? 1 : result[row][col].length();
            if (cellLength > columnWidth[col]) {
                columnWidth[col] = cellLength;
            }
        }
        tableWidth += columnWidth[col] + 2;
    }

    size_t minimumNavWidth = 26 + actionLabel.length(); // [1] Prev | [2] Next | [3] <actionLabel> | [4] Cancel
    if (minimumNavWidth < 70) minimumNavWidth = 70;
    int totalWidth = static_cast<int>(tableWidth > minimumNavWidth ? tableWidth : minimumNavWidth);

    static string noticeMessage = "";

    // Print Header
    clearScreen();
    if (!noticeMessage.empty()) {
        cout << noticeMessage << "\n";
        noticeMessage = "";
    }
    printHeader(title + " (Page " + to_string(currentPage + 1) + "/" + to_string(totalPages) + ")", totalWidth, '=');
    for (size_t col = 0; col < columnsToDisplay; ++col) {
        cout << left << setw(columnWidth[col] + 2) << result.field_name(static_cast<int>(col));
    }
    cout << "\n";
    printDivider(totalWidth, '-');

    // Print Rows
    for (size_t row = startIndex; row < endIndex; ++row) {
        for (size_t col = 0; col < columnsToDisplay; ++col) {
            cout << left << setw(columnWidth[col] + 2) 
                 << (result[row][col].is_null() ? "-" : result[row][col].c_str());
        }
        cout << "\n";
    }

    // Print Navigation Footer
    printDivider(totalWidth, '-');
    cout << "[1] Previous Page | [2] Next Page | [3] " << actionLabel << " | [4] Cancel\n";
    printDivider(totalWidth, '=');

    switch (getChoice()) {
        case 1:
            if (currentPage > 0) {
                currentPage--;
            } else {
                noticeMessage = "Notice: You are already on the first page.\n";
            }
            return -1;
        case 2:
            if (currentPage + 1 < totalPages) {
                currentPage++;
            } else {
                noticeMessage = "Notice: You are already on the last page.\n";
            }
            return -1;
        case 3: {
            int selectedID = getChoice(idPrompt.c_str());
            if (selectedID <= 0) {
                return -1;
            }
            // Check if entered ID exists in column 0
            bool exists = false;
            for (size_t row = 0; row < totalRows; ++row) {
                if (static_cast<int>(result[row][0]) == selectedID) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                clearScreen();
                cout << "[ERROR] ID #" << selectedID << " does not exist. Please select from the list.\n\n";
                pause();
                return -1;
            }
            clearScreen();
            return selectedID;
        }
        case 4:
            clearScreen();
            return 0;
        default:
            noticeMessage = "Invalid choice. Please try again.\n";
            return -1;
    }
}
