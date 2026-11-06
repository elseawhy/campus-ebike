#include "Database.h"
#include <iostream>
#include <fstream>

using namespace std;

Database::Database() : conn(false), connected(false) {}

Database::~Database() {
    if (connected) {
        conn.disconnect();
    }
}

bool Database::isConnected() const {
    return connected;
}

mysqlpp::Connection& Database::getConnection() {
    return conn;
}

bool Database::databaseConfig() {
    ifstream file("db.conf");

    // If config does not exist, prompt user and create it
    if (!file.is_open()) {
        promptFirstBoot();

        ofstream outFile("db.conf");
        if (!outFile.is_open()) {
            cerr << "[WARNING] Could not save db.conf to disk.\n";
            return false;
        }

        outFile << "DB_HOST=" << config.host << "\n"
                << "DB_PORT=" << config.port << "\n"
                << "DB_NAME=" << config.dbName << "\n"
                << "DB_USER=" << config.user << "\n"
                << "DB_PASS=" << config.pass << "\n";
        return true;
    }

    // Config exists: read settings
    string line;
    while (getline(file, line)) {
        size_t eqPos = line.find('=');
        if (eqPos == string::npos) continue;

        string key = line.substr(0, eqPos);
        string value = line.substr(eqPos + 1);

        if (key == "DB_HOST") config.host = value;
        else if (key == "DB_PORT") config.port = stoi(value);
        else if (key == "DB_NAME") config.dbName = value;
        else if (key == "DB_USER") config.user = value;
        else if (key == "DB_PASS") config.pass = value;
    }
    return true;
}

void Database::promptFirstBoot() {
    string input;

    cout << "=====================================================\n";
    cout << "       CAMPUS E-BIKE SYSTEM - FIRST BOOT SETUP       \n";
    cout << "=====================================================\n";
    cout << "No database configuration found. Please enter details\n";
    cout << "(Press Enter to accept [defaults]):\n\n";

    cout << "Database Host [localhost]: ";
    getline(cin, input);
    if (!input.empty()) config.host = input;

    cout << "Database Port [3306]: ";
    getline(cin, input);
    if (!input.empty()) config.port = stoi(input);

    cout << "Database Name [campus_ebike_db]: ";
    getline(cin, input);
    if (!input.empty()) config.dbName = input;

    cout << "Database User [root]: ";
    getline(cin, input);
    if (!input.empty()) config.user = input;

    cout << "Database Password: ";
    getline(cin, input);
    config.pass = input;

    cout << "=====================================================\n\n";
}

bool Database::connectToServer() {
    try {
        cout << "Connecting to MariaDB server at " << config.host << ":" << config.port << "...\n";

        // Step 1: Connect to server without database
        if (conn.connect("", config.host.c_str(), config.user.c_str(), config.pass.c_str(), config.port)) {
            // Step 2: Create database if missing
            mysqlpp::Query query = conn.query();
            query << "CREATE DATABASE IF NOT EXISTS " << config.dbName 
                  << " CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;";
            query.execute();

            // Step 3: Switch to database
            if (conn.select_db(config.dbName.c_str())) {
                return true;
            } else {
                cerr << "[ERROR] Failed to select database: " << conn.error() << "\n";
            }
        } else {
            cerr << "[ERROR] Server connection failed: " << conn.error() << "\n";
        }

    } catch (const mysqlpp::Exception& ex) {
        cerr << "[EXCEPTION] Connection error: " << ex.what() << "\n";
    }

    return false;
}

bool Database::createTablesIfNotExist() {
    try {
        mysqlpp::Query query = conn.query();

        // 1. LOCATION Table
        query << "CREATE TABLE IF NOT EXISTS LOCATION ("
              << "  LocationID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  StationName VARCHAR(50) NOT NULL UNIQUE,"
              << "  Capacity INT NOT NULL DEFAULT 20"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        // 2. MODEL Table
        query.reset();
        query << "CREATE TABLE IF NOT EXISTS MODEL ("
              << "  ModelID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  ModelName VARCHAR(50) NOT NULL UNIQUE,"
              << "  HourlyRate DECIMAL(5,2) NOT NULL DEFAULT 5.00"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        // 3. USER Table (Fixed: Username is UNIQUE, column is Phone, single-char Role)
        query.reset();
        query << "CREATE TABLE IF NOT EXISTS USER ("
              << "  UserID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  Name VARCHAR(100) NOT NULL,"
              << "  Email VARCHAR(100) NOT NULL UNIQUE,"
              << "  Username VARCHAR(20) NOT NULL UNIQUE,"
              << "  Password VARCHAR(255) NOT NULL,"
              << "  Phone VARCHAR(20) NOT NULL,"
              << "  Role ENUM('S','N','E','A') NOT NULL DEFAULT 'N' COMMENT 'S=Student, N=Non-Student, E=Employee/Staff, A=Admin'"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        // 4. BIKE Table (Single-char State)
        query.reset();
        query << "CREATE TABLE IF NOT EXISTS BIKE ("
              << "  BikeID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  ModelID INT NOT NULL,"
              << "  LocationID INT NOT NULL,"
              << "  State ENUM('A','I','L','C','D','R') NOT NULL DEFAULT 'A' COMMENT 'A=Available, I=In Use, L=Low Battery, C=Charging, D=Damaged, R=Under Repair',"
              << "  CONSTRAINT fk_bike_model FOREIGN KEY (ModelID) REFERENCES MODEL (ModelID),"
              << "  CONSTRAINT fk_bike_location FOREIGN KEY (LocationID) REFERENCES LOCATION (LocationID)"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        // 5. RENTAL Table
        query.reset();
        query << "CREATE TABLE IF NOT EXISTS RENTAL ("
              << "  RentalID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  UserID INT NOT NULL,"
              << "  BikeID INT NOT NULL,"
              << "  StartTime DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,"
              << "  EndTime DATETIME DEFAULT NULL,"
              << "  TotalFee DECIMAL(6,2) DEFAULT NULL,"
              << "  CONSTRAINT fk_rental_user FOREIGN KEY (UserID) REFERENCES USER (UserID) ON DELETE CASCADE,"
              << "  CONSTRAINT fk_rental_bike FOREIGN KEY (BikeID) REFERENCES BIKE (BikeID) ON DELETE CASCADE"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        // 6. REPAIR Table
        query.reset();
        query << "CREATE TABLE IF NOT EXISTS REPAIR ("
              << "  RepairID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  BikeID INT NOT NULL,"
              << "  UserID INT NOT NULL,"
              << "  DateReported DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,"
              << "  DateFixed DATETIME DEFAULT NULL,"
              << "  Description VARCHAR(255) NOT NULL,"
              << "  RepairCost DECIMAL(6,2) DEFAULT NULL,"
              << "  CONSTRAINT fk_repair_bike FOREIGN KEY (BikeID) REFERENCES BIKE (BikeID) ON DELETE CASCADE,"
              << "  CONSTRAINT fk_repair_user FOREIGN KEY (UserID) REFERENCES USER (UserID) ON DELETE CASCADE"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        return true;
    } catch (const mysqlpp::Exception& ex) {
        cerr << "[ERROR] Table creation failed: " << ex.what() << "\n";
        return false;
    }
}

bool Database::seedDefaultAdmin() {
    try {
        mysqlpp::Query query = conn.query();
        query << "SELECT COUNT(*) AS total FROM USER;";
        mysqlpp::StoreQueryResult res = query.store();

        if (res && !res.empty() && static_cast<long long>(res[0]["total"]) == 0) {
            cout << "Empty user table detected. Creating initial Admin account...\n";
            query.reset();
            query << "INSERT INTO USER (Name, Email, Username, Password, Phone, Role) VALUES ("
                  << "'System Administrator', 'admin@utem.edu.my', 'admin', 'admin123', '012-3456789', 'A');";
            query.execute();
            cout << "[INFO] Default Admin created (Username: admin, Password: admin123, Role: A)\n";
        }
        return true;
    } catch (const mysqlpp::Exception& ex) {
        cerr << "[ERROR] Seed check failed: " << ex.what() << "\n";
        return false;
    }
}

bool Database::init() {
    // 1. Manage database configuration
    if (!databaseConfig()) {
        return false;
    }

    // 2. Connect & setup database
    if (!connectToServer()) {
        return false;
    }

    // 3. Ensure tables exist
    if (!createTablesIfNotExist()) {
        return false;
    }

    // 4. Seed initial admin
    seedDefaultAdmin();

    connected = true;
    cout << "[SUCCESS] Database ready!\n\n";
    return true;
}
