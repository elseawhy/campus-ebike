#ifndef UTIL_H
#define UTIL_H

#include <mysql++/mysql++.h>
#include <string>
#include <utility>

class Util {
public:
    struct ExitSignal {};
    struct MenuItem { std::string label; int action; };
    enum PageAction { PAGE_CANCEL, PAGE_SELECT, PAGE_ADD, PAGE_DELETE };

    struct PageConfig {
        std::string title, actionLabel = "Select Item"; int columnCount = 0; std::string emptyMessage;
        bool allowAdd = false, allowDelete = false; std::string addLabel = "Add"; bool resetOnSelect = false;
    };

    struct PageChoice { int action = PAGE_CANCEL, id = 0, rowIndex = -1; };

    template <typename ValueType>
    static bool parseNumber(const std::string& text, ValueType& outValue) {
        if (text.empty()) return false;
        constexpr bool isFloat = (ValueType{1} / ValueType{2} != ValueType{0});
        bool hasDigit = false, hasDot = false;
        for (size_t index = (text[0] == '+' || text[0] == '-') ? 1 : 0; index < text.size(); ++index) {
            if (char character = text[index]; character >= '0' && character <= '9') hasDigit = true;
            else if (isFloat && character == '.' && !hasDot) hasDot = true;
            else return false;
        }
        try {
            if (!hasDigit) return false;
            if constexpr (isFloat) outValue = std::stod(text); else outValue = std::stoi(text);
            return true;
        } catch (...) {
            return false;
        }
    }

    template <typename ValueType>
    static bool promptNumber(const std::string& prompt, ValueType& outValue, ValueType minValue, ValueType maxValue,
                             const std::string& rangeError, bool allowZero = false) {
        std::string rawInput = readLine(prompt);
        if (rawInput.empty()) return false;
        ValueType parsed{};
        if (!parseNumber(rawInput, parsed)) showMessage("[ERROR] Invalid number. " + rangeError);
        else if (allowZero ? (rawInput[0] == '-' || parsed < ValueType{0}) : (parsed == ValueType{0})) return false;
        else if (parsed < minValue || parsed > maxValue) showMessage("[ERROR] " + rangeError);
        else {
            if constexpr (ValueType{1} / ValueType{2} != ValueType{0}) parsed = roundTwoDecimals(parsed);
            outValue = parsed;
            return true;
        }
        return false;
    }

    static std::string readLine(const std::string& prompt = "", bool shouldTrim = true);
    static std::string readPassword(const std::string& prompt);
    static std::string trim(const std::string& text) {
        size_t start = text.find_first_not_of(" \t\r\n");
        return (start == std::string::npos) ? "" : text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
    }
    static std::string pad(std::string text, int width, bool alignRight = false) {
        int missing = width - utf8Length(text);
        return (missing <= 0) ? text : (alignRight ? std::string(static_cast<size_t>(missing), ' ') + text : text + std::string(static_cast<size_t>(missing), ' '));
    }
    static std::string truncateUtf8(const std::string& text, int maxChars);
    static int utf8Length(const std::string& text);
    static int percentOf(int part, int total) {
        return (total > 0) ? static_cast<int>((part * 100.0) / total + 0.5) : 0;
    }

    template <size_t OptionCount>
    static int selectMenu(const std::string& title, const MenuItem (&items)[OptionCount], int width = 60,
                          const std::string& headerText = "", bool horizontal = false) {
        return selectMenuItems(title, items, static_cast<int>(OptionCount), width, headerText, horizontal);
    }
    template <size_t OptionCount>
    static int selectMenu(const std::string& title, const std::string (&options)[OptionCount], int width = 60,
                          const std::string& headerText = "", bool horizontal = false) {
        MenuItem items[OptionCount];
        for (size_t index = 0; index < OptionCount; ++index) items[index] = { options[index], static_cast<int>(index + 1) };
        return selectMenuItems(title, items, static_cast<int>(OptionCount), width, headerText, horizontal);
    }

    static bool confirm(const std::string& prompt);
    static bool confirm(const std::string& header, const std::string& body, const std::string& prompt,
                        int width = 55, char fillChar = '-', bool showDivider = true) {
        printHeader(header, width, fillChar, body, showDivider); return confirm(prompt);
    }
    static void pause();
    static void showMessage(const std::string& message, bool isError = false);
    static void showCard(const std::string& title, const std::string& body, int width = 60);
    static void printHeader(const std::string& title, int width = 60, char fillChar = '=',
                            const std::string& body = "", bool showDivider = false);
    static std::string formatNumber(double value, int decimals = 2);
    static double roundTwoDecimals(double value) {
        return static_cast<long long>(value * 100.0 + 0.5) / 100.0;
    }
    static std::string formatTablePreview(const mysqlpp::StoreQueryResult& result, int displayColumns, int& minWidth);
    static std::string promptTextUpdate(const std::string& header, const std::string& currentLabel,
                                        const std::string& currentValue, const std::string& prompt,
                                        bool allowZeroCancel, int maxLength, char fillChar = '-');
    static std::string promptReasonConfirm(const std::string& header, const std::string& warning,
                                           const std::string& reasonPrompt, const std::string& confirmPrompt, int width = 55) {
        printHeader(header, width, '-', warning + "\n\n");
        std::string reason = promptTextUpdate("", "Reason", "", reasonPrompt, true, 255);
        return (!reason.empty() && confirm(confirmPrompt)) ? reason : "";
    }
    static void clearPageState(const std::string& title = "");
    static PageChoice paginate(const mysqlpp::StoreQueryResult& result, const PageConfig& config);

    template <typename ResultType, typename Func, typename... Args>
    static bool runQuery(ResultType& outResult, const std::string& errorContext, Func&& func, Args&&... args) {
        try {
            if constexpr (std::is_same_v<ResultType, mysqlpp::SimpleResult>) outResult = func.execute(std::forward<Args>(args)...);
            else outResult = std::forward<Func>(func)(std::forward<Args>(args)...);
            return true;
        } catch (const mysqlpp::BadQuery& exception) {
            if (!errorContext.empty()) showMessage("[ERROR] " + errorContext + ": " + (exception.errnum() == 1062 ? "Duplicate value already exists." : exception.what()), true);
        } catch (const mysqlpp::Exception& exception) {
            if (!errorContext.empty()) showMessage("[ERROR] " + errorContext + ": " + exception.what(), true);
        }
        return false;
    }

    template <typename DbType>
    static bool verifySession(DbType& db, int userID, char requiredRole = '\0') {
        mysqlpp::StoreQueryResult result;
        return runQuery(result, "Failed to verify session", db,
            std::string("SELECT 1 FROM USER WHERE UserID = %0 AND DeletionDate IS NULL")
            + (requiredRole == 'A' ? " AND Role = 'A';" : (requiredRole == 'E' ? " AND Role IN ('E', 'A');" : ";")), userID) && !result.empty();
    }

    template <typename Func, typename... Args>
    static bool fetchResult(mysqlpp::StoreQueryResult& outResult, const std::string& emptyMessage, Func&& queryFunc, Args&&... args) {
        if (!runQuery(outResult, "Query failed", std::forward<Func>(queryFunc), std::forward<Args>(args)...)) return false;
        if (!outResult.empty()) return true;
        showMessage(emptyMessage); return false;
    }

    template <typename Func, typename... Args>
    static PageChoice paginate(bool& needsRefresh, mysqlpp::StoreQueryResult& outResult, const PageConfig& config, Func&& queryFunc, Args&&... args) {
        if (needsRefresh && !runQuery(outResult, "Query failed", std::forward<Func>(queryFunc), std::forward<Args>(args)...)) return {};
        needsRefresh = false; return paginate(outResult, config);
    }

    template <typename Func, typename... Args>
    static PageChoice paginate(mysqlpp::StoreQueryResult& outResult, const PageConfig& config, Func&& queryFunc, Args&&... args) {
        bool needsRefresh = true; return paginate(needsRefresh, outResult, config, std::forward<Func>(queryFunc), std::forward<Args>(args)...);
    }

private:
    static int selectMenuItems(const std::string& title, const MenuItem items[], int itemCount,
                               int width, const std::string& headerText, bool horizontal);
};

#endif // UTIL_H
