#ifndef DATABASE_H
#define DATABASE_H

#include <mysql++/mysql++.h>
#include <string>

class Database {
public:
    bool init();
    mysqlpp::Connection& getConnection() { return conn; }

    template <typename... Args>
    mysqlpp::SimpleResult execute(const std::string& sql, const Args&... args) {
        return run(sql, [](mysqlpp::Query& query, auto&... parameters) { return query.execute(parameters...); }, args...);
    }

    template <typename... Args>
    mysqlpp::StoreQueryResult store(const std::string& sql, const Args&... args) {
        return run(sql, [](mysqlpp::Query& query, auto&... parameters) { return query.store(parameters...); }, args...);
    }

private:
    mysqlpp::Connection conn;

    template <typename Action, typename... Args>
    auto run(const std::string& sql, Action action, const Args&... args) {
        mysqlpp::Query query = conn.query(sql);
        if constexpr (sizeof...(Args) == 0) {
            return action(query);
        } else {
            query.parse();
            mysqlpp::SQLQueryParms parameters;
            (parameters << ... << args);
            return action(query, parameters);
        }
    }

    void promptFirstBoot();
    void createTablesIfNotExist();
};

#endif
