#ifndef UTIL_H
#define UTIL_H

#include <mysql++/mysql++.h>
#include <iostream>
#include <limits>
#include <string>
#include <cstddef>
#include <cstdlib>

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
            if (std::cin.eof()) std::exit(0);
            std::cin.clear();
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            return T{-1};
        }
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        return value;
    }

    static std::string readLine(const std::string& prompt = "");
    static bool confirm(const std::string& prompt);
    static void invalidChoice();
    static void pause(const std::string& prompt = "Press Enter to continue...");
    static void printDivider(int width = 60, char ch = '-');
    static void printHeader(const std::string& title, int width = 60, char ch = '=');

    // Generic tabular paginator: auto-calculates dynamic column widths, table dividers,
    // renders headers and rows, displays navigation menu, and validates entered ID in column 0.
    // Returns:
    //   > 0 : User entered a valid entity ID from column 0
    //     0 : User chose to Cancel (Option 4, or entered 0)
    //    -1 : User navigated (Option 1 Prev, Option 2 Next, or invalid choice) -> loop continues
    static int paginate(const mysqlpp::StoreQueryResult& result,
                        size_t& currentPage,
                        const std::string& title,
                        const std::string& actionLabel = "Select Item",
                        const std::string& idPrompt = "Enter ID to select (or 0 to cancel): ",
                        size_t displayColumnCount = 0);

private:
    Util() = delete;
    static constexpr size_t PAGE_SIZE = 10;
};

#endif // UTIL_H
