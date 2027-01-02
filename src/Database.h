#ifndef DATABASE_H
#define DATABASE_H

#include <mysql++/mysql++.h>
#include <string>

class Database {
public:
    inline static mysqlpp::Connection conn;
    inline static int currentUserID = -1;
    inline static char currentRole = '\0';

    static bool init();

    template <bool isStore = false, typename SqlType, typename... Args>
    static auto execute(const SqlType& sql, const Args&... args) {
        mysqlpp::Query query = conn.query(sql);
        if constexpr (sizeof...(Args) > 0) {
            query.parse();
            mysqlpp::SQLQueryParms parameters;
            (parameters << ... << args);
            if constexpr (isStore) return query.store(parameters);
            else return query.execute(parameters);
        } else if constexpr (isStore) return query.store();
        else return query.execute();
    }

    template <typename SqlType, typename... Args>
    static mysqlpp::StoreQueryResult query(const SqlType& sql, const Args&... args) {
        return execute<true>(sql, args...);
    }
};

#endif
