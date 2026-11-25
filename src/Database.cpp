#include "Database.h"
#include "Settings.h"
#include <iostream>

using namespace std;

Database::Database() : conn(false), connected(false) {}

Database::~Database() {
    if (connected) {
        conn.disconnect();
    }
}

mysqlpp::Connection& Database::getConnection() {
    return conn;
}

bool Database::databaseConfig() {
    if (!Settings::load("settings.ini")) {
        promptFirstBoot();
        return Settings::save("settings.ini");
    }
    return true;
}

void Database::promptFirstBoot() {
    string input;

    cout << "=====================================================\n";
    cout << "       CAMPUS E-BIKE SYSTEM - FIRST BOOT SETUP       \n";
    cout << "=====================================================\n";
    cout << "No configuration found. Please enter database details\n";
    cout << "(Press Enter to accept [defaults]):\n\n";

    cout << "Database Host [localhost]: ";
    getline(cin, input);
    if (!input.empty()) Settings::dbHost = input;

    cout << "Database Port [3306]: ";
    getline(cin, input);
    if (!input.empty()) {
        try { Settings::dbPort = static_cast<unsigned int>(stoul(input)); } catch (...) {}
    }

    cout << "Database Name [campus_ebike_db]: ";
    getline(cin, input);
    if (!input.empty()) Settings::dbName = input;

    cout << "Database User [root]: ";
    getline(cin, input);
    if (!input.empty()) Settings::dbUser = input;

    cout << "Database Password: ";
    getline(cin, input);
    Settings::dbPass = input;

    cout << "=====================================================\n\n";
}

bool Database::connectToServer() {
    try {
        cout << "Connecting to MariaDB server at " << Settings::dbHost << ":" << Settings::dbPort << "...\n";

        // Step 1: Connect to server without database
        if (conn.connect("", Settings::dbHost.c_str(), Settings::dbUser.c_str(), Settings::dbPass.c_str(), Settings::dbPort)) {
            // Step 2: Create database if missing
            mysqlpp::Query query = conn.query();
            query << "CREATE DATABASE IF NOT EXISTS " << Settings::dbName 
                  << " CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;";
            query.execute();

            // Step 3: Switch to database
            if (conn.select_db(Settings::dbName.c_str())) {
                return true;
            } else {
                cerr << "[ERROR] Failed to select database: " << conn.error() << "\n";
            }
        } else {
            cerr << "[ERROR] Server connection failed: " << conn.error() << "\n";
        }

    } catch (const mysqlpp::Exception& exception) {
        cerr << "[EXCEPTION] Connection error: " << exception.what() << "\n";
    }

    return false;
}

bool Database::createTablesIfNotExist() {
    try {
        mysqlpp::Query query = conn.query();

        // 1. LOCATION Table (LocationName matches updated ERD)
        query << "CREATE TABLE IF NOT EXISTS LOCATION ("
              << "  LocationID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  LocationName VARCHAR(50) NOT NULL UNIQUE,"
              << "  Capacity INT NOT NULL DEFAULT 20"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        // 2. MODEL Table (HourlyRate moved to RATE_HISTORY)
        query.reset();
        query << "CREATE TABLE IF NOT EXISTS MODEL ("
              << "  ModelID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  ModelName VARCHAR(50) NOT NULL UNIQUE"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        // 3. USER Table (Matches ERD: PhoneNumber, UNIQUE Username, Single-Char Role)
        query.reset();
        query << "CREATE TABLE IF NOT EXISTS USER ("
              << "  UserID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  Name VARCHAR(100) NOT NULL,"
              << "  Email VARCHAR(100) NOT NULL UNIQUE,"
              << "  Username VARCHAR(20) NOT NULL UNIQUE,"
              << "  PhoneNumber VARCHAR(20) NOT NULL,"
              << "  Password VARCHAR(255) NOT NULL,"
              << "  Role ENUM('S','N','E','A') NOT NULL DEFAULT 'N' COMMENT 'S=Student, N=Non-Student, E=Employee/Staff, A=Admin',"
              << "  DeletionReason VARCHAR(255) DEFAULT NULL,"
              << "  DeletionDate DATETIME DEFAULT NULL"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        // 4. RATE_HISTORY Table (New Table from updated ERD)
        query.reset();
        query << "CREATE TABLE IF NOT EXISTS RATE_HISTORY ("
              << "  RateID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  ModelID INT NOT NULL,"
              << "  HourlyRate DECIMAL(5,2) NOT NULL DEFAULT 5.00,"
              << "  StartDate DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,"
              << "  EndDate DATETIME NULL DEFAULT NULL COMMENT 'NULL means currently active rate',"
              << "  CONSTRAINT fk_rate_model FOREIGN KEY (ModelID) REFERENCES MODEL (ModelID) ON DELETE CASCADE"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        // 5. BIKE Table (Single-char State)
        query.reset();
        query << "CREATE TABLE IF NOT EXISTS BIKE ("
              << "  BikeID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  ModelID INT NOT NULL,"
              << "  LocationID INT NOT NULL,"
              << "  State ENUM('A','I','L','C','D','R','X') NOT NULL DEFAULT 'A' COMMENT 'A=Available, I=In Use, L=Low Battery, C=Charging, D=Damaged, R=Under Repair, X=Disposed',"
              << "  DeletionReason VARCHAR(255) DEFAULT NULL,"
              << "  DeletionDate DATETIME DEFAULT NULL,"
              << "  CONSTRAINT fk_bike_model FOREIGN KEY (ModelID) REFERENCES MODEL (ModelID),"
              << "  CONSTRAINT fk_bike_location FOREIGN KEY (LocationID) REFERENCES LOCATION (LocationID)"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        // 6. RENTAL Table (TotalFee removed as per supervisor instruction)
        query.reset();
        query << "CREATE TABLE IF NOT EXISTS RENTAL ("
              << "  RentalID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  UserID INT NOT NULL,"
              << "  BikeID INT NOT NULL,"
              << "  StartTime DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,"
              << "  EndTime DATETIME DEFAULT NULL,"
              << "  CONSTRAINT fk_rental_user FOREIGN KEY (UserID) REFERENCES USER (UserID) ON DELETE CASCADE,"
              << "  CONSTRAINT fk_rental_bike FOREIGN KEY (BikeID) REFERENCES BIKE (BikeID) ON DELETE CASCADE"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        // 7. REPAIR Table
        query.reset();
        query << "CREATE TABLE IF NOT EXISTS REPAIR ("
              << "  RepairID INT AUTO_INCREMENT PRIMARY KEY,"
              << "  UserID INT NOT NULL,"
              << "  BikeID INT NOT NULL,"
              << "  Description VARCHAR(255) NOT NULL,"
              << "  DateReported DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,"
              << "  DateFixed DATETIME DEFAULT NULL,"
              << "  RepairCost DECIMAL(6,2) DEFAULT NULL,"
              << "  CONSTRAINT fk_repair_user FOREIGN KEY (UserID) REFERENCES USER (UserID) ON DELETE CASCADE,"
              << "  CONSTRAINT fk_repair_bike FOREIGN KEY (BikeID) REFERENCES BIKE (BikeID) ON DELETE CASCADE"
              << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        query.execute();

        return true;
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Table creation failed: " << exception.what() << "\n";
        return false;
    }
}

bool Database::seedDefaultAdmin() {
    try {
        mysqlpp::Query query = conn.query();
        query << "SELECT COUNT(*) AS total FROM USER;";
        mysqlpp::StoreQueryResult result = query.store();

        if (result && !result.empty() && static_cast<long long>(result[0]["total"]) == 0) {
            cout << "Empty user table detected. Creating initial Admin account...\n";
            query.reset();
            query << "INSERT INTO USER (Name, Email, Username, PhoneNumber, Password, Role) VALUES ("
                  << "'System Administrator', 'admin@utem.edu.my', 'admin', '012-3456789', 'admin123', 'A');";
            query.execute();
            cout << "[INFO] Default Admin created (Username: admin, Password: admin123, Role: A)\n";
        }
        return true;
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Seed check failed: " << exception.what() << "\n";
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

    // 4. Seed initial admin account
    seedDefaultAdmin();

    connected = true;
    cout << "[SUCCESS] Database ready!\n\n";
    return true;
}
