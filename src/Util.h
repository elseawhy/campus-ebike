#ifndef UTIL_H
#define UTIL_H

#include <mysql++/mysql++.h>
#include <string>
#include <utility>

class Util {
public:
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
    };

    template <typename ValueType>
    static bool parseNumber(const std::string& text, ValueType& outValue) {
        constexpr bool isFloat = (ValueType{1} / ValueType{2} != ValueType{0});
        bool hasDigit = false, hasDot = false;
        for (size_t index = (text[0] == '+' || text[0] == '-') ? 1 : 0; index < text.size(); ++index)
            if (text[index] >= '0' && text[index] <= '9') hasDigit = true;
            else if (isFloat && text[index] == '.' && !hasDot) hasDot = true;
            else return false;
        try {
            if (!hasDigit) return false;
            if constexpr (isFloat) outValue = std::stod(text);
            else outValue = std::stoi(text);
            return true;
        } catch (...) {
            return false;
        }
    }

    template <typename ValueType>
    static bool parseBounded(const std::string& text, ValueType& outValue, ValueType minValue, ValueType maxValue) {
        ValueType parsed{};
        if (!parseNumber(text, parsed) || parsed < minValue || parsed > maxValue) return false;
        outValue = (ValueType{1} / ValueType{2} != ValueType{0}) ? static_cast<ValueType>(static_cast<long long>(parsed * 100.0 + 0.5) / 100.0) : parsed;
        return true;
    }

    template <typename ValueType>
    static bool promptNumber(const std::string& prompt, ValueType& outValue, ValueType minValue, ValueType maxValue,
                             const std::string& rangeError) {
        std::string rawInput = readLine(prompt);
        ValueType parsed{};
        if (rawInput.empty()) return false;
        if (!parseNumber(rawInput, parsed)) showMessage("[ERROR] Invalid number. " + rangeError);
        else if ((minValue == ValueType{0}) ? (rawInput[0] == '-' || parsed < ValueType{0}) : (parsed == ValueType{0})) return false;
        else if (parseBounded(rawInput, outValue, minValue, maxValue)) return true;
        else showMessage("[ERROR] " + rangeError);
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
        return (missing <= 0) ? text : (width < 0 ? std::string(static_cast<size_t>(missing), ' ') + text : text + std::string(static_cast<size_t>(missing), ' '));
    }
    static std::string truncateUtf8(const std::string& text, int maxChars) {
        if (utf8Length(text) <= maxChars) return text;
        for (size_t byteCut = 0, remaining = static_cast<size_t>(maxChars - 3); byteCut < text.length(); ++byteCut)
            if ((static_cast<unsigned char>(text[byteCut]) & 0xC0) != 0x80 && remaining-- == 0) return text.substr(0, byteCut) + "...";
        return text;
    }
    static int utf8Length(const std::string& text) {
        int count = 0;
        for (unsigned char character : text) if ((character & 0xC0) != 0x80) ++count;
        return count;
    }
    static int percentOf(int part, int total) {
        return (total > 0) ? static_cast<int>((part * 100.0) / total + 0.5) : 0;
    }

    static int selectMenu(const std::string& title, std::initializer_list<MenuItem> items, int width = 60, const std::string& headerText = "");
    static int selectMenu(const std::string& title, std::initializer_list<std::string> options, int width = 60, const std::string& headerText = "");

    static bool confirm(const std::string& header, const std::string& body = "", const std::string& prompt = "") {
        if (!prompt.empty()) printHeader(header, (header[0] == 'M' && header.length() > 16) ? -64 : ((header[0] == 'R' || header[8] == 'T') ? 60 : ((header[8] == 'R' || header[8] == 'F') ? -60 : -55)), body);
        char answer = readLine(prompt.empty() ? header : prompt)[0];
        return answer == 'y' || answer == 'Y';
    }
    static void pause();
    static void showMessage(const std::string& message, bool isError = false);
    static void showCard(const std::string& title, const std::string& body);
    static void printHeader(const std::string& title, int width = 60, const std::string& body = "");
    static std::string formatNumber(double value, int decimals = 2);
    static std::string formatTableBody(const mysqlpp::StoreQueryResult& result, int& minWidth, const int* rows = nullptr,
                                       int rowCount = -1, int displayColumns = 3, int selected = -1, const std::string& emptyText = "");
    static std::string promptTextUpdate(const std::string& header, const std::string& currentValue, const std::string& prompt) {
        std::string currentLabel = header.empty() ? "Reason" : (header[0] == 'C' ? header.substr(7, header.find(" (") - 7) : (header[0] == 'U' ? "Name" : (header.back() == 'n' ? "Location" : "Model")));
        if (!header.empty()) printHeader(header, currentValue.empty() ? 55 : -55, currentValue.empty() ? "" : ("Current " + currentLabel + ": " + currentValue + "\n\n"));
        std::string newValue = readLine(prompt);
        if (newValue.empty() || (newValue == "0" && prompt.find("0 to cancel") != std::string::npos) || newValue == currentValue) return "";
        if (int maxLength = (currentLabel[0] == 'R' || (currentLabel[0] == 'D' && currentLabel[9] == 'H')) ? 255 : (currentLabel[0] == 'D' ? (currentLabel[9] == 'N' ? 64 : 32) : ((currentLabel[0] == 'E' || (currentLabel[0] == 'N' && header[0] == 'C')) ? 100 : ((currentLabel[0] == 'U' || currentLabel[0] == 'P') ? 20 : 50))); utf8Length(newValue) <= maxLength) return newValue;
        else showMessage("[ERROR] " + currentLabel + " must be at most " + std::to_string(maxLength) + " characters.");
        return "";
    }
    static std::string promptReasonConfirm(const std::string& header, const std::string& confirmPrompt) {
        printHeader(header, header[1] == 'e' ? -60 : -55, header[1] == 'e' ? "WARNING: Deleting a user account will deactivate their access.\n\n" : "WARNING: Disposing a bike will permanently remove it from active service (X).\n\n");
        std::string reason = promptTextUpdate("", "", std::string("Enter reason for ") + (header[1] == 'e' ? "deletion" : "disposal") + " (or 0 to cancel): ");
        return (!reason.empty() && confirm(confirmPrompt)) ? reason : "";
    }
    static void clearPageState(const std::string& title = "");
    static PageChoice paginate(const mysqlpp::StoreQueryResult& result, const PageConfig& config);
};

#ifdef DATABASE_H
template <bool withTx = false, typename ResultType, typename Func, typename... Args>
inline bool runQuery(ResultType& outResult, const std::string& errorContext, const Func& func, const Args&... args) {
    try {
        if constexpr (withTx) {
            mysqlpp::Transaction transaction(Database::conn);
            outResult = func(args...);
            if constexpr (!std::is_arithmetic_v<ResultType>) transaction.commit();
            else if (outResult > 0) transaction.commit();
        } else if constexpr (std::is_convertible_v<const Func&, std::string>)
            outResult = Database::execute<!std::is_same_v<ResultType, mysqlpp::SimpleResult>>(func, args...);
        else outResult = func(args...);
        return true;
    } catch (const mysqlpp::BadQuery& exception) {
        if (!errorContext.empty()) Util::showMessage("[ERROR] " + errorContext + ": " + (exception.errnum() == 1062 ? "Duplicate value already exists." : exception.what()), true);
    } catch (const mysqlpp::Exception& exception) {
        if (!errorContext.empty()) Util::showMessage("[ERROR] " + errorContext + ": " + exception.what(), true);
    }
    return false;
}

inline bool verifySession(char requiredRole = '\0') {
    mysqlpp::StoreQueryResult result;
    return runQuery(result, "Failed to verify session",
        std::string("SELECT 1 FROM USER WHERE UserID = %0 AND DeletionDate IS NULL")
        + (requiredRole == 'A' ? " AND Role = 'A';" : (requiredRole == 'E' ? " AND Role IN ('E', 'A');" : ";")), Database::currentUserID) && !result.empty();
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
