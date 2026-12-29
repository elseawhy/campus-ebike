#include "Database.h"
#include "Query.h"
#include "Settings.h"
#include "Util.h"
#include <iostream>

using namespace std;

static void promptDefault(string& target) {
    for (string input, label = (&target == &Settings::dbHost) ? "Database Host" : ((&target == &Settings::dbName) ? "Database Name" : "Database User"); !(input = Util::readLine(label + " [" + target + "]: ")).empty(); )
        if (size_t maxLength = (&target == &Settings::dbHost) ? 255 : ((&target == &Settings::dbName) ? 64 : 32); Settings::isValidDbText(input, maxLength)) {
            target = input;
            return;
        } else cout << "[ERROR] " << label << " must use printable ASCII without spaces (max " << maxLength << " chars).\n";
}

int Database::init() {
    try {
        bool isFirstSetup = !Settings::load();
        if (isFirstSetup) {
            cout << "=====================================================\n       CAMPUS E-BIKE SYSTEM - FIRST BOOT SETUP       \n"
                    "=====================================================\nNo configuration found. Please enter database details\n(Press Enter to accept [defaults]):\n\n";
            promptDefault(Settings::dbHost);
            for (string input; !(input = Util::readLine("Database Port [" + to_string(Settings::dbPort) + "]: ")).empty(); )
                if (Util::parseBounded(input, Settings::dbPort, 1, 65535)) break;
                else cout << "[ERROR] Port must be a number between 1 and 65535.\n";
            promptDefault(Settings::dbName);
            promptDefault(Settings::dbUser);
            Settings::dbPass = Util::readPassword("Database Password: ");
            cout << "=====================================================\n\n";
        }

        cout << "Connecting to MariaDB server at " << Settings::dbHost << ":" << Settings::dbPort << "...\n";
        conn.set_option(new mysqlpp::SetCharsetNameOption("utf8mb4"));
        conn.set_option(new mysqlpp::FoundRowsOption(true));
        conn.connect("", Settings::dbHost.c_str(), Settings::dbUser.c_str(), Settings::dbPass.c_str(), static_cast<unsigned int>(Settings::dbPort));

        string escapedDbName;
        for (char character : Settings::dbName) escapedDbName.append(character == '`' ? 2 : 1, character);
        execute("CREATE DATABASE IF NOT EXISTS `" + escapedDbName + "` CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;");
        conn.select_db(Settings::dbName.c_str());

        const char* tableSchemas[] = {
            "LOCATION (LocationID INT AUTO_INCREMENT PRIMARY KEY, LocationName VARCHAR(50) NOT NULL UNIQUE, Capacity INT NOT NULL DEFAULT 20)",
            "MODEL (ModelID INT AUTO_INCREMENT PRIMARY KEY, ModelName VARCHAR(50) NOT NULL UNIQUE)",
            R"(USER (UserID INT AUTO_INCREMENT PRIMARY KEY, Name VARCHAR(100) NOT NULL, Email VARCHAR(100) NOT NULL UNIQUE,
            Username VARCHAR(20) NOT NULL UNIQUE, PhoneNumber VARCHAR(20) NOT NULL, Password VARCHAR(255) NOT NULL,
            Role ENUM('S','N','E','A') NOT NULL DEFAULT 'N' COMMENT 'S=Student, N=Non-Student, E=Employee/Staff, A=Admin',
            DeletionReason VARCHAR(255) DEFAULT NULL, DeletionDate DATETIME DEFAULT NULL, INDEX index_user_deletion (DeletionDate)))",
            R"(RATE_HISTORY (RateID INT AUTO_INCREMENT PRIMARY KEY, ModelID INT NOT NULL, HourlyRate DECIMAL(5,2) NOT NULL DEFAULT 5.00,
            StartDate DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP, EndDate DATETIME NULL DEFAULT NULL COMMENT 'NULL means currently active rate',
            INDEX index_rate_active (ModelID, EndDate), INDEX index_rate_model_start (ModelID, StartDate, RateID),
            CONSTRAINT fk_rate_model FOREIGN KEY (ModelID) REFERENCES MODEL (ModelID) ON DELETE CASCADE))",
            R"(BIKE (BikeID INT AUTO_INCREMENT PRIMARY KEY, ModelID INT NOT NULL, LocationID INT NOT NULL,
            State ENUM('A','I','L','C','D','R','S','X') NOT NULL DEFAULT 'A' COMMENT 'A=Available, I=In Use, L=Low Battery, C=Charging, D=Damaged, R=Under Repair, S=Stolen, X=Disposed',
            DeletionReason VARCHAR(255) DEFAULT NULL, DeletionDate DATETIME DEFAULT NULL, INDEX index_bike_station_state (LocationID, State),
            CONSTRAINT fk_bike_model FOREIGN KEY (ModelID) REFERENCES MODEL (ModelID), CONSTRAINT fk_bike_location FOREIGN KEY (LocationID) REFERENCES LOCATION (LocationID)))",
            R"(DISCOUNT_HISTORY (DiscountID INT AUTO_INCREMENT PRIMARY KEY, DiscountPercent DECIMAL(5,2) NOT NULL DEFAULT 40.00,
            StartDate DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP, EndDate DATETIME NULL DEFAULT NULL COMMENT 'NULL means currently active discount',
            INDEX index_discount_active (EndDate), INDEX index_discount_start (StartDate, DiscountID)))",
            R"(RENTAL (RentalID INT AUTO_INCREMENT PRIMARY KEY, UserID INT NOT NULL, BikeID INT NOT NULL, DiscountID INT DEFAULT NULL, RateID INT DEFAULT NULL,
            StartTime DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP, EndTime DATETIME DEFAULT NULL, IsStolen TINYINT(1) NOT NULL DEFAULT 0,
            INDEX index_rental_user_end (UserID, EndTime), INDEX index_rental_end_start (EndTime, StartTime), INDEX index_rental_bike_start (BikeID, StartTime, RentalID),
            INDEX index_rental_discount (DiscountID), INDEX index_rental_rate (RateID),
            CONSTRAINT fk_rental_user FOREIGN KEY (UserID) REFERENCES USER (UserID) ON DELETE CASCADE, CONSTRAINT fk_rental_bike FOREIGN KEY (BikeID) REFERENCES BIKE (BikeID) ON DELETE CASCADE,
            CONSTRAINT fk_rental_discount FOREIGN KEY (DiscountID) REFERENCES DISCOUNT_HISTORY (DiscountID), CONSTRAINT fk_rental_rate FOREIGN KEY (RateID) REFERENCES RATE_HISTORY (RateID)))",
            R"(REPAIR (RepairID INT AUTO_INCREMENT PRIMARY KEY, UserID INT NOT NULL, BikeID INT NOT NULL, Description VARCHAR(255) NOT NULL,
            DateReported DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP, DateFixed DATETIME DEFAULT NULL, RepairCost DECIMAL(6,2) DEFAULT NULL,
            INDEX index_repair_user_fixed (UserID, DateFixed), INDEX index_repair_bike_fixed (BikeID, DateFixed),
            CONSTRAINT fk_repair_user FOREIGN KEY (UserID) REFERENCES USER (UserID) ON DELETE CASCADE, CONSTRAINT fk_repair_bike FOREIGN KEY (BikeID) REFERENCES BIKE (BikeID) ON DELETE CASCADE))"
        };
        for (const char* schema : tableSchemas) execute(string("CREATE TABLE IF NOT EXISTS ") + schema + " ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;");

        if (double activeDiscount = Query::getActiveDiscount(); activeDiscount < 0.0)
            execute("INSERT INTO DISCOUNT_HISTORY (DiscountPercent, StartDate, EndDate) VALUES (%0, NOW(), NULL);", Settings::discount);
        else Settings::discount = activeDiscount;

        const char* migrations[][3] = {
            { "IsStolen", "IsStolen TINYINT(1) NOT NULL DEFAULT 0;",
              R"(UPDATE RENTAL r JOIN BIKE b ON r.BikeID = b.BikeID
              LEFT JOIN RENTAL newer ON newer.BikeID = r.BikeID
              AND (newer.StartTime > r.StartTime OR (newer.StartTime = r.StartTime AND newer.RentalID > r.RentalID))
              SET r.IsStolen = 1 WHERE b.State = 'S' AND r.EndTime IS NOT NULL AND newer.RentalID IS NULL
              AND (b.DeletionDate IS NULL OR ABS(TIMESTAMPDIFF(SECOND, r.EndTime, b.DeletionDate)) <= 5);)" },
            { "DiscountID",
              R"(DiscountID INT DEFAULT NULL AFTER BikeID, ADD INDEX index_rental_discount (DiscountID),
              ADD CONSTRAINT fk_rental_discount FOREIGN KEY (DiscountID) REFERENCES DISCOUNT_HISTORY (DiscountID);)",
              R"(UPDATE RENTAL r JOIN USER u ON r.UserID = u.UserID
              SET r.DiscountID = (SELECT dh.DiscountID FROM DISCOUNT_HISTORY dh
              WHERE dh.EndDate IS NULL ORDER BY dh.StartDate DESC, dh.DiscountID DESC LIMIT 1) WHERE u.Role = 'S';)" },
            { "RateID",
              R"(RateID INT DEFAULT NULL AFTER DiscountID, ADD INDEX index_rental_rate (RateID),
              ADD CONSTRAINT fk_rental_rate FOREIGN KEY (RateID) REFERENCES RATE_HISTORY (RateID);)",
              R"(UPDATE RENTAL r JOIN BIKE b ON r.BikeID = b.BikeID SET r.RateID = COALESCE(
              (SELECT rh.RateID FROM RATE_HISTORY rh WHERE rh.ModelID = b.ModelID AND rh.StartDate <= r.StartTime ORDER BY rh.StartDate DESC, rh.RateID DESC LIMIT 1),
              (SELECT rh.RateID FROM RATE_HISTORY rh WHERE rh.ModelID = b.ModelID AND rh.EndDate IS NULL ORDER BY rh.StartDate DESC, rh.RateID DESC LIMIT 1));)" }
        };
        for (const auto& migration : migrations)
            if (query("SELECT 1 FROM INFORMATION_SCHEMA.COLUMNS WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'RENTAL' AND COLUMN_NAME = %0q LIMIT 1;", migration[0]).empty()) {
                execute(string("ALTER TABLE RENTAL ADD COLUMN ") + migration[1]);
                execute(migration[2]);
            }

        if (isFirstSetup && !Settings::save()) {
            cerr << "[ERROR] Could not save settings.ini to disk.\n";
            return -1;
        }
        if (query("SELECT 1 FROM USER LIMIT 1;").empty()) {
            isFirstSetup = true;
            cout << "Empty user table detected. Creating initial Admin account...\n";
            Query::createUser("System Administrator", "admin@utem.edu.my", "admin", "012-3456789", "admin123", 'A');
            cout << "[INFO] Default Admin created (Username: admin, Password: admin123, Role: A)\n";
        }
        if (isFirstSetup) {
            cout << "[SUCCESS] Database ready!\n\n";
            Util::pause();
        }
    } catch (const Util::ExitSignal&) {
        cout << "\n";
        return 0;
    } catch (const mysqlpp::Exception& exception) {
        cerr << "[ERROR] Database initialization failed: " << exception.what() << "\n";
        return -1;
    }
    return 1;
}
