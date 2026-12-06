#ifndef UTIL_H
#define UTIL_H

#include <mysql++/mysql++.h>
#include <string>

class Util {
public:
    struct MenuItem {
        std::string label;
        int action;
    };

    static void clearScreen();

    template <typename ValueType = int>
    static ValueType getInput(const std::string& prompt = "Enter your choice: ") {
        ValueType value{};
        return parseInput(trim(readLine(prompt)), value) ? value : static_cast<ValueType>(-1);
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

    template <size_t N>
    static int selectMenu(const std::string& title,
                          const MenuItem (&items)[N],
                          int width = 60,
                          const std::string& headerText = "") {
        return selectMenuItems(title, items, static_cast<int>(N), width, headerText);
    }

    static bool confirm(const std::string& prompt);
    static void pause();
    static void showMessage(const std::string& message, bool isError = false);
    static void showError(const std::string& context, const mysqlpp::Exception& exception);
    static void showCard(const std::string& title, const std::string& body, int width = 60);
    static void printDivider(int width = 60, char fillChar = '-');
    static void printHeader(const std::string& title, int width = 60, char fillChar = '=');
    static std::string formatFixed(double value, int decimals = 2, bool showPlus = false);
    static std::string formatMoney(double amount) { return formatFixed(amount); }
    static std::string formatNumber(double value);
    static std::string formatDuration(long long seconds);

    static void printTable(const mysqlpp::StoreQueryResult& result,
                           const std::string& title,
                           const std::string& emptyMessage);

    static const int PAGE_CANCEL = 0;
    static const int PAGE_SELECT = 1;
    static const int PAGE_ADD    = 2;
    static const int PAGE_DELETE = 3;

    static int paginate(const mysqlpp::StoreQueryResult& result,
                        const std::string& title,
                        const std::string& actionLabel = "Select Item",
                        int columnCount = 0,
                        int* selectedRow = nullptr,
                        int* outAction = nullptr,
                        bool allowAdd = false,
                        bool allowDelete = false,
                        const std::string& emptyMessage = "");

    template <typename Func, typename... Args>
    static bool runQuery(const std::string& errorContext, Func func, Args&&... args) {
        try {
            func(args...);
            return true;
        } catch (const mysqlpp::Exception& exception) {
            if (!errorContext.empty()) showError(errorContext, exception);
            return false;
        }
    }

    template <typename ResultType, typename Func, typename... Args>
    static bool runQueryResult(ResultType& outResult, const std::string& errorContext, Func func, Args&&... args) {
        return runQuery(errorContext, [&]() { outResult = func(args...); });
    }

    template <typename Func, typename... Args>
    static bool fetchResult(mysqlpp::StoreQueryResult& outResult,
                            const std::string& errorContext,
                            const std::string& emptyMessage,
                            Func queryFunc,
                            Args&&... args) {
        if (!runQueryResult(outResult, errorContext, queryFunc, args...)) return false;
        if (outResult.empty()) {
            if (!emptyMessage.empty()) showMessage(emptyMessage);
            return false;
        }
        return true;
    }

    template <typename Func, typename... Args>
    static bool ensureLoaded(bool& needsRefresh,
                             mysqlpp::StoreQueryResult& outResult,
                             const std::string& errorContext,
                             const std::string& emptyMessage,
                             Func queryFunc,
                             Args&&... args) {
        if (!needsRefresh) return true;
        needsRefresh = false;
        return fetchResult(outResult, errorContext, emptyMessage, queryFunc, args...);
    }

    template <typename Func, typename... Args>
    static int fetchAndPaginate(mysqlpp::StoreQueryResult& outResult,
                                const std::string& errorContext,
                                const std::string& emptyMessage,
                                const std::string& title,
                                const std::string& actionLabel,
                                int columnCount,
                                int* selectedRow,
                                Func queryFunc,
                                Args&&... args) {
        return fetchResult(outResult, errorContext, emptyMessage, queryFunc, args...)
             ? paginate(outResult, title, actionLabel, columnCount, selectedRow)
             : 0;
    }

    template <typename Func, typename... Args>
    static void fetchAndPrintTable(const std::string& title,
                                   const std::string& emptyMessage,
                                   Func queryFunc,
                                   Args&&... args) {
        mysqlpp::StoreQueryResult result;
        if (runQueryResult(result, "Query failed", queryFunc, args...)) {
            printTable(result, title, emptyMessage);
        }
    }

    template <typename FetchFunc, typename AddFunc, typename DeleteFunc, typename SelectFunc>
    static void managePaginatedList(const std::string& errorContext,
                                    const std::string& title,
                                    const std::string& actionLabel,
                                    int columnCount,
                                    bool allowAdd,
                                    bool allowDelete,
                                    const std::string& emptyMessage,
                                    FetchFunc fetchFunc,
                                    AddFunc onAdd,
                                    DeleteFunc onDelete,
                                    SelectFunc onSelect) {
        while (true) {
            mysqlpp::StoreQueryResult result;
            if (!runQueryResult(result, errorContext, fetchFunc)) return;

            int rowIndex = -1;
            int pageAction = PAGE_CANCEL;
            int selectedID = paginate(result, title, actionLabel, columnCount,
                                      &rowIndex, &pageAction, allowAdd, allowDelete, emptyMessage);

            if (pageAction == PAGE_CANCEL) return;
            if (pageAction == PAGE_ADD) {
                onAdd();
            } else if (selectedID > 0 && rowIndex >= 0) {
                if (pageAction == PAGE_DELETE) onDelete(result[rowIndex], selectedID);
                else onSelect(selectedID);
            }
        }
    }

private:
    Util() = delete;

    static bool parseInput(const std::string& text, int& outValue);
    static bool parseInput(const std::string& text, double& outValue);

    static int selectMenuWithCount(const std::string& title,
                                   const std::string options[],
                                   int optionCount,
                                   int width,
                                   const std::string& headerText);
    static int selectMenuItems(const std::string& title,
                               const MenuItem items[],
                               int itemCount,
                               int width,
                               const std::string& headerText);
};

#endif // UTIL_H
