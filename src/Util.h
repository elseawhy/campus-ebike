#ifndef UTIL_H
#define UTIL_H

#include <mysql++/mysql++.h>
#include <string>
#include <utility>

class Util {
public:
    static constexpr const char *COLOR_BOLD = "\033[1m", *COLOR_DIM = "\033[90m",
                                *COLOR_GREEN = "\033[92m", *COLOR_RED = "\033[91m", *COLOR_YELLOW = "\033[93m",
                                *COLOR_ORANGE = "\033[38;5;208m", *COLOR_CYAN = "\033[96m";

    struct ExitSignal {};

    struct MenuItem {
        int action;
        std::string label;
    };

    enum PageAction { PAGE_CANCEL, PAGE_SELECT, PAGE_ADD, PAGE_DELETE };

    struct PageConfig {
        std::string title, actionLabel;
        int columnCount = 0;
        std::string emptyMessage, addLabel = "";
        bool allowDelete = false;
    };

    struct PageChoice {
        int action = PAGE_CANCEL, id = 0, rowIndex = -1;
        bool hasRow() const { return id > 0 && rowIndex >= 0; }
    };

    template <typename ValueType>
    static bool parseNumber(const std::string& text, ValueType& outValue) {
        constexpr bool isFloat = std::is_floating_point_v<ValueType>;
        bool hasDigit = false, hasDot = false;
        for (size_t index = (text[0] == '+' || text[0] == '-') ? 1 : 0; index < text.size(); ++index)
            if (text[index] >= '0' && text[index] <= '9') hasDigit = true;
            else if (isFloat && text[index] == '.' && !hasDot) hasDot = true;
            else return false;
        if (!hasDigit) return false;
        try {
            if constexpr (isFloat) outValue = std::stod(text);
            else outValue = std::stoi(text);
            return true;
        } catch (...) { return false; }
    }

    static bool parseBounded(const std::string& text, int& outValue, int minValue, int maxValue) {
        int parsed = 0;
        if (!parseNumber(text, parsed) || parsed < minValue || parsed > maxValue) return false;
        outValue = parsed;
        return true;
    }

    template <typename ValueType>
    static bool promptNumber(const std::string& prompt, ValueType& outValue, ValueType minValue, ValueType maxValue,
                             const std::string& rangeError) {
        std::string rawInput = readLine(prompt);
        ValueType parsed{};
        if (rawInput.empty()) return false;
        else if (!parseNumber(rawInput, parsed)) showMessage("[ERROR] Invalid number. " + rangeError);
        else if ((minValue == ValueType{0}) ? (rawInput[0] == '-' || parsed < ValueType{0}) : (parsed == ValueType{0})) return false;
        else if (parsed < minValue || parsed > maxValue) showMessage("[ERROR] " + rangeError);
        else {
            outValue = std::is_floating_point_v<ValueType> ? static_cast<ValueType>(static_cast<long long>(parsed * 100.0 + 0.5) / 100.0) : parsed;
            return true;
        }
        return false;
    }

    static std::string readLine(const std::string& prompt = "");
    static std::string readPassword(const std::string& prompt);

    static std::string trim(const std::string& text) {
        size_t start = text.find_first_not_of(" \t\r\n");
        return (start == std::string::npos) ? "" : text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
    }

    static std::string pad(std::string text, int width) {
        int missing = (width < 0 ? -width : width) - utf8Length(text);
        if (missing > 0) text.insert(width < 0 ? 0 : text.size(), static_cast<size_t>(missing), ' ');
        return text;
    }

    static std::string truncateUtf8(const std::string& text, int maxChars) {
        if (utf8Length(text) <= maxChars) return text;
        for (size_t byteCut = 0, remaining = static_cast<size_t>(maxChars - 3); byteCut < text.length(); ++byteCut)
            if ((static_cast<unsigned char>(text[byteCut]) & 0xC0) != 0x80 && remaining-- == 0) return text.substr(0, byteCut) + "...";
        return text;
    }

    static std::string colorText(const char* color, const std::string& text, bool isError = false);
    static const char* accentColor(bool returnLabel = false);
    static void applyHighlightColor(const std::string& rawKey);
    static std::string selectHighlightColor();

    template <typename StringType>
    static int utf8Length(const StringType& text) {
        int count = 0;
        for (size_t index = 0, length = text.size(); index < length; ++index)
            if (text.data()[index] == '\033' && index + 1 < length && text.data()[index + 1] == '[')
                for (index += 2; index < length && (static_cast<unsigned char>(text.data()[index]) < 0x40 || static_cast<unsigned char>(text.data()[index]) > 0x7E); ++index) continue;
            else if ((static_cast<unsigned char>(text.data()[index]) & 0xC0) != 0x80) ++count;
        return count;
    }

    static int percentOf(int part, int total) {
        return (total > 0) ? static_cast<int>((part * 100.0) / total + 0.5) : 0;
    }

    static int selectMenu(const std::string& title, std::initializer_list<MenuItem> items, int width = 60, const std::string& headerText = "", const std::string& escapeLabel = "Back");

    static bool confirm(const std::string& header, const std::string& body = "", const std::string& prompt = "", int width = -55) {
        if (!prompt.empty()) printHeader(header, width, body);
        return (readLine(prompt.empty() ? header : prompt)[0] | 32) == 'y';
    }

    static void pause();
    static void showMessage(const std::string& message, bool isError = false);
    static void showCard(const std::string& title, const std::string& body, int width = 60);
    static void printHeader(const std::string& title, int width = 60, const std::string& body = "");
    static std::string formatNumber(double value, int decimals = 2);
    static std::string formatTableBody(const mysqlpp::StoreQueryResult& result, int& minWidth, const int* rows = nullptr,
                                       int rowCount = -1, int displayColumns = 3, int selected = -1, const std::string& emptyText = "");

    static std::string promptTextUpdate(const std::string& header, const std::string& currentLabel, const std::string& currentValue,
                                        const std::string& prompt, int maxLength) {
        if (!header.empty()) printHeader(header, currentValue.empty() ? 55 : -55, currentValue.empty() ? "" : ("Current " + currentLabel + ": " + currentValue + "\n\n"));
        std::string newValue = readLine(prompt);
        if (newValue.empty() || (newValue == "0" && prompt.find("0 to cancel") != std::string::npos) || newValue == currentValue) return "";
        if (utf8Length(newValue) <= maxLength) return newValue;
        showMessage("[ERROR] " + currentLabel + " must be at most " + std::to_string(maxLength) + " characters.");
        return "";
    }

    static std::string promptReasonConfirm(const std::string& header, const std::string& warning, const std::string& confirmPrompt, int width = -55) {
        printHeader(header, width, warning + "\n\n");
        std::string reason = promptTextUpdate("", "Reason", "", "Enter reason (or 0 to cancel): ", 255);
        return (!reason.empty() && confirm(confirmPrompt)) ? reason : "";
    }

    static void clearPageState(const std::string& title = "");
    static PageChoice paginate(const mysqlpp::StoreQueryResult& result, const PageConfig& config);
};

#ifdef DATABASE_H

template <bool withTx = false, typename ResultType, typename Func, typename... Args>
inline bool runQuery(ResultType& outResult, const char* errorContext, const Func& func, const Args&... args) {
    try {
        if constexpr (withTx) {
            mysqlpp::Transaction transaction(Database::conn);
            outResult = func(args...);
            if constexpr (!std::is_arithmetic_v<ResultType>) transaction.commit();
            else if (static_cast<long long>(outResult) > 0) transaction.commit();
        } else if constexpr (std::is_convertible_v<const Func&, std::string> && std::is_same_v<ResultType, bool>)
            outResult = Database::execute(func, args...).rows() > 0;
        else if constexpr (std::is_convertible_v<const Func&, std::string>)
            outResult = Database::query(func, args...);
        else outResult = func(args...);
        return true;
    } catch (const mysqlpp::BadQuery& exception) {
        if (errorContext != nullptr && *errorContext != '\0') Util::showMessage(std::string("[ERROR] ") + errorContext + ": " + (exception.errnum() == 1062 ? "Duplicate value already exists." : exception.what()), true);
    } catch (const mysqlpp::Exception& exception) {
        if (errorContext != nullptr && *errorContext != '\0') Util::showMessage(std::string("[ERROR] ") + errorContext + ": " + exception.what(), true);
    }
    return false;
}

inline bool verifySession(char requiredRole = '\0') {
    mysqlpp::StoreQueryResult result;
    return runQuery(result, "Failed to verify session",
        requiredRole == 'A' ? "SELECT 1 FROM USER WHERE UserID = %0 AND DeletionDate IS NULL AND Role = 'A';"
        : (requiredRole == 'E' ? "SELECT 1 FROM USER WHERE UserID = %0 AND DeletionDate IS NULL AND Role IN ('E', 'A');"
                               : "SELECT 1 FROM USER WHERE UserID = %0 AND DeletionDate IS NULL;"), Database::currentUserID) && !result.empty();
}

template <typename Func, typename... Args>
inline bool fetchResult(mysqlpp::StoreQueryResult& outResult, const std::string& emptyMessage, const Func& queryFunc, const Args&... args) {
    if (!runQuery(outResult, "Query failed", queryFunc, args...)) return false;
    if (outResult.empty()) Util::showMessage(emptyMessage);
    return !outResult.empty();
}

template <typename Func, typename... Args>
inline Util::PageChoice paginate(bool& needsRefresh, mysqlpp::StoreQueryResult& outResult, const Util::PageConfig& config, const Func& queryFunc, const Args&... args) {
    if (needsRefresh && !runQuery(outResult, "Query failed", queryFunc, args...)) return {};
    needsRefresh = false;
    return Util::paginate(outResult, config);
}

template <typename Func, typename... Args>
inline Util::PageChoice paginate(mysqlpp::StoreQueryResult& outResult, const Util::PageConfig& config, const Func& queryFunc, const Args&... args) {
    return runQuery(outResult, "Query failed", queryFunc, args...) ? Util::paginate(outResult, config) : Util::PageChoice{};
}

#endif

#endif // UTIL_H
