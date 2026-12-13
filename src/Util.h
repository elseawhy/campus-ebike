#ifndef UTIL_H
#define UTIL_H

#include <mysql++/mysql++.h>
#include <string>
#include <utility>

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
        bool resetOnSelect = false;
    };

    struct PageChoice {
        int action = PAGE_CANCEL;
        int id = 0;
        int rowIndex = -1;
    };

    template <typename ValueType = int>
    static ValueType getInput(const std::string& prompt);

    static std::string readLine(const std::string& prompt = "", bool shouldTrim = true);
    static std::string readPassword(const std::string& prompt);
    static std::string trim(const std::string& text);
    static std::string padRight(std::string text, int width);

    template <size_t OptionCount>
    static int selectMenu(const std::string& title, const MenuItem (&items)[OptionCount],
                          int width = 60, const std::string& headerText = "", bool horizontal = false) {
        return selectMenuItems(title, items, static_cast<int>(OptionCount), width, headerText, horizontal);
    }

    template <size_t OptionCount>
    static int selectMenu(const std::string& title, const std::string (&options)[OptionCount],
                          int width = 60, const std::string& headerText = "", bool horizontal = false) {
        MenuItem items[OptionCount];
        for (size_t index = 0; index < OptionCount; ++index) items[index] = { options[index], static_cast<int>(index + 1) };
        return selectMenuItems(title, items, static_cast<int>(OptionCount), width, headerText, horizontal);
    }

    static bool confirm(const std::string& prompt);
    static void pause();
    static void showMessage(const std::string& message, bool isError = false);
    static void showCard(const std::string& title, const std::string& body, int width = 60);
    static void printDivider(int width = 60);
    static void printHeader(const std::string& title, int width = 60, char fillChar = '=');
    static std::string formatNumber(double value, int decimals = 2);
    static std::string formatTablePreview(const mysqlpp::StoreQueryResult& result, int displayColumns,
                                          int& minWidth, const char* itemWord = "item");
    static std::string promptTextUpdate(const std::string& header, const std::string& currentLabel,
                                        const std::string& currentValue, const std::string& prompt,
                                        bool allowZeroCancel = false);
    static std::string promptReasonConfirm(const std::string& header, const std::string& warning,
                                           const std::string& reasonPrompt, const std::string& confirmPrompt,
                                           int width = 55);
    static void clearPageState(const std::string& title = "");
    static PageChoice paginate(const mysqlpp::StoreQueryResult& result, const PageConfig& config);

    template <typename Func, typename... Args>
    static bool runQuery(const std::string& errorContext, Func&& func, Args&&... args) {
        try {
            std::forward<Func>(func)(std::forward<Args>(args)...);
            return true;
        } catch (const mysqlpp::Exception& exception) {
            if (!errorContext.empty()) showMessage("[ERROR] " + errorContext + ": " + exception.what(), true);
            return false;
        }
    }

    template <typename ResultType, typename Func, typename... Args>
    static bool runQuery(ResultType& outResult, const std::string& errorContext, Func&& func, Args&&... args) {
        return runQuery(errorContext, [&]() {
            outResult = std::forward<Func>(func)(std::forward<Args>(args)...);
        });
    }

    template <typename Func, typename... Args>
    static bool fetchResult(mysqlpp::StoreQueryResult& outResult, const std::string& emptyMessage,
                            Func&& queryFunc, Args&&... args) {
        if (!runQuery(outResult, "Query failed", std::forward<Func>(queryFunc), std::forward<Args>(args)...)) return false;
        if (outResult.empty()) {
            if (!emptyMessage.empty()) showMessage(emptyMessage);
            return false;
        }
        return true;
    }

    template <typename Func, typename... Args>
    static bool fetchResult(bool& needsRefresh, mysqlpp::StoreQueryResult& outResult,
                            const std::string& emptyMessage, Func&& queryFunc, Args&&... args) {
        if (!needsRefresh) return true;
        needsRefresh = false;
        return fetchResult(outResult, emptyMessage, std::forward<Func>(queryFunc), std::forward<Args>(args)...);
    }

    template <typename Func, typename... Args>
    static PageChoice paginate(bool& needsRefresh, mysqlpp::StoreQueryResult& outResult,
                               const PageConfig& config, Func&& queryFunc, Args&&... args) {
        if (needsRefresh && !runQuery(outResult, "Query failed", std::forward<Func>(queryFunc), std::forward<Args>(args)...)) return {};
        needsRefresh = false;
        return paginate(outResult, config);
    }

    template <typename Func, typename... Args>
    static PageChoice paginate(mysqlpp::StoreQueryResult& outResult, const PageConfig& config,
                               Func&& queryFunc, Args&&... args) {
        bool needsRefresh = true;
        return paginate(needsRefresh, outResult, config, std::forward<Func>(queryFunc), std::forward<Args>(args)...);
    }

    template <typename QueryFunc, typename AddFunc, typename DeleteFunc, typename SelectFunc>
    static void runCrudLoop(const PageConfig& config, QueryFunc&& queryFunc,
                            AddFunc&& onAdd, DeleteFunc&& onDelete, SelectFunc&& onSelect) {
        mysqlpp::StoreQueryResult result;
        bool needsRefresh = true;
        while (true) {
            PageChoice page = paginate(needsRefresh, result, config, queryFunc);
            if (page.action == PAGE_CANCEL) return;
            if (page.action == PAGE_ADD) {
                if (onAdd()) needsRefresh = true;
                continue;
            }
            if (page.id <= 0 || page.rowIndex < 0) continue;
            if ((page.action == PAGE_DELETE) ? onDelete(result, page) : onSelect(result, page)) needsRefresh = true;
        }
    }

private:
    Util() = delete;

    static int selectMenuItems(const std::string& title, const MenuItem items[], int itemCount,
                               int width, const std::string& headerText, bool horizontal);
};

template <> int Util::getInput<int>(const std::string& prompt);
template <> double Util::getInput<double>(const std::string& prompt);

#endif // UTIL_H
