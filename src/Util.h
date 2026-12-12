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

    enum PageAction { PAGE_CANCEL, PAGE_SELECT, PAGE_ADD, PAGE_DELETE };

    struct PageConfig {
        std::string title;
        std::string actionLabel = "Select Item";
        int columnCount = 0;
        std::string emptyMessage = "";
        bool allowAdd = false;
        bool allowDelete = false;
        std::string addLabel = "Add";
    };

    struct PageChoice {
        int action = PAGE_CANCEL;
        int id = 0;
        int rowIndex = -1;
    };

    template <typename ValueType = int>
    static ValueType getInput(const std::string& prompt = "Enter your choice: ");

    static std::string readLine(const std::string& prompt = "");
    static std::string readPassword(const std::string& prompt = "");
    static std::string trim(const std::string& text);
    static std::string padRight(std::string text, int width);

    template <size_t N>
    static int selectMenu(const std::string& title, const std::string (&options)[N],
                          int width = 60, const std::string& headerText = "", bool horizontal = false) {
        return selectMenuWithCount(title, options, static_cast<int>(N), width, headerText, horizontal);
    }

    template <size_t N>
    static int selectMenu(const std::string& title, const MenuItem (&items)[N],
                          int width = 60, const std::string& headerText = "", bool horizontal = false) {
        return selectMenuItems(title, items, static_cast<int>(N), width, headerText, horizontal);
    }

    static bool confirm(const std::string& prompt);
    static void pause();
    static void showMessage(const std::string& message, bool isError = false);
    static void showCard(const std::string& title, const std::string& body, int width = 60);
    static void printDivider(int width = 60, char fillChar = '-');
    static void printHeader(const std::string& title, int width = 60, char fillChar = '=');
    static std::string formatNumber(double value, int decimals = 2, bool showPlus = false);
    static PageChoice paginate(const mysqlpp::StoreQueryResult& result, const PageConfig& config);

    template <typename Func, typename... Args>
    static bool runQuery(const std::string& errorContext, Func func, Args&&... args) {
        try {
            func(args...);
            return true;
        } catch (const mysqlpp::Exception& exception) {
            if (!errorContext.empty()) showMessage("[ERROR] " + errorContext + ": " + exception.what(), true);
            return false;
        }
    }

    template <typename ResultType, typename Func, typename... Args>
    static bool runQuery(ResultType& outResult, const std::string& errorContext, Func func, Args&&... args) {
        try {
            outResult = func(args...);
            return true;
        } catch (const mysqlpp::Exception& exception) {
            if (!errorContext.empty()) showMessage("[ERROR] " + errorContext + ": " + exception.what(), true);
            return false;
        }
    }

    template <typename Func, typename... Args>
    static bool fetchResult(mysqlpp::StoreQueryResult& outResult, const std::string& emptyMessage,
                            Func queryFunc, Args&&... args) {
        if (!runQuery(outResult, "Query failed", queryFunc, args...)) return false;
        if (outResult.empty()) {
            if (!emptyMessage.empty()) showMessage(emptyMessage);
            return false;
        }
        return true;
    }

    template <typename Func, typename... Args>
    static bool fetchResult(bool& needsRefresh, mysqlpp::StoreQueryResult& outResult,
                            const std::string& emptyMessage, Func queryFunc, Args&&... args) {
        if (!needsRefresh) return true;
        needsRefresh = false;
        return fetchResult(outResult, emptyMessage, queryFunc, args...);
    }

    template <typename Func, typename... Args>
    static PageChoice paginate(mysqlpp::StoreQueryResult& outResult, const PageConfig& config,
                               Func queryFunc, Args&&... args) {
        if (!runQuery(outResult, "Query failed", queryFunc, args...)) return {};
        return paginate(outResult, config);
    }

private:
    Util() = delete;

    static int selectMenuWithCount(const std::string& title, const std::string options[],
                                   int optionCount, int width, const std::string& headerText, bool horizontal);
    static int selectMenuItems(const std::string& title, const MenuItem items[],
                               int itemCount, int width, const std::string& headerText, bool horizontal);
};

template <> int Util::getInput<int>(const std::string& prompt);
template <> double Util::getInput<double>(const std::string& prompt);

#endif // UTIL_H
