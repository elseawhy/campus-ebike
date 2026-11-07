#ifndef DATABASE_H
#define DATABASE_H

#include <mysql++/mysql++.h>
#include <string>

using namespace std;

struct DBConfig {
    string host = "localhost";
    unsigned int port = 3306;
    string dbName = "campus_ebike_db";
    string user = "root";
    string pass = "a0df08ca14";
};

class Database {
public:
    Database();
    ~Database();

    // Single entry point: checks config, connects, and initializes tables
    bool init();

    bool isConnected() const;
    mysqlpp::Connection& getConnection();

private:
    mysqlpp::Connection conn;
    bool connected;
    DBConfig config;

    // Config method
    bool databaseConfig();
    void promptFirstBoot();

    // Schema and initialization
    bool connectToServer();
    bool createTablesIfNotExist();
    bool seedDefaultAdmin();
    bool seedDefaultLocations();
};

#endif
