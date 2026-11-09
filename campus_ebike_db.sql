-- ============================================================================
-- Campus E-Bike Rental System (UTeM BITU2913 Workshop 1)
-- Database Schema & Realistic Seed Dataset
-- ============================================================================
--
-- Import instructions:
--   mariadb -u root -p < campus_ebike_db.sql
-- or within MariaDB / MySQL client:
--   SOURCE /path/to/campus_ebike_db.sql;
-- ============================================================================

CREATE DATABASE IF NOT EXISTS `campus_ebike_db`
  DEFAULT CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;
USE `campus_ebike_db`;

SET FOREIGN_KEY_CHECKS = 0;

DROP TABLE IF EXISTS `RENTAL`;
DROP TABLE IF EXISTS `REPAIR`;
DROP TABLE IF EXISTS `RATE_HISTORY`;
DROP TABLE IF EXISTS `BIKE`;
DROP TABLE IF EXISTS `LOCATION`;
DROP TABLE IF EXISTS `MODEL`;
DROP TABLE IF EXISTS `USER`;

SET FOREIGN_KEY_CHECKS = 1;

-- ----------------------------------------------------------------------------
-- Table: USER
-- Roles: 'S'=Student, 'N'=Non-Student/Public, 'E'=Employee/Staff, 'A'=Admin
-- ----------------------------------------------------------------------------
CREATE TABLE `USER` (
  `UserID` int(11) NOT NULL AUTO_INCREMENT,
  `Name` varchar(100) NOT NULL,
  `Email` varchar(100) NOT NULL,
  `Username` varchar(20) NOT NULL,
  `PhoneNumber` varchar(20) NOT NULL,
  `Password` varchar(255) NOT NULL,
  `Role` enum('S','N','E','A') NOT NULL DEFAULT 'N' COMMENT 'S=Student, N=Non-Student, E=Employee/Staff, A=Admin',
  PRIMARY KEY (`UserID`),
  UNIQUE KEY `Email` (`Email`),
  UNIQUE KEY `Username` (`Username`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ----------------------------------------------------------------------------
-- Table: MODEL
-- ----------------------------------------------------------------------------
CREATE TABLE `MODEL` (
  `ModelID` int(11) NOT NULL AUTO_INCREMENT,
  `ModelName` varchar(50) NOT NULL,
  PRIMARY KEY (`ModelID`),
  UNIQUE KEY `ModelName` (`ModelName`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ----------------------------------------------------------------------------
-- Table: LOCATION
-- ----------------------------------------------------------------------------
CREATE TABLE `LOCATION` (
  `LocationID` int(11) NOT NULL AUTO_INCREMENT,
  `LocationName` varchar(50) NOT NULL,
  `Capacity` int(11) NOT NULL DEFAULT 20,
  PRIMARY KEY (`LocationID`),
  UNIQUE KEY `LocationName` (`LocationName`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ----------------------------------------------------------------------------
-- Table: BIKE
-- States: A=Available, I=In Use, L=Low Battery, C=Charging, D=Damaged, R=Under Repair
-- ----------------------------------------------------------------------------
CREATE TABLE `BIKE` (
  `BikeID` int(11) NOT NULL AUTO_INCREMENT,
  `ModelID` int(11) NOT NULL,
  `LocationID` int(11) NOT NULL,
  `State` enum('A','I','L','C','D','R') NOT NULL DEFAULT 'A' COMMENT 'A=Available, I=In Use, L=Low Battery, C=Charging, D=Damaged, R=Under Repair',
  PRIMARY KEY (`BikeID`),
  KEY `fk_bike_model` (`ModelID`),
  KEY `fk_bike_location` (`LocationID`),
  CONSTRAINT `fk_bike_location` FOREIGN KEY (`LocationID`) REFERENCES `LOCATION` (`LocationID`),
  CONSTRAINT `fk_bike_model` FOREIGN KEY (`ModelID`) REFERENCES `MODEL` (`ModelID`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ----------------------------------------------------------------------------
-- Table: RATE_HISTORY
-- ----------------------------------------------------------------------------
CREATE TABLE `RATE_HISTORY` (
  `RateID` int(11) NOT NULL AUTO_INCREMENT,
  `ModelID` int(11) NOT NULL,
  `HourlyRate` decimal(5,2) NOT NULL DEFAULT 5.00,
  `StartDate` datetime NOT NULL DEFAULT current_timestamp(),
  `EndDate` datetime DEFAULT NULL COMMENT 'NULL means currently active rate',
  PRIMARY KEY (`RateID`),
  KEY `fk_rate_model` (`ModelID`),
  CONSTRAINT `fk_rate_model` FOREIGN KEY (`ModelID`) REFERENCES `MODEL` (`ModelID`) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ----------------------------------------------------------------------------
-- Table: RENTAL
-- ----------------------------------------------------------------------------
CREATE TABLE `RENTAL` (
  `RentalID` int(11) NOT NULL AUTO_INCREMENT,
  `UserID` int(11) NOT NULL,
  `BikeID` int(11) NOT NULL,
  `StartTime` datetime NOT NULL DEFAULT current_timestamp(),
  `EndTime` datetime DEFAULT NULL,
  PRIMARY KEY (`RentalID`),
  KEY `fk_rental_user` (`UserID`),
  KEY `fk_rental_bike` (`BikeID`),
  CONSTRAINT `fk_rental_bike` FOREIGN KEY (`BikeID`) REFERENCES `BIKE` (`BikeID`) ON DELETE CASCADE,
  CONSTRAINT `fk_rental_user` FOREIGN KEY (`UserID`) REFERENCES `USER` (`UserID`) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ----------------------------------------------------------------------------
-- Table: REPAIR
-- ----------------------------------------------------------------------------
CREATE TABLE `REPAIR` (
  `RepairID` int(11) NOT NULL AUTO_INCREMENT,
  `UserID` int(11) NOT NULL,
  `BikeID` int(11) NOT NULL,
  `Description` varchar(255) NOT NULL,
  `DateReported` datetime NOT NULL DEFAULT current_timestamp(),
  `DateFixed` datetime DEFAULT NULL,
  `RepairCost` decimal(6,2) DEFAULT NULL,
  PRIMARY KEY (`RepairID`),
  KEY `fk_repair_user` (`UserID`),
  KEY `fk_repair_bike` (`BikeID`),
  CONSTRAINT `fk_repair_bike` FOREIGN KEY (`BikeID`) REFERENCES `BIKE` (`BikeID`) ON DELETE CASCADE,
  CONSTRAINT `fk_repair_user` FOREIGN KEY (`UserID`) REFERENCES `USER` (`UserID`) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- ============================================================================
-- SEED DATA
-- ============================================================================

INSERT INTO `USER` (`UserID`, `Name`, `Email`, `Username`, `PhoneNumber`, `Password`, `Role`) VALUES
(1, 'System Administrator', 'admin@utem.edu.my', 'admin', '012-3456789', 'admin123', 'A'),
(2, 'Ahmad Workshop Staff', 'staff@utem.edu.my', 'staff', '013-9876543', 'staff123', 'E'),
(3, 'Muhammad mirlll', 'amirul@student.utem.edu.my', 'amirul', '0149031368', 'a0df08ca14', 'S'),
(4, 'John Visitor (Public)', 'john@gmail.com', 'john', '019-5556677', 'user123', 'N'),
(5, 'Dr. Norazman IT Director', 'norazman@utem.edu.my', 'norazman', '012-4412389', 'admin123', 'A'),
(6, 'Pn. Zulaikha Ops Lead', 'zulaikha@utem.edu.my', 'zulaikha', '017-8823190', 'admin123', 'A'),
(7, 'Mohd Razak E-Bike Tech', 'razak@utem.edu.my', 'razak', '011-23849102', 'staff123', 'E'),
(8, 'Siti Aminah Maintenance Lead', 'siti_m@utem.edu.my', 'siti_m', '018-9923847', 'staff123', 'E'),
(9, 'K. Muthukrishnan Field Tech', 'muthu@utem.edu.my', 'muthu', '016-7281940', 'staff123', 'E'),
(10, 'Nurul Aisyah binti Rahman', 'b032110001@student.utem.edu.my', 'aisyah', '011-1029384', 'student123', 'S'),
(11, 'Muhammad Danish bin Hakimi', 'b032110002@student.utem.edu.my', 'danish', '013-4492810', 'student123', 'S'),
(12, 'Tan Wei Jie', 'b032110003@student.utem.edu.my', 'weijie', '017-3829104', 'student123', 'S'),
(13, 'Siti Sarah binti Zamri', 'b032110004@student.utem.edu.my', 'sarah', '019-2837461', 'student123', 'S'),
(14, 'Lee Jia Hao', 'b032110005@student.utem.edu.my', 'jiahao', '012-9988776', 'student123', 'S'),
(15, 'Muhammad Harith bin Azman', 'b032110006@student.utem.edu.my', 'harith', '014-5544332', 'student123', 'S'),
(16, 'Farah Nabilah binti Rosli', 'b032110007@student.utem.edu.my', 'farah', '016-1122334', 'student123', 'S'),
(17, 'Chong Jin Wen', 'b032110008@student.utem.edu.my', 'jinwen', '018-7766554', 'student123', 'S'),
(18, 'Ainul Mardhiah binti Yusof', 'b032110009@student.utem.edu.my', 'ainul', '013-8899001', 'student123', 'S'),
(19, 'Aravind a/l Subra', 'b032110010@student.utem.edu.my', 'aravind', '011-6655443', 'student123', 'S'),
(20, 'Nur Fatin binti Ismail', 'b032110011@student.utem.edu.my', 'fatin', '019-3344556', 'student123', 'S'),
(21, 'Khairul Anuar bin Basir', 'b032110012@student.utem.edu.my', 'khairul', '017-6677889', 'student123', 'S'),
(22, 'Wong Mei Ling', 'b032110013@student.utem.edu.my', 'meiling', '012-3344556', 'student123', 'S'),
(23, 'Adam Rayyan bin Zulkifli', 'b032110014@student.utem.edu.my', 'adam', '014-2233445', 'student123', 'S'),
(24, 'Syasya Amanda binti Kamal', 'b032110015@student.utem.edu.my', 'syasya', '016-8899776', 'student123', 'S'),
(25, 'Darren Cheah', 'b032110016@student.utem.edu.my', 'darren', '018-2233112', 'student123', 'S'),
(26, 'Haziq Fahmi bin Ridzuan', 'b032110017@student.utem.edu.my', 'haziq', '011-3344221', 'student123', 'S'),
(27, 'Anis Maisarah binti Halim', 'b032110018@student.utem.edu.my', 'anis', '013-5566778', 'student123', 'S'),
(28, 'Kavitha a/p Ramesh', 'b032110019@student.utem.edu.my', 'kavitha', '017-9988112', 'student123', 'S'),
(29, 'Luqman Hakim bin Fauzi', 'b032110020@student.utem.edu.my', 'luqman', '019-1122998', 'student123', 'S'),
(30, 'Ng Kai Sheng', 'b032110021@student.utem.edu.my', 'kaisheng', '012-4455667', 'student123', 'S'),
(31, 'Nadia Syafiqah binti Razali', 'b032110022@student.utem.edu.my', 'nadia', '014-8899112', 'student123', 'S'),
(32, 'Bryan Goh', 'b032110023@student.utem.edu.my', 'bryan', '016-7788990', 'student123', 'S'),
(33, 'Puteri Balqis binti Mazlan', 'b032110024@student.utem.edu.my', 'balqis', '018-4455332', 'student123', 'S'),
(34, 'Irfan Zikri bin Shahrul', 'b032110025@student.utem.edu.my', 'irfan', '011-9988443', 'student123', 'S'),
(35, 'Teo Shun Jie', 'b032110026@student.utem.edu.my', 'shunjie', '013-1122445', 'student123', 'S'),
(36, 'Aina Sofea binti Mahadir', 'b032110027@student.utem.edu.my', 'sofea', '017-2233665', 'student123', 'S'),
(37, 'Thivagar a/l Mohan', 'b032110028@student.utem.edu.my', 'thivagar', '019-7788443', 'student123', 'S'),
(38, 'Wan Aqil bin Wan Azlan', 'b032110029@student.utem.edu.my', 'aqil', '012-6677889', 'student123', 'S'),
(39, 'Nur Hazirah binti Saiful', 'b032110030@student.utem.edu.my', 'hazirah', '014-3322119', 'student123', 'S'),
(40, 'Jason Lim', 'b032110031@student.utem.edu.my', 'jason', '016-4433221', 'student123', 'S'),
(41, 'Zarith Sofia binti Zakaria', 'b032110032@student.utem.edu.my', 'zarith', '018-8877665', 'student123', 'S'),
(42, 'Syed Muhaimin bin Syed Ali', 'b032110033@student.utem.edu.my', 'muhaimin', '011-5544332', 'student123', 'S'),
(43, 'Vanisha a/p Maniam', 'b032110034@student.utem.edu.my', 'vanisha', '013-6677990', 'student123', 'S'),
(44, 'Amir Hamzah bin Osman', 'b032110035@student.utem.edu.my', 'hamzah', '017-4455112', 'student123', 'S'),
(45, 'Lim Beng Huat', 'benghuat@gmail.com', 'benghuat', '012-8877112', 'user123', 'N'),
(46, 'Emily Davis (Visiting Researcher)', 'emily.davis@cambridge.ac.uk', 'emily', '019-4455887', 'user123', 'N'),
(47, 'Ravi Kumar (Vendor Contractor)', 'ravi.tech@hotmail.com', 'ravi', '016-5544119', 'user123', 'N'),
(48, 'Siti Mariam (Alumni)', 'mariam.alumni@yahoo.com', 'mariam', '013-7766223', 'user123', 'N'),
(49, 'Tan Boon Keat (Conference Guest)', 'bk.tan@intel.com', 'boonkeat', '017-1122778', 'user123', 'N'),
(50, 'Mohd Firdaus (Delivery Partner)', 'firdaus.courier@gmail.com', 'firdaus', '011-8899223', 'user123', 'N'),
(51, 'Jessica Wong (Parent)', 'jessica.w@gmail.com', 'jessica', '018-3344889', 'user123', 'N'),
(52, 'Arun a/l Ganesan (Seminar Attendee)', 'arun.ganesan@sunway.edu.my', 'arun', '014-7766332', 'user123', 'N');

-- ----------------------------------------------------------------------------
-- Data: MODEL
-- ----------------------------------------------------------------------------
INSERT INTO `MODEL` (`ModelID`, `ModelName`) VALUES
(1, 'City Cruiser'),
(2, 'Mountain Trekker'),
(3, 'Eco Commuter'),
(4, 'Urban Glider'),
(5, 'Trail Blazer'),
(6, 'Campus Swift'),
(7, 'Cargo Hauler'),
(8, 'Aero Speedster'),
(9, 'Falcon Foldable'),
(10, 'Solar Cruiser'),
(11, 'Thunder Sport'),
(12, 'Nexus Step-Through');

-- ----------------------------------------------------------------------------
-- Data: LOCATION (UTeM Kampus Induk & Kampus Teknologi)
-- ----------------------------------------------------------------------------
INSERT INTO `LOCATION` (`LocationID`, `LocationName`, `Capacity`) VALUES
(1, 'FTMK Station', 25),
(2, 'Library Station', 20),
(3, 'Hostel Satelit Station', 30),
(4, 'Student Center Station', 20),
(5, 'Main Gate Station', 15),
(6, 'FKEKK Station', 20),
(7, 'FKM & FKP Engineering Station', 25),
(8, 'Sports Complex Station', 25),
(9, 'Chancellery Complex Station', 15),
(10, 'Hostel Lestari Station', 25);

-- ----------------------------------------------------------------------------
-- Data: RATE_HISTORY (Hourly Rental Tariffs)
-- ----------------------------------------------------------------------------
INSERT INTO `RATE_HISTORY` (`RateID`, `ModelID`, `HourlyRate`, `StartDate`, `EndDate`) VALUES
(1, 1, 3.50, DATE_SUB(NOW(), INTERVAL 90 DAY), DATE_SUB(NOW(), INTERVAL 45 DAY)),
(2, 1, 4.00, DATE_SUB(NOW(), INTERVAL 45 DAY), NULL),
(3, 2, 5.00, DATE_SUB(NOW(), INTERVAL 90 DAY), NULL),
(4, 3, 2.80, DATE_SUB(NOW(), INTERVAL 90 DAY), NULL),
(5, 4, 3.20, DATE_SUB(NOW(), INTERVAL 90 DAY), NULL),
(6, 5, 5.50, DATE_SUB(NOW(), INTERVAL 90 DAY), NULL),
(7, 6, 2.50, DATE_SUB(NOW(), INTERVAL 90 DAY), NULL),
(8, 7, 4.80, DATE_SUB(NOW(), INTERVAL 90 DAY), NULL),
(9, 8, 6.00, DATE_SUB(NOW(), INTERVAL 90 DAY), NULL),
(10, 9, 3.80, DATE_SUB(NOW(), INTERVAL 90 DAY), NULL),
(11, 10, 4.50, DATE_SUB(NOW(), INTERVAL 90 DAY), NULL),
(12, 11, 6.50, DATE_SUB(NOW(), INTERVAL 90 DAY), NULL),
(13, 12, 3.00, DATE_SUB(NOW(), INTERVAL 90 DAY), NULL);

-- ----------------------------------------------------------------------------
-- Data: BIKE Fleet (70 Units Distributed Across 10 Campus Stations)
-- Status breakdown: Available: 40 | In Use: 4 | Charging: 10 | Low Battery: 8 | Damaged: 5 | Under Repair: 3
-- ----------------------------------------------------------------------------
INSERT INTO `BIKE` (`BikeID`, `ModelID`, `LocationID`, `State`) VALUES
(1, 1, 1, 'A'),
(2, 2, 2, 'A'),
(3, 3, 3, 'A'),
(4, 4, 4, 'A'),
(5, 5, 5, 'A'),
(6, 6, 6, 'A'),
(7, 7, 7, 'A'),
(8, 8, 8, 'A'),
(9, 9, 9, 'A'),
(10, 10, 10, 'A'),
(11, 11, 1, 'A'),
(12, 12, 2, 'A'),
(13, 1, 3, 'A'),
(14, 2, 4, 'A'),
(15, 3, 5, 'A'),
(16, 4, 6, 'A'),
(17, 5, 7, 'A'),
(18, 6, 8, 'A'),
(19, 7, 9, 'A'),
(20, 8, 10, 'A'),
(21, 9, 1, 'A'),
(22, 10, 2, 'A'),
(23, 11, 3, 'A'),
(24, 12, 4, 'A'),
(25, 1, 5, 'A'),
(26, 2, 6, 'A'),
(27, 3, 7, 'A'),
(28, 4, 8, 'A'),
(29, 5, 9, 'A'),
(30, 6, 10, 'A'),
(31, 7, 1, 'A'),
(32, 8, 2, 'A'),
(33, 9, 3, 'A'),
(34, 10, 4, 'A'),
(35, 11, 5, 'A'),
(36, 12, 6, 'A'),
(37, 1, 7, 'A'),
(38, 2, 8, 'A'),
(39, 3, 9, 'A'),
(40, 4, 10, 'A'),
(41, 6, 1, 'I'),
(42, 1, 2, 'I'),
(43, 3, 3, 'I'),
(44, 4, 6, 'I'),
(45, 9, 5, 'C'),
(46, 10, 6, 'C'),
(47, 11, 7, 'C'),
(48, 12, 8, 'C'),
(49, 1, 9, 'C'),
(50, 2, 10, 'C'),
(51, 3, 1, 'C'),
(52, 4, 2, 'C'),
(53, 5, 3, 'C'),
(54, 6, 4, 'C'),
(55, 7, 5, 'L'),
(56, 8, 6, 'L'),
(57, 9, 7, 'L'),
(58, 10, 8, 'L'),
(59, 11, 9, 'L'),
(60, 12, 10, 'L'),
(61, 1, 1, 'L'),
(62, 2, 2, 'L'),
(63, 3, 3, 'D'),
(64, 4, 4, 'D'),
(65, 5, 5, 'D'),
(66, 6, 6, 'D'),
(67, 7, 7, 'D'),
(68, 8, 8, 'R'),
(69, 9, 9, 'R'),
(70, 10, 10, 'R');

-- ----------------------------------------------------------------------------
-- Data: RENTAL (211 Rental Transactions: 4 Active + 207 Completed)
-- ----------------------------------------------------------------------------
INSERT INTO `RENTAL` (`RentalID`, `UserID`, `BikeID`, `StartTime`, `EndTime`) VALUES
(1, 3, 41, DATE_SUB(NOW(), INTERVAL 28 MINUTE), NULL),
(2, 10, 42, DATE_SUB(NOW(), INTERVAL 45 MINUTE), NULL),
(3, 14, 43, DATE_SUB(NOW(), INTERVAL 15 MINUTE), NULL),
(4, 45, 44, DATE_SUB(NOW(), INTERVAL 52 MINUTE), NULL),
(5, 38, 2, DATE_SUB(NOW(), INTERVAL 302 MINUTE), DATE_SUB(NOW(), INTERVAL 255 MINUTE)),
(6, 31, 9, DATE_SUB(NOW(), INTERVAL 722 MINUTE), DATE_SUB(NOW(), INTERVAL 697 MINUTE)),
(7, 41, 6, DATE_SUB(NOW(), INTERVAL 524 MINUTE), DATE_SUB(NOW(), INTERVAL 437 MINUTE)),
(8, 18, 2, DATE_SUB(NOW(), INTERVAL 251 MINUTE), DATE_SUB(NOW(), INTERVAL 228 MINUTE)),
(9, 33, 33, DATE_SUB(NOW(), INTERVAL 121 MINUTE), DATE_SUB(NOW(), INTERVAL 32 MINUTE)),
(10, 3, 13, DATE_SUB(NOW(), INTERVAL 818 MINUTE), DATE_SUB(NOW(), INTERVAL 723 MINUTE)),
(11, 41, 27, DATE_SUB(NOW(), INTERVAL 504 MINUTE), DATE_SUB(NOW(), INTERVAL 464 MINUTE)),
(12, 51, 18, DATE_SUB(NOW(), INTERVAL 180 MINUTE), DATE_SUB(NOW(), INTERVAL 168 MINUTE)),
(13, 10, 22, DATE_SUB(NOW(), INTERVAL 211 MINUTE), DATE_SUB(NOW(), INTERVAL 164 MINUTE)),
(14, 29, 22, DATE_SUB(NOW(), INTERVAL 124 MINUTE), DATE_SUB(NOW(), INTERVAL 99 MINUTE)),
(15, 35, 7, DATE_SUB(NOW(), INTERVAL 414 MINUTE), DATE_SUB(NOW(), INTERVAL 357 MINUTE)),
(16, 41, 3, DATE_SUB(NOW(), INTERVAL 624 MINUTE), DATE_SUB(NOW(), INTERVAL 554 MINUTE)),
(17, 41, 25, DATE_SUB(NOW(), INTERVAL 592 MINUTE), DATE_SUB(NOW(), INTERVAL 570 MINUTE)),
(18, 13, 40, DATE_SUB(NOW(), INTERVAL 654 MINUTE), DATE_SUB(NOW(), INTERVAL 596 MINUTE)),
(19, 23, 5, DATE_SUB(NOW(), INTERVAL 699 MINUTE), DATE_SUB(NOW(), INTERVAL 682 MINUTE)),
(20, 32, 19, DATE_SUB(NOW(), INTERVAL 265 MINUTE), DATE_SUB(NOW(), INTERVAL 243 MINUTE)),
(21, 35, 25, DATE_SUB(NOW(), INTERVAL 516 MINUTE), DATE_SUB(NOW(), INTERVAL 469 MINUTE)),
(22, 31, 11, DATE_SUB(NOW(), INTERVAL 427 MINUTE), DATE_SUB(NOW(), INTERVAL 368 MINUTE)),
(23, 27, 18, DATE_SUB(NOW(), INTERVAL 172 MINUTE), DATE_SUB(NOW(), INTERVAL 78 MINUTE)),
(24, 17, 35, DATE_SUB(NOW(), INTERVAL 215 MINUTE), DATE_SUB(NOW(), INTERVAL 172 MINUTE)),
(25, 20, 25, DATE_SUB(NOW(), INTERVAL 706 MINUTE), DATE_SUB(NOW(), INTERVAL 660 MINUTE)),
(26, 44, 15, DATE_SUB(NOW(), INTERVAL 115 MINUTE), DATE_SUB(NOW(), INTERVAL 62 MINUTE)),
(27, 32, 3, DATE_SUB(NOW(), INTERVAL 5209 MINUTE), DATE_SUB(NOW(), INTERVAL 5160 MINUTE)),
(28, 26, 14, DATE_SUB(NOW(), INTERVAL 8395 MINUTE), DATE_SUB(NOW(), INTERVAL 8340 MINUTE)),
(29, 28, 32, DATE_SUB(NOW(), INTERVAL 6913 MINUTE), DATE_SUB(NOW(), INTERVAL 6840 MINUTE)),
(30, 10, 17, DATE_SUB(NOW(), INTERVAL 3650 MINUTE), DATE_SUB(NOW(), INTERVAL 3540 MINUTE)),
(31, 3, 35, DATE_SUB(NOW(), INTERVAL 5549 MINUTE), DATE_SUB(NOW(), INTERVAL 5460 MINUTE)),
(32, 11, 38, DATE_SUB(NOW(), INTERVAL 6583 MINUTE), DATE_SUB(NOW(), INTERVAL 6540 MINUTE)),
(33, 3, 33, DATE_SUB(NOW(), INTERVAL 6321 MINUTE), DATE_SUB(NOW(), INTERVAL 6300 MINUTE)),
(34, 38, 10, DATE_SUB(NOW(), INTERVAL 9342 MINUTE), DATE_SUB(NOW(), INTERVAL 9240 MINUTE)),
(35, 10, 39, DATE_SUB(NOW(), INTERVAL 2343 MINUTE), DATE_SUB(NOW(), INTERVAL 2280 MINUTE)),
(36, 4, 30, DATE_SUB(NOW(), INTERVAL 8005 MINUTE), DATE_SUB(NOW(), INTERVAL 7920 MINUTE)),
(37, 12, 8, DATE_SUB(NOW(), INTERVAL 9649 MINUTE), DATE_SUB(NOW(), INTERVAL 9600 MINUTE)),
(38, 25, 8, DATE_SUB(NOW(), INTERVAL 5195 MINUTE), DATE_SUB(NOW(), INTERVAL 5160 MINUTE)),
(39, 18, 1, DATE_SUB(NOW(), INTERVAL 9828 MINUTE), DATE_SUB(NOW(), INTERVAL 9780 MINUTE)),
(40, 30, 12, DATE_SUB(NOW(), INTERVAL 7835 MINUTE), DATE_SUB(NOW(), INTERVAL 7740 MINUTE)),
(41, 14, 33, DATE_SUB(NOW(), INTERVAL 7894 MINUTE), DATE_SUB(NOW(), INTERVAL 7860 MINUTE)),
(42, 33, 11, DATE_SUB(NOW(), INTERVAL 8482 MINUTE), DATE_SUB(NOW(), INTERVAL 8400 MINUTE)),
(43, 10, 39, DATE_SUB(NOW(), INTERVAL 5237 MINUTE), DATE_SUB(NOW(), INTERVAL 5220 MINUTE)),
(44, 38, 24, DATE_SUB(NOW(), INTERVAL 5002 MINUTE), DATE_SUB(NOW(), INTERVAL 4980 MINUTE)),
(45, 35, 37, DATE_SUB(NOW(), INTERVAL 2088 MINUTE), DATE_SUB(NOW(), INTERVAL 1980 MINUTE)),
(46, 26, 5, DATE_SUB(NOW(), INTERVAL 8431 MINUTE), DATE_SUB(NOW(), INTERVAL 8400 MINUTE)),
(47, 42, 31, DATE_SUB(NOW(), INTERVAL 7848 MINUTE), DATE_SUB(NOW(), INTERVAL 7800 MINUTE)),
(48, 37, 39, DATE_SUB(NOW(), INTERVAL 6504 MINUTE), DATE_SUB(NOW(), INTERVAL 6420 MINUTE)),
(49, 25, 20, DATE_SUB(NOW(), INTERVAL 6938 MINUTE), DATE_SUB(NOW(), INTERVAL 6840 MINUTE)),
(50, 33, 29, DATE_SUB(NOW(), INTERVAL 8130 MINUTE), DATE_SUB(NOW(), INTERVAL 8100 MINUTE)),
(51, 37, 15, DATE_SUB(NOW(), INTERVAL 2237 MINUTE), DATE_SUB(NOW(), INTERVAL 2220 MINUTE)),
(52, 51, 36, DATE_SUB(NOW(), INTERVAL 3943 MINUTE), DATE_SUB(NOW(), INTERVAL 3900 MINUTE)),
(53, 11, 5, DATE_SUB(NOW(), INTERVAL 9742 MINUTE), DATE_SUB(NOW(), INTERVAL 9720 MINUTE)),
(54, 32, 5, DATE_SUB(NOW(), INTERVAL 2244 MINUTE), DATE_SUB(NOW(), INTERVAL 2220 MINUTE)),
(55, 33, 16, DATE_SUB(NOW(), INTERVAL 5477 MINUTE), DATE_SUB(NOW(), INTERVAL 5400 MINUTE)),
(56, 28, 35, DATE_SUB(NOW(), INTERVAL 4108 MINUTE), DATE_SUB(NOW(), INTERVAL 4020 MINUTE)),
(57, 48, 31, DATE_SUB(NOW(), INTERVAL 4155 MINUTE), DATE_SUB(NOW(), INTERVAL 4080 MINUTE)),
(58, 42, 13, DATE_SUB(NOW(), INTERVAL 2079 MINUTE), DATE_SUB(NOW(), INTERVAL 1980 MINUTE)),
(59, 12, 23, DATE_SUB(NOW(), INTERVAL 6674 MINUTE), DATE_SUB(NOW(), INTERVAL 6600 MINUTE)),
(60, 23, 7, DATE_SUB(NOW(), INTERVAL 2388 MINUTE), DATE_SUB(NOW(), INTERVAL 2280 MINUTE)),
(61, 24, 7, DATE_SUB(NOW(), INTERVAL 3579 MINUTE), DATE_SUB(NOW(), INTERVAL 3540 MINUTE)),
(62, 39, 29, DATE_SUB(NOW(), INTERVAL 3758 MINUTE), DATE_SUB(NOW(), INTERVAL 3720 MINUTE)),
(63, 3, 30, DATE_SUB(NOW(), INTERVAL 3491 MINUTE), DATE_SUB(NOW(), INTERVAL 3420 MINUTE)),
(64, 42, 7, DATE_SUB(NOW(), INTERVAL 2604 MINUTE), DATE_SUB(NOW(), INTERVAL 2520 MINUTE)),
(65, 13, 6, DATE_SUB(NOW(), INTERVAL 3547 MINUTE), DATE_SUB(NOW(), INTERVAL 3480 MINUTE)),
(66, 26, 31, DATE_SUB(NOW(), INTERVAL 3742 MINUTE), DATE_SUB(NOW(), INTERVAL 3720 MINUTE)),
(67, 16, 25, DATE_SUB(NOW(), INTERVAL 2328 MINUTE), DATE_SUB(NOW(), INTERVAL 2280 MINUTE)),
(68, 18, 19, DATE_SUB(NOW(), INTERVAL 7008 MINUTE), DATE_SUB(NOW(), INTERVAL 6900 MINUTE)),
(69, 44, 32, DATE_SUB(NOW(), INTERVAL 3592 MINUTE), DATE_SUB(NOW(), INTERVAL 3540 MINUTE)),
(70, 29, 4, DATE_SUB(NOW(), INTERVAL 8424 MINUTE), DATE_SUB(NOW(), INTERVAL 8340 MINUTE)),
(71, 25, 21, DATE_SUB(NOW(), INTERVAL 2009 MINUTE), DATE_SUB(NOW(), INTERVAL 1920 MINUTE)),
(72, 24, 33, DATE_SUB(NOW(), INTERVAL 7822 MINUTE), DATE_SUB(NOW(), INTERVAL 7800 MINUTE)),
(73, 32, 6, DATE_SUB(NOW(), INTERVAL 3511 MINUTE), DATE_SUB(NOW(), INTERVAL 3420 MINUTE)),
(74, 27, 16, DATE_SUB(NOW(), INTERVAL 6387 MINUTE), DATE_SUB(NOW(), INTERVAL 6300 MINUTE)),
(75, 37, 38, DATE_SUB(NOW(), INTERVAL 7774 MINUTE), DATE_SUB(NOW(), INTERVAL 7680 MINUTE)),
(76, 30, 27, DATE_SUB(NOW(), INTERVAL 9747 MINUTE), DATE_SUB(NOW(), INTERVAL 9660 MINUTE)),
(77, 35, 21, DATE_SUB(NOW(), INTERVAL 5080 MINUTE), DATE_SUB(NOW(), INTERVAL 4980 MINUTE)),
(78, 18, 16, DATE_SUB(NOW(), INTERVAL 5191 MINUTE), DATE_SUB(NOW(), INTERVAL 5160 MINUTE)),
(79, 14, 30, DATE_SUB(NOW(), INTERVAL 5544 MINUTE), DATE_SUB(NOW(), INTERVAL 5520 MINUTE)),
(80, 12, 30, DATE_SUB(NOW(), INTERVAL 8247 MINUTE), DATE_SUB(NOW(), INTERVAL 8220 MINUTE)),
(81, 28, 35, DATE_SUB(NOW(), INTERVAL 3888 MINUTE), DATE_SUB(NOW(), INTERVAL 3840 MINUTE)),
(82, 43, 23, DATE_SUB(NOW(), INTERVAL 13677 MINUTE), DATE_SUB(NOW(), INTERVAL 13620 MINUTE)),
(83, 10, 11, DATE_SUB(NOW(), INTERVAL 31300 MINUTE), DATE_SUB(NOW(), INTERVAL 31200 MINUTE)),
(84, 15, 40, DATE_SUB(NOW(), INTERVAL 39851 MINUTE), DATE_SUB(NOW(), INTERVAL 39840 MINUTE)),
(85, 43, 20, DATE_SUB(NOW(), INTERVAL 40982 MINUTE), DATE_SUB(NOW(), INTERVAL 40860 MINUTE)),
(86, 44, 17, DATE_SUB(NOW(), INTERVAL 15045 MINUTE), DATE_SUB(NOW(), INTERVAL 14940 MINUTE)),
(87, 43, 10, DATE_SUB(NOW(), INTERVAL 22407 MINUTE), DATE_SUB(NOW(), INTERVAL 22320 MINUTE)),
(88, 27, 22, DATE_SUB(NOW(), INTERVAL 19891 MINUTE), DATE_SUB(NOW(), INTERVAL 19800 MINUTE)),
(89, 41, 33, DATE_SUB(NOW(), INTERVAL 32525 MINUTE), DATE_SUB(NOW(), INTERVAL 32400 MINUTE)),
(90, 23, 6, DATE_SUB(NOW(), INTERVAL 39836 MINUTE), DATE_SUB(NOW(), INTERVAL 39720 MINUTE)),
(91, 44, 3, DATE_SUB(NOW(), INTERVAL 10968 MINUTE), DATE_SUB(NOW(), INTERVAL 10860 MINUTE)),
(92, 43, 17, DATE_SUB(NOW(), INTERVAL 18486 MINUTE), DATE_SUB(NOW(), INTERVAL 18420 MINUTE)),
(93, 43, 28, DATE_SUB(NOW(), INTERVAL 35064 MINUTE), DATE_SUB(NOW(), INTERVAL 35040 MINUTE)),
(94, 29, 10, DATE_SUB(NOW(), INTERVAL 35156 MINUTE), DATE_SUB(NOW(), INTERVAL 35040 MINUTE)),
(95, 32, 38, DATE_SUB(NOW(), INTERVAL 35225 MINUTE), DATE_SUB(NOW(), INTERVAL 35160 MINUTE)),
(96, 42, 3, DATE_SUB(NOW(), INTERVAL 23945 MINUTE), DATE_SUB(NOW(), INTERVAL 23820 MINUTE)),
(97, 20, 23, DATE_SUB(NOW(), INTERVAL 19841 MINUTE), DATE_SUB(NOW(), INTERVAL 19800 MINUTE)),
(98, 36, 23, DATE_SUB(NOW(), INTERVAL 35489 MINUTE), DATE_SUB(NOW(), INTERVAL 35400 MINUTE)),
(99, 13, 16, DATE_SUB(NOW(), INTERVAL 18593 MINUTE), DATE_SUB(NOW(), INTERVAL 18480 MINUTE)),
(100, 19, 27, DATE_SUB(NOW(), INTERVAL 10784 MINUTE), DATE_SUB(NOW(), INTERVAL 10680 MINUTE)),
(101, 23, 27, DATE_SUB(NOW(), INTERVAL 41573 MINUTE), DATE_SUB(NOW(), INTERVAL 41460 MINUTE)),
(102, 37, 18, DATE_SUB(NOW(), INTERVAL 18579 MINUTE), DATE_SUB(NOW(), INTERVAL 18480 MINUTE)),
(103, 37, 25, DATE_SUB(NOW(), INTERVAL 12458 MINUTE), DATE_SUB(NOW(), INTERVAL 12420 MINUTE)),
(104, 25, 30, DATE_SUB(NOW(), INTERVAL 26755 MINUTE), DATE_SUB(NOW(), INTERVAL 26640 MINUTE)),
(105, 32, 15, DATE_SUB(NOW(), INTERVAL 11194 MINUTE), DATE_SUB(NOW(), INTERVAL 11160 MINUTE)),
(106, 40, 22, DATE_SUB(NOW(), INTERVAL 22248 MINUTE), DATE_SUB(NOW(), INTERVAL 22140 MINUTE)),
(107, 3, 23, DATE_SUB(NOW(), INTERVAL 39901 MINUTE), DATE_SUB(NOW(), INTERVAL 39840 MINUTE)),
(108, 39, 22, DATE_SUB(NOW(), INTERVAL 10742 MINUTE), DATE_SUB(NOW(), INTERVAL 10620 MINUTE)),
(109, 40, 12, DATE_SUB(NOW(), INTERVAL 36734 MINUTE), DATE_SUB(NOW(), INTERVAL 36720 MINUTE)),
(110, 37, 39, DATE_SUB(NOW(), INTERVAL 29683 MINUTE), DATE_SUB(NOW(), INTERVAL 29580 MINUTE)),
(111, 18, 28, DATE_SUB(NOW(), INTERVAL 38424 MINUTE), DATE_SUB(NOW(), INTERVAL 38400 MINUTE)),
(112, 36, 37, DATE_SUB(NOW(), INTERVAL 19455 MINUTE), DATE_SUB(NOW(), INTERVAL 19440 MINUTE)),
(113, 13, 1, DATE_SUB(NOW(), INTERVAL 34398 MINUTE), DATE_SUB(NOW(), INTERVAL 34320 MINUTE)),
(114, 24, 24, DATE_SUB(NOW(), INTERVAL 29435 MINUTE), DATE_SUB(NOW(), INTERVAL 29340 MINUTE)),
(115, 22, 40, DATE_SUB(NOW(), INTERVAL 25678 MINUTE), DATE_SUB(NOW(), INTERVAL 25560 MINUTE)),
(116, 41, 20, DATE_SUB(NOW(), INTERVAL 33935 MINUTE), DATE_SUB(NOW(), INTERVAL 33840 MINUTE)),
(117, 42, 21, DATE_SUB(NOW(), INTERVAL 28547 MINUTE), DATE_SUB(NOW(), INTERVAL 28500 MINUTE)),
(118, 43, 9, DATE_SUB(NOW(), INTERVAL 19655 MINUTE), DATE_SUB(NOW(), INTERVAL 19560 MINUTE)),
(119, 35, 12, DATE_SUB(NOW(), INTERVAL 38508 MINUTE), DATE_SUB(NOW(), INTERVAL 38460 MINUTE)),
(120, 41, 36, DATE_SUB(NOW(), INTERVAL 10846 MINUTE), DATE_SUB(NOW(), INTERVAL 10800 MINUTE)),
(121, 27, 28, DATE_SUB(NOW(), INTERVAL 37113 MINUTE), DATE_SUB(NOW(), INTERVAL 37020 MINUTE)),
(122, 20, 30, DATE_SUB(NOW(), INTERVAL 31236 MINUTE), DATE_SUB(NOW(), INTERVAL 31140 MINUTE)),
(123, 28, 33, DATE_SUB(NOW(), INTERVAL 33005 MINUTE), DATE_SUB(NOW(), INTERVAL 32880 MINUTE)),
(124, 17, 6, DATE_SUB(NOW(), INTERVAL 24094 MINUTE), DATE_SUB(NOW(), INTERVAL 24000 MINUTE)),
(125, 23, 6, DATE_SUB(NOW(), INTERVAL 21289 MINUTE), DATE_SUB(NOW(), INTERVAL 21240 MINUTE)),
(126, 31, 13, DATE_SUB(NOW(), INTERVAL 16335 MINUTE), DATE_SUB(NOW(), INTERVAL 16320 MINUTE)),
(127, 36, 31, DATE_SUB(NOW(), INTERVAL 38659 MINUTE), DATE_SUB(NOW(), INTERVAL 38640 MINUTE)),
(128, 18, 27, DATE_SUB(NOW(), INTERVAL 39934 MINUTE), DATE_SUB(NOW(), INTERVAL 39900 MINUTE)),
(129, 36, 32, DATE_SUB(NOW(), INTERVAL 28048 MINUTE), DATE_SUB(NOW(), INTERVAL 28020 MINUTE)),
(130, 11, 7, DATE_SUB(NOW(), INTERVAL 29492 MINUTE), DATE_SUB(NOW(), INTERVAL 29460 MINUTE)),
(131, 34, 30, DATE_SUB(NOW(), INTERVAL 12521 MINUTE), DATE_SUB(NOW(), INTERVAL 12480 MINUTE)),
(132, 41, 30, DATE_SUB(NOW(), INTERVAL 17109 MINUTE), DATE_SUB(NOW(), INTERVAL 17040 MINUTE)),
(133, 37, 36, DATE_SUB(NOW(), INTERVAL 38326 MINUTE), DATE_SUB(NOW(), INTERVAL 38220 MINUTE)),
(134, 15, 40, DATE_SUB(NOW(), INTERVAL 34076 MINUTE), DATE_SUB(NOW(), INTERVAL 33960 MINUTE)),
(135, 42, 29, DATE_SUB(NOW(), INTERVAL 18540 MINUTE), DATE_SUB(NOW(), INTERVAL 18420 MINUTE)),
(136, 23, 29, DATE_SUB(NOW(), INTERVAL 22841 MINUTE), DATE_SUB(NOW(), INTERVAL 22800 MINUTE)),
(137, 44, 34, DATE_SUB(NOW(), INTERVAL 32800 MINUTE), DATE_SUB(NOW(), INTERVAL 32760 MINUTE)),
(138, 44, 29, DATE_SUB(NOW(), INTERVAL 14146 MINUTE), DATE_SUB(NOW(), INTERVAL 14100 MINUTE)),
(139, 34, 18, DATE_SUB(NOW(), INTERVAL 25384 MINUTE), DATE_SUB(NOW(), INTERVAL 25260 MINUTE)),
(140, 40, 6, DATE_SUB(NOW(), INTERVAL 16479 MINUTE), DATE_SUB(NOW(), INTERVAL 16440 MINUTE)),
(141, 36, 10, DATE_SUB(NOW(), INTERVAL 42438 MINUTE), DATE_SUB(NOW(), INTERVAL 42420 MINUTE)),
(142, 44, 27, DATE_SUB(NOW(), INTERVAL 25509 MINUTE), DATE_SUB(NOW(), INTERVAL 25440 MINUTE)),
(143, 44, 4, DATE_SUB(NOW(), INTERVAL 19619 MINUTE), DATE_SUB(NOW(), INTERVAL 19560 MINUTE)),
(144, 50, 2, DATE_SUB(NOW(), INTERVAL 36911 MINUTE), DATE_SUB(NOW(), INTERVAL 36840 MINUTE)),
(145, 11, 23, DATE_SUB(NOW(), INTERVAL 24299 MINUTE), DATE_SUB(NOW(), INTERVAL 24240 MINUTE)),
(146, 3, 35, DATE_SUB(NOW(), INTERVAL 35847 MINUTE), DATE_SUB(NOW(), INTERVAL 35760 MINUTE)),
(147, 30, 32, DATE_SUB(NOW(), INTERVAL 20945 MINUTE), DATE_SUB(NOW(), INTERVAL 20880 MINUTE)),
(148, 26, 2, DATE_SUB(NOW(), INTERVAL 28235 MINUTE), DATE_SUB(NOW(), INTERVAL 28140 MINUTE)),
(149, 41, 11, DATE_SUB(NOW(), INTERVAL 30929 MINUTE), DATE_SUB(NOW(), INTERVAL 30840 MINUTE)),
(150, 38, 2, DATE_SUB(NOW(), INTERVAL 28462 MINUTE), DATE_SUB(NOW(), INTERVAL 28380 MINUTE)),
(151, 16, 6, DATE_SUB(NOW(), INTERVAL 39747 MINUTE), DATE_SUB(NOW(), INTERVAL 39720 MINUTE)),
(152, 20, 12, DATE_SUB(NOW(), INTERVAL 49743 MINUTE), DATE_SUB(NOW(), INTERVAL 49680 MINUTE)),
(153, 21, 14, DATE_SUB(NOW(), INTERVAL 87238 MINUTE), DATE_SUB(NOW(), INTERVAL 87180 MINUTE)),
(154, 35, 18, DATE_SUB(NOW(), INTERVAL 114647 MINUTE), DATE_SUB(NOW(), INTERVAL 114600 MINUTE)),
(155, 30, 31, DATE_SUB(NOW(), INTERVAL 47304 MINUTE), DATE_SUB(NOW(), INTERVAL 47220 MINUTE)),
(156, 23, 23, DATE_SUB(NOW(), INTERVAL 65903 MINUTE), DATE_SUB(NOW(), INTERVAL 65880 MINUTE)),
(157, 20, 2, DATE_SUB(NOW(), INTERVAL 67022 MINUTE), DATE_SUB(NOW(), INTERVAL 66900 MINUTE)),
(158, 15, 40, DATE_SUB(NOW(), INTERVAL 58291 MINUTE), DATE_SUB(NOW(), INTERVAL 58260 MINUTE)),
(159, 23, 8, DATE_SUB(NOW(), INTERVAL 97214 MINUTE), DATE_SUB(NOW(), INTERVAL 97140 MINUTE)),
(160, 39, 24, DATE_SUB(NOW(), INTERVAL 60152 MINUTE), DATE_SUB(NOW(), INTERVAL 60060 MINUTE)),
(161, 39, 11, DATE_SUB(NOW(), INTERVAL 72629 MINUTE), DATE_SUB(NOW(), INTERVAL 72540 MINUTE)),
(162, 16, 20, DATE_SUB(NOW(), INTERVAL 97691 MINUTE), DATE_SUB(NOW(), INTERVAL 97560 MINUTE)),
(163, 34, 26, DATE_SUB(NOW(), INTERVAL 110124 MINUTE), DATE_SUB(NOW(), INTERVAL 110100 MINUTE)),
(164, 52, 16, DATE_SUB(NOW(), INTERVAL 54533 MINUTE), DATE_SUB(NOW(), INTERVAL 54420 MINUTE)),
(165, 15, 39, DATE_SUB(NOW(), INTERVAL 118736 MINUTE), DATE_SUB(NOW(), INTERVAL 118620 MINUTE)),
(166, 45, 3, DATE_SUB(NOW(), INTERVAL 77349 MINUTE), DATE_SUB(NOW(), INTERVAL 77280 MINUTE)),
(167, 32, 5, DATE_SUB(NOW(), INTERVAL 91858 MINUTE), DATE_SUB(NOW(), INTERVAL 91800 MINUTE)),
(168, 13, 27, DATE_SUB(NOW(), INTERVAL 120448 MINUTE), DATE_SUB(NOW(), INTERVAL 120420 MINUTE)),
(169, 12, 24, DATE_SUB(NOW(), INTERVAL 103245 MINUTE), DATE_SUB(NOW(), INTERVAL 103140 MINUTE)),
(170, 13, 28, DATE_SUB(NOW(), INTERVAL 61701 MINUTE), DATE_SUB(NOW(), INTERVAL 61620 MINUTE)),
(171, 43, 40, DATE_SUB(NOW(), INTERVAL 119154 MINUTE), DATE_SUB(NOW(), INTERVAL 119040 MINUTE)),
(172, 25, 30, DATE_SUB(NOW(), INTERVAL 84750 MINUTE), DATE_SUB(NOW(), INTERVAL 84660 MINUTE)),
(173, 42, 21, DATE_SUB(NOW(), INTERVAL 123181 MINUTE), DATE_SUB(NOW(), INTERVAL 123060 MINUTE)),
(174, 32, 18, DATE_SUB(NOW(), INTERVAL 85731 MINUTE), DATE_SUB(NOW(), INTERVAL 85620 MINUTE)),
(175, 20, 37, DATE_SUB(NOW(), INTERVAL 101943 MINUTE), DATE_SUB(NOW(), INTERVAL 101880 MINUTE)),
(176, 24, 2, DATE_SUB(NOW(), INTERVAL 90098 MINUTE), DATE_SUB(NOW(), INTERVAL 90060 MINUTE)),
(177, 26, 14, DATE_SUB(NOW(), INTERVAL 77568 MINUTE), DATE_SUB(NOW(), INTERVAL 77520 MINUTE)),
(178, 25, 18, DATE_SUB(NOW(), INTERVAL 100627 MINUTE), DATE_SUB(NOW(), INTERVAL 100500 MINUTE)),
(179, 44, 36, DATE_SUB(NOW(), INTERVAL 45736 MINUTE), DATE_SUB(NOW(), INTERVAL 45600 MINUTE)),
(180, 22, 6, DATE_SUB(NOW(), INTERVAL 67447 MINUTE), DATE_SUB(NOW(), INTERVAL 67380 MINUTE)),
(181, 27, 36, DATE_SUB(NOW(), INTERVAL 114523 MINUTE), DATE_SUB(NOW(), INTERVAL 114420 MINUTE)),
(182, 23, 32, DATE_SUB(NOW(), INTERVAL 86177 MINUTE), DATE_SUB(NOW(), INTERVAL 86160 MINUTE)),
(183, 33, 19, DATE_SUB(NOW(), INTERVAL 65743 MINUTE), DATE_SUB(NOW(), INTERVAL 65640 MINUTE)),
(184, 36, 20, DATE_SUB(NOW(), INTERVAL 106202 MINUTE), DATE_SUB(NOW(), INTERVAL 106140 MINUTE)),
(185, 23, 36, DATE_SUB(NOW(), INTERVAL 93009 MINUTE), DATE_SUB(NOW(), INTERVAL 92940 MINUTE)),
(186, 42, 22, DATE_SUB(NOW(), INTERVAL 77533 MINUTE), DATE_SUB(NOW(), INTERVAL 77460 MINUTE)),
(187, 43, 20, DATE_SUB(NOW(), INTERVAL 68370 MINUTE), DATE_SUB(NOW(), INTERVAL 68340 MINUTE)),
(188, 23, 21, DATE_SUB(NOW(), INTERVAL 55943 MINUTE), DATE_SUB(NOW(), INTERVAL 55860 MINUTE)),
(189, 21, 13, DATE_SUB(NOW(), INTERVAL 64576 MINUTE), DATE_SUB(NOW(), INTERVAL 64500 MINUTE)),
(190, 44, 38, DATE_SUB(NOW(), INTERVAL 114811 MINUTE), DATE_SUB(NOW(), INTERVAL 114720 MINUTE)),
(191, 10, 7, DATE_SUB(NOW(), INTERVAL 121672 MINUTE), DATE_SUB(NOW(), INTERVAL 121620 MINUTE)),
(192, 32, 24, DATE_SUB(NOW(), INTERVAL 61216 MINUTE), DATE_SUB(NOW(), INTERVAL 61200 MINUTE)),
(193, 38, 9, DATE_SUB(NOW(), INTERVAL 69739 MINUTE), DATE_SUB(NOW(), INTERVAL 69600 MINUTE)),
(194, 23, 36, DATE_SUB(NOW(), INTERVAL 71835 MINUTE), DATE_SUB(NOW(), INTERVAL 71700 MINUTE)),
(195, 42, 32, DATE_SUB(NOW(), INTERVAL 53848 MINUTE), DATE_SUB(NOW(), INTERVAL 53760 MINUTE)),
(196, 10, 31, DATE_SUB(NOW(), INTERVAL 88798 MINUTE), DATE_SUB(NOW(), INTERVAL 88740 MINUTE)),
(197, 21, 4, DATE_SUB(NOW(), INTERVAL 68609 MINUTE), DATE_SUB(NOW(), INTERVAL 68580 MINUTE)),
(198, 26, 26, DATE_SUB(NOW(), INTERVAL 89908 MINUTE), DATE_SUB(NOW(), INTERVAL 89820 MINUTE)),
(199, 23, 10, DATE_SUB(NOW(), INTERVAL 58887 MINUTE), DATE_SUB(NOW(), INTERVAL 58800 MINUTE)),
(200, 15, 6, DATE_SUB(NOW(), INTERVAL 66866 MINUTE), DATE_SUB(NOW(), INTERVAL 66780 MINUTE)),
(201, 44, 39, DATE_SUB(NOW(), INTERVAL 100654 MINUTE), DATE_SUB(NOW(), INTERVAL 100560 MINUTE)),
(202, 31, 34, DATE_SUB(NOW(), INTERVAL 80231 MINUTE), DATE_SUB(NOW(), INTERVAL 80100 MINUTE)),
(203, 15, 20, DATE_SUB(NOW(), INTERVAL 98814 MINUTE), DATE_SUB(NOW(), INTERVAL 98760 MINUTE)),
(204, 46, 40, DATE_SUB(NOW(), INTERVAL 50117 MINUTE), DATE_SUB(NOW(), INTERVAL 49980 MINUTE)),
(205, 35, 14, DATE_SUB(NOW(), INTERVAL 102948 MINUTE), DATE_SUB(NOW(), INTERVAL 102900 MINUTE)),
(206, 30, 11, DATE_SUB(NOW(), INTERVAL 66925 MINUTE), DATE_SUB(NOW(), INTERVAL 66840 MINUTE)),
(207, 29, 11, DATE_SUB(NOW(), INTERVAL 45552 MINUTE), DATE_SUB(NOW(), INTERVAL 45480 MINUTE)),
(208, 4, 31, DATE_SUB(NOW(), INTERVAL 71084 MINUTE), DATE_SUB(NOW(), INTERVAL 71040 MINUTE)),
(209, 11, 19, DATE_SUB(NOW(), INTERVAL 108924 MINUTE), DATE_SUB(NOW(), INTERVAL 108900 MINUTE)),
(210, 33, 17, DATE_SUB(NOW(), INTERVAL 117935 MINUTE), DATE_SUB(NOW(), INTERVAL 117840 MINUTE)),
(211, 51, 13, DATE_SUB(NOW(), INTERVAL 84144 MINUTE), DATE_SUB(NOW(), INTERVAL 84060 MINUTE));

-- ----------------------------------------------------------------------------
-- Data: REPAIR (48 Maintenance & Repair Logs: 8 Ongoing + 40 Completed)
-- ----------------------------------------------------------------------------
INSERT INTO `REPAIR` (`RepairID`, `UserID`, `BikeID`, `Description`, `DateReported`, `DateFixed`, `RepairCost`) VALUES
(1, 7, 68, 'Throttle sensor intermittently cutting off motor power; technician replacing harness', DATE_SUB(NOW(), INTERVAL 43 HOUR), NULL, NULL),
(2, 7, 69, 'Front hydraulic disc brake caliper leaking mineral oil; seals being overhauled', DATE_SUB(NOW(), INTERVAL 19 HOUR), NULL, NULL),
(3, 7, 70, 'BMS protection circuit tripped after voltage spike during storm charging', DATE_SUB(NOW(), INTERVAL 6 HOUR), NULL, NULL),
(4, 2, 63, 'Rear wheel rim bent from pothole near sports complex; awaiting spoke truing', DATE_SUB(NOW(), INTERVAL 12 HOUR), NULL, NULL),
(5, 8, 64, 'Puncture on rear puncture-resistant tire with sidewall tear', DATE_SUB(NOW(), INTERVAL 40 HOUR), NULL, NULL),
(6, 8, 65, 'Left brake lever snapped off completely from accidental drop', DATE_SUB(NOW(), INTERVAL 30 HOUR), NULL, NULL),
(7, 2, 66, 'LCD handlebar display panel cracked and showing error code E-04', DATE_SUB(NOW(), INTERVAL 31 HOUR), NULL, NULL),
(8, 8, 67, 'Drive chain snapped under heavy pedaling uphill to satellite hostel', DATE_SUB(NOW(), INTERVAL 46 HOUR), NULL, NULL),
(9, 9, 18, 'Installed new kickstand bracket and anti-rust bolts', DATE_SUB(NOW(), INTERVAL 14 HOUR), DATE_SUB(NOW(), INTERVAL 9 HOUR), 18.50),
(10, 9, 6, 'Torqued headset bearings and stem clamp bolts to manufacturer spec', DATE_SUB(NOW(), INTERVAL 6 HOUR), DATE_SUB(NOW(), INTERVAL 1 HOUR), 15.00),
(11, 8, 39, 'Handlebar ergonomic rubber grips replaced due to wear and tear', DATE_SUB(NOW(), INTERVAL 3 HOUR), DATE_SUB(NOW(), INTERVAL 1 HOUR), 16.00),
(12, 7, 37, 'Replaced blown 30A fuse in main power distribution harness', DATE_SUB(NOW(), INTERVAL 9 HOUR), DATE_SUB(NOW(), INTERVAL 1 HOUR), 12.00),
(13, 8, 37, 'Replaced worn front brake pads and readjusted cable tension', DATE_SUB(NOW(), INTERVAL 84 HOUR), DATE_SUB(NOW(), INTERVAL 64 HOUR), 25.00),
(14, 9, 18, 'Replaced worn kickstand spring and torqued mounting hardware', DATE_SUB(NOW(), INTERVAL 159 HOUR), DATE_SUB(NOW(), INTERVAL 135 HOUR), 8.00),
(15, 9, 6, 'Replaced cracked rear mudguard / fender to prevent splashing', DATE_SUB(NOW(), INTERVAL 101 HOUR), DATE_SUB(NOW(), INTERVAL 87 HOUR), 26.00),
(16, 8, 7, 'Replaced worn kickstand spring and torqued mounting hardware', DATE_SUB(NOW(), INTERVAL 106 HOUR), DATE_SUB(NOW(), INTERVAL 87 HOUR), 8.00),
(17, 8, 26, 'Replaced frayed rear shifter cable and outer housing', DATE_SUB(NOW(), INTERVAL 46 HOUR), DATE_SUB(NOW(), INTERVAL 40 HOUR), 16.50),
(18, 8, 17, 'Adjusted rear derailleur indexing to eliminate ghost shifting', DATE_SUB(NOW(), INTERVAL 59 HOUR), DATE_SUB(NOW(), INTERVAL 39 HOUR), 14.00),
(19, 2, 35, 'Trued warped front wheel rotor and realigned mechanical brake caliper', DATE_SUB(NOW(), INTERVAL 115 HOUR), DATE_SUB(NOW(), INTERVAL 105 HOUR), 22.00),
(20, 8, 40, 'Replaced cracked rear mudguard / fender to prevent splashing', DATE_SUB(NOW(), INTERVAL 165 HOUR), DATE_SUB(NOW(), INTERVAL 160 HOUR), 26.00),
(21, 7, 18, 'Replaced frayed rear shifter cable and outer housing', DATE_SUB(NOW(), INTERVAL 309 HOUR), DATE_SUB(NOW(), INTERVAL 277 HOUR), 16.50),
(22, 9, 8, 'Puncture repair and new heavy-duty inner tube installation', DATE_SUB(NOW(), INTERVAL 685 HOUR), DATE_SUB(NOW(), INTERVAL 666 HOUR), 15.00),
(23, 7, 20, 'Replaced frayed rear shifter cable and outer housing', DATE_SUB(NOW(), INTERVAL 215 HOUR), DATE_SUB(NOW(), INTERVAL 185 HOUR), 16.50),
(24, 2, 15, 'Replaced stripped pedal set with aluminium anti-slip platform pedals', DATE_SUB(NOW(), INTERVAL 527 HOUR), DATE_SUB(NOW(), INTERVAL 514 HOUR), 28.50),
(25, 9, 19, 'Installed new kickstand bracket and anti-rust bolts', DATE_SUB(NOW(), INTERVAL 739 HOUR), DATE_SUB(NOW(), INTERVAL 709 HOUR), 18.50),
(26, 9, 31, 'Rear tire replaced with CST anti-puncture e-bike tire', DATE_SUB(NOW(), INTERVAL 534 HOUR), DATE_SUB(NOW(), INTERVAL 521 HOUR), 45.00),
(27, 9, 13, 'Torqued headset bearings and stem clamp bolts to manufacturer spec', DATE_SUB(NOW(), INTERVAL 571 HOUR), DATE_SUB(NOW(), INTERVAL 563 HOUR), 15.00),
(28, 8, 27, 'Adjusted rear derailleur indexing to eliminate ghost shifting', DATE_SUB(NOW(), INTERVAL 569 HOUR), DATE_SUB(NOW(), INTERVAL 565 HOUR), 14.00),
(29, 8, 20, 'Replaced blown 30A fuse in main power distribution harness', DATE_SUB(NOW(), INTERVAL 629 HOUR), DATE_SUB(NOW(), INTERVAL 616 HOUR), 12.00),
(30, 9, 35, 'Replaced cracked rear mudguard / fender to prevent splashing', DATE_SUB(NOW(), INTERVAL 474 HOUR), DATE_SUB(NOW(), INTERVAL 446 HOUR), 26.00),
(31, 9, 21, 'Battery charging dock port pin straightened and contact cleaned', DATE_SUB(NOW(), INTERVAL 736 HOUR), DATE_SUB(NOW(), INTERVAL 708 HOUR), 18.00),
(32, 7, 27, 'Replaced worn front brake pads and readjusted cable tension', DATE_SUB(NOW(), INTERVAL 452 HOUR), DATE_SUB(NOW(), INTERVAL 424 HOUR), 25.00),
(33, 9, 10, 'Replaced cracked rear mudguard / fender to prevent splashing', DATE_SUB(NOW(), INTERVAL 841 HOUR), DATE_SUB(NOW(), INTERVAL 803 HOUR), 26.00),
(34, 8, 7, 'Trued warped front wheel rotor and realigned mechanical brake caliper', DATE_SUB(NOW(), INTERVAL 940 HOUR), DATE_SUB(NOW(), INTERVAL 905 HOUR), 22.00),
(35, 2, 10, 'Replaced faulty battery lock cylinder and key assembly', DATE_SUB(NOW(), INTERVAL 1749 HOUR), DATE_SUB(NOW(), INTERVAL 1739 HOUR), 55.00),
(36, 9, 17, 'Adjusted rear derailleur indexing to eliminate ghost shifting', DATE_SUB(NOW(), INTERVAL 1742 HOUR), DATE_SUB(NOW(), INTERVAL 1695 HOUR), 14.00),
(37, 2, 22, 'Replaced frayed rear shifter cable and outer housing', DATE_SUB(NOW(), INTERVAL 1380 HOUR), DATE_SUB(NOW(), INTERVAL 1334 HOUR), 16.50),
(38, 9, 35, 'Replaced worn front brake pads and readjusted cable tension', DATE_SUB(NOW(), INTERVAL 1711 HOUR), DATE_SUB(NOW(), INTERVAL 1690 HOUR), 25.00),
(39, 8, 15, 'Chain cleaned, ultrasonic degreased, realigned and lubricated', DATE_SUB(NOW(), INTERVAL 1448 HOUR), DATE_SUB(NOW(), INTERVAL 1402 HOUR), 12.00),
(40, 2, 29, 'Replaced worn kickstand spring and torqued mounting hardware', DATE_SUB(NOW(), INTERVAL 1820 HOUR), DATE_SUB(NOW(), INTERVAL 1813 HOUR), 8.00),
(41, 2, 21, 'Replaced worn front brake pads and readjusted cable tension', DATE_SUB(NOW(), INTERVAL 1219 HOUR), DATE_SUB(NOW(), INTERVAL 1190 HOUR), 25.00),
(42, 9, 10, 'Rear tire replaced with CST anti-puncture e-bike tire', DATE_SUB(NOW(), INTERVAL 1593 HOUR), DATE_SUB(NOW(), INTERVAL 1551 HOUR), 45.00),
(43, 7, 11, 'Replaced worn kickstand spring and torqued mounting hardware', DATE_SUB(NOW(), INTERVAL 912 HOUR), DATE_SUB(NOW(), INTERVAL 882 HOUR), 8.00),
(44, 7, 32, 'Replaced blown 30A fuse in main power distribution harness', DATE_SUB(NOW(), INTERVAL 1007 HOUR), DATE_SUB(NOW(), INTERVAL 972 HOUR), 12.00),
(45, 8, 30, 'Handlebar ergonomic rubber grips replaced due to wear and tear', DATE_SUB(NOW(), INTERVAL 1796 HOUR), DATE_SUB(NOW(), INTERVAL 1761 HOUR), 16.00),
(46, 8, 35, 'Replaced worn kickstand spring and torqued mounting hardware', DATE_SUB(NOW(), INTERVAL 884 HOUR), DATE_SUB(NOW(), INTERVAL 856 HOUR), 8.00),
(47, 8, 28, 'Handlebar ergonomic rubber grips replaced due to wear and tear', DATE_SUB(NOW(), INTERVAL 1471 HOUR), DATE_SUB(NOW(), INTERVAL 1453 HOUR), 16.00),
(48, 9, 31, 'Replaced stripped pedal set with aluminium anti-slip platform pedals', DATE_SUB(NOW(), INTERVAL 1161 HOUR), DATE_SUB(NOW(), INTERVAL 1119 HOUR), 28.50);

-- ============================================================================
-- End of Schema & Seed Data Script
-- ============================================================================
