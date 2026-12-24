#ifndef DATABASE_H
#define DATABASE_H

#include <mysql++/mysql++.h>
#include <string>

class Database {
public:
    Database() = default;
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    int init();

    mysqlpp::Connection& getConnection() { return conn; }

    struct Exec {
        Database& db;
        template <typename... Args>
        mysqlpp::SimpleResult operator()(const std::string& sql, const Args&... args) const { return db.execute(sql, args...); }
    };

    template <typename... Args>
    mysqlpp::SimpleResult execute(const std::string& sql, const Args&... args) { return run<false>(sql, args...); }

    template <typename... Args>
    mysqlpp::StoreQueryResult operator()(const std::string& sql, const Args&... args) { return run<true>(sql, args...); }

private:
    mysqlpp::Connection conn;

    template <bool isStore, typename... Args>
    auto run(const std::string& sql, const Args&... args) {
        mysqlpp::Query query = conn.query(sql);
        if constexpr (sizeof...(Args) > 0) {
            query.parse();
            mysqlpp::SQLQueryParms parameters;
            (parameters << ... << args);
            if constexpr (isStore) return query.store(parameters); else return query.execute(parameters);
        } else if constexpr (isStore) return query.store();
        else return query.execute();
    }
};

#endif
