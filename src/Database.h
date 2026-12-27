#ifndef DATABASE_H
#define DATABASE_H

#include <mysql++/mysql++.h>
#include <string>

class Database {
public:
    mysqlpp::Connection conn;

    int init();

    template <bool isStore = false, typename... Args>
    auto execute(const std::string& sql, const Args&... args) {
        mysqlpp::Query query = conn.query(sql);
        if constexpr (sizeof...(Args) > 0) {
            query.parse();
            mysqlpp::SQLQueryParms parameters;
            (parameters << ... << args);
            if constexpr (isStore) return query.store(parameters); else return query.execute(parameters);
        } else if constexpr (isStore) return query.store(); else return query.execute();
    }
    template <typename... Args>
    mysqlpp::StoreQueryResult operator()(const std::string& sql, const Args&... args) {
        return execute<true>(sql, args...);
    }
};

#endif
