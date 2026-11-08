#ifndef UTIL_H
#define UTIL_H

#include <string>
#include <cstddef>

class Util {
public:
    static constexpr size_t PAGE_SIZE = 10;

    static void clearScreen();
    static int getChoice(const std::string& prompt = "Enter your choice: ");
    static std::string readLine(const std::string& prompt = "");
    static void invalidChoice();
    static void pause(const std::string& prompt = "Press Enter to continue...");
    static void printDivider(int width = 60, char ch = '-');
    static void printHeader(const std::string& title, int width = 60, char ch = '=');

private:
    Util() = delete;
};

#endif // UTIL_H
