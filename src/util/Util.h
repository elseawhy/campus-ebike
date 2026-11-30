#ifndef UTIL_H
#define UTIL_H

#include <mysql++/mysql++.h>
#include <iostream>
#include <string>

class Util {
public:
    static void clearScreen();

    template <typename T = int>
    static T getInput(const std::string& prompt = "Enter your choice: ") {
        if (!prompt.empty()) {
            std::cout << prompt;
        }
        T value{};
        if (!(std::cin >> value)) {
            if (std::cin.eof()) exit(0);
            std::cin.clear();
            std::cin.ignore(1024, '\n');
            return static_cast<T>(-1);
        }
        std::cin.ignore(1024, '\n');
        return value;
    }

    static std::string readLine(const std::string& prompt = "");
    static std::string readPassword(const std::string& prompt = "");
    static char toLowerChar(char character);
    static std::string trim(const std::string& text);
    static std::string padRight(std::string text, int width);

    template <size_t N>
    static int selectMenu(const std::string& title,
                          const std::string (&options)[N],
                          int width = 60,
                          const std::string& headerText = "") {
        return selectMenuWithCount(title, options, static_cast<int>(N), width, headerText);
    }

    static bool confirm(const std::string& prompt);
    static void pause(const std::string& prompt = "Press Enter to continue...");
    static void printDivider(int width = 60, char fillChar = '-');
    static void printHeader(const std::string& title, int width = 60, char fillChar = '=');
    static std::string formatMoney(double amount);
    static std::string formatNumber(double value);
    static std::string formatDuration(long long seconds);

    static void printTable(const mysqlpp::StoreQueryResult& result,
                           const std::string& title,
                           const std::string& emptyMessage);

    // Generic tabular paginator: auto-calculates dynamic column widths, table dividers,
    // renders headers and rows, and supports arrow-key row selection, keyword search,
    // and page navigation.
    // Returns:
    //   > 0 : Selected entity ID from column 0
    //     0 : User chose to Cancel (Escape)
    static int paginate(const mysqlpp::StoreQueryResult& result,
                        const std::string& title,
                        const std::string& actionLabel = "Select Item",
                        int columnCount = 0,
                        int* selectedRow = nullptr);

private:
    Util() = delete;

    static const int KEY_UP = 1;
    static const int KEY_DOWN = 2;
    static const int KEY_LEFT = 3;
    static const int KEY_RIGHT = 4;
    static const int KEY_ENTER = 5;
    static const int KEY_ESCAPE = 6;
    static const int KEY_SEARCH = 7;

    static bool isInteractive();
    static int readKey();
    static int selectMenuWithCount(const std::string& title,
                                   const std::string options[],
                                   int optionCount,
                                   int width,
                                   const std::string& headerText);
};

#endif // UTIL_H
