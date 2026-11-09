#ifndef DATABASE_H
#define DATABASE_H

#include <mysql++/mysql++.h>
#include <string>

using namespace std;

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

    // Config method
    bool databaseConfig();
    void promptFirstBoot();

    // Schema and initialization
    bool connectToServer();
    bool createTablesIfNotExist();
    bool seedDefaultAdmin();
};

#endif
