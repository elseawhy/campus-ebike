#include "Database.h"
#include "Settings.h"
#include "query/Query.h"
#include "util/Util.h"
#include <iostream>

using namespace std;

mysqlpp::Connection& Database::getConnection() {
    return conn;
}

bool Database::databaseConfig(bool& isFirstSetup) {
    if (!Settings::load()) {
        isFirstSetup = true;
        promptFirstBoot();
        return Settings::save();
    }
    return true;
}

void Database::promptFirstBoot() {
    cout << "=====================================================\n"
         << "       CAMPUS E-BIKE SYSTEM - FIRST BOOT SETUP       \n"
         << "=====================================================\n"
         << "No configuration found. Please enter database details\n"
         << "(Press Enter to accept [defaults]):\n\n";

    string input = Util::readLine("Database Host [localhost]: ");
    if (!input.empty()) Settings::dbHost = input;

    input = Util::readLine("Database Port [3306]: ");
    if (!input.empty()) {
        try { Settings::dbPort = static_cast<unsigned int>(stoul(input)); } catch (...) {}
    }

    input = Util::readLine("Database Name [campus_ebike_db]: ");
    if (!input.empty()) Settings::dbName = input;

    input = Util::readLine("Database User [root]: ");
    if (!input.empty()) Settings::dbUser = input;

    Settings::dbPass = Util::readPassword("Database Password: ");

    cout << "=====================================================\n\n";
}

bool Database::connectToServer() {
    try {
        cout << "Connecting to MariaDB server at " << Settings::dbHost << ":" << Settings::dbPort << "...\n";

        // Step 1: Connect to server without database
        if (conn.connect("", Settings::dbHost.c_str(), Settings::dbUser.c_str(), Settings::dbPass.c_str(), Settings::dbPort)) {
            // Step 2: Create database if missing
            conn.query(
                "CREATE DATABASE IF NOT EXISTS " + Settings::dbName +
                " CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;"
            ).execute();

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

bool Database::createTablesIfNotExist(bool isFirstSetup) {
    try {
        const string tableSuffix = " ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;";
        const char* tableSchemas[] = {
            // 1. LOCATION
            R"(CREATE TABLE IF NOT EXISTS LOCATION (
                LocationID INT AUTO_INCREMENT PRIMARY KEY,
                LocationName VARCHAR(50) NOT NULL UNIQUE,
                Capacity INT NOT NULL DEFAULT 20
            ))",
            // 2. MODEL
            R"(CREATE TABLE IF NOT EXISTS MODEL (
                ModelID INT AUTO_INCREMENT PRIMARY KEY,
                ModelName VARCHAR(50) NOT NULL UNIQUE
            ))",
            // 3. USER
            R"(CREATE TABLE IF NOT EXISTS USER (
                UserID INT AUTO_INCREMENT PRIMARY KEY,
                Name VARCHAR(100) NOT NULL,
                Email VARCHAR(100) NOT NULL UNIQUE,
                Username VARCHAR(20) NOT NULL UNIQUE,
                PhoneNumber VARCHAR(20) NOT NULL,
                Password VARCHAR(255) NOT NULL,
                Role ENUM('S','N','E','A') NOT NULL DEFAULT 'N' COMMENT 'S=Student, N=Non-Student, E=Employee/Staff, A=Admin',
                DeletionReason VARCHAR(255) DEFAULT NULL,
                DeletionDate DATETIME DEFAULT NULL,
                INDEX index_user_deletion (DeletionDate)
            ))",
            // 4. RATE_HISTORY
            R"(CREATE TABLE IF NOT EXISTS RATE_HISTORY (
                RateID INT AUTO_INCREMENT PRIMARY KEY,
                ModelID INT NOT NULL,
                HourlyRate DECIMAL(5,2) NOT NULL DEFAULT 5.00,
                StartDate DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
                EndDate DATETIME NULL DEFAULT NULL COMMENT 'NULL means currently active rate',
                INDEX index_rate_active (ModelID, EndDate),
                CONSTRAINT fk_rate_model FOREIGN KEY (ModelID) REFERENCES MODEL (ModelID) ON DELETE CASCADE
            ))",
            // 5. BIKE
            R"(CREATE TABLE IF NOT EXISTS BIKE (
                BikeID INT AUTO_INCREMENT PRIMARY KEY,
                ModelID INT NOT NULL,
                LocationID INT NOT NULL,
                State ENUM('A','I','L','C','D','R','S','X') NOT NULL DEFAULT 'A' COMMENT 'A=Available, I=In Use, L=Low Battery, C=Charging, D=Damaged, R=Under Repair, S=Stolen, X=Disposed',
                DeletionReason VARCHAR(255) DEFAULT NULL,
                DeletionDate DATETIME DEFAULT NULL,
                INDEX index_bike_station_state (LocationID, State),
                CONSTRAINT fk_bike_model FOREIGN KEY (ModelID) REFERENCES MODEL (ModelID),
                CONSTRAINT fk_bike_location FOREIGN KEY (LocationID) REFERENCES LOCATION (LocationID)
            ))",
            // 6. RENTAL
            R"(CREATE TABLE IF NOT EXISTS RENTAL (
                RentalID INT AUTO_INCREMENT PRIMARY KEY,
                UserID INT NOT NULL,
                BikeID INT NOT NULL,
                StartTime DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
                EndTime DATETIME DEFAULT NULL,
                INDEX index_rental_user_end (UserID, EndTime),
                INDEX index_rental_end (EndTime),
                CONSTRAINT fk_rental_user FOREIGN KEY (UserID) REFERENCES USER (UserID) ON DELETE CASCADE,
                CONSTRAINT fk_rental_bike FOREIGN KEY (BikeID) REFERENCES BIKE (BikeID) ON DELETE CASCADE
            ))",
            // 7. REPAIR
            R"(CREATE TABLE IF NOT EXISTS REPAIR (
                RepairID INT AUTO_INCREMENT PRIMARY KEY,
                UserID INT NOT NULL,
                BikeID INT NOT NULL,
                Description VARCHAR(255) NOT NULL,
                DateReported DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
                DateFixed DATETIME DEFAULT NULL,
                RepairCost DECIMAL(6,2) DEFAULT NULL,
                INDEX index_repair_user_fixed (UserID, DateFixed),
                INDEX index_repair_bike_fixed (BikeID, DateFixed),
                CONSTRAINT fk_repair_user FOREIGN KEY (UserID) REFERENCES USER (UserID) ON DELETE CASCADE,
                CONSTRAINT fk_repair_bike FOREIGN KEY (BikeID) REFERENCES BIKE (BikeID) ON DELETE CASCADE
            ))"
        };

        mysqlpp::Query query = conn.query();
        for (const char* schema : tableSchemas) {
            query.execute(string(schema) + tableSuffix);
        }

        // Ensure existing BIKE tables include 'S' (Stolen) in the State ENUM
        if (!isFirstSetup) {
            mysqlpp::StoreQueryResult stateCol = conn.query(
                "SELECT COLUMN_TYPE FROM INFORMATION_SCHEMA.COLUMNS "
                "WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'BIKE' AND COLUMN_NAME = 'State';"
            ).store();
            if (!stateCol.empty() && string(stateCol[0]["COLUMN_TYPE"]).find("'S'") == string::npos) {
                query.execute(
                    "ALTER TABLE BIKE MODIFY COLUMN State ENUM('A','I','L','C','D','R','S','X') NOT NULL DEFAULT 'A' "
                    "COMMENT 'A=Available, I=In Use, L=Low Battery, C=Charging, D=Damaged, R=Under Repair, S=Stolen, X=Disposed';"
                );
            }
        }

        return true;
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Table creation failed: " << exception.what() << "\n";
        return false;
    }
}

bool Database::seedDefaultAdmin(bool& isFirstSetup) {
    try {
        mysqlpp::StoreQueryResult result = conn.query("SELECT COUNT(*) AS total FROM USER;").store();

        if (!result.empty() && static_cast<long long>(result[0]["total"]) == 0) {
            isFirstSetup = true;
            cout << "Empty user table detected. Creating initial Admin account...\n";
            Query::createUser(*this, "System Administrator", "admin@utem.edu.my", "admin", "012-3456789", "admin123", 'A');
            cout << "[INFO] Default Admin created (Username: admin, Password: admin123, Role: A)\n";
        } else {
            // Migrate any legacy plaintext passwords if present
            mysqlpp::StoreQueryResult plaintextUsers = conn.query(
                "SELECT UserID, Password FROM USER WHERE Password NOT LIKE '%:%';"
            ).store();
            for (size_t i = 0; i < plaintextUsers.size(); ++i) {
                Query::updateUserField(*this, static_cast<int>(plaintextUsers[i]["UserID"]),
                                       "Password", string(plaintextUsers[i]["Password"]));
            }
        }
        return true;
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Seed check failed: " << exception.what() << "\n";
        return false;
    }
}

bool Database::init() {
    bool isFirstSetup = false;

    if (!databaseConfig(isFirstSetup) ||
        !connectToServer() ||
        !createTablesIfNotExist(isFirstSetup) ||
        !seedDefaultAdmin(isFirstSetup)) {
        return false;
    }

    cout << "[SUCCESS] Database ready!\n\n";
    if (isFirstSetup) {
        Util::pause();
    }
    return true;
}
