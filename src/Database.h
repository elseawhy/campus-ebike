#ifndef DATABASE_H
#define DATABASE_H

#include <mysql++/mysql++.h>

class Database {
public:
    // Single entry point: checks config, connects, and initializes tables
    bool init();

    mysqlpp::Connection& getConnection();

private:
    mysqlpp::Connection conn;

    // Config method
    bool databaseConfig(bool& isFirstSetup);
    void promptFirstBoot();

    // Schema and initialization
    bool connectToServer();
    bool createTablesIfNotExist(bool isFirstSetup);
    bool seedDefaultAdmin(bool& isFirstSetup);
};

#endif
