/*M!999999\- enable the sandbox mode */ 
-- MariaDB dump 10.20-13.1.2-MariaDB, for Linux (x86_64)
--
-- Host: localhost    Database: campus_ebike_db
-- ------------------------------------------------------
-- Server version	13.1.2-MariaDB

SET @OLD_CHARACTER_SET_CLIENT=@@CHARACTER_SET_CLIENT;
SET @OLD_CHARACTER_SET_RESULTS=@@CHARACTER_SET_RESULTS;
SET @OLD_COLLATION_CONNECTION=@@COLLATION_CONNECTION;
SET NAMES utf8mb4;
SET @OLD_TIME_ZONE=@@TIME_ZONE;
SET TIME_ZONE='+00:00';
SET @OLD_UNIQUE_CHECKS=@@UNIQUE_CHECKS, UNIQUE_CHECKS=0;
SET @OLD_FOREIGN_KEY_CHECKS=@@FOREIGN_KEY_CHECKS, FOREIGN_KEY_CHECKS=0;
SET @OLD_SQL_MODE=@@SQL_MODE, SQL_MODE='NO_AUTO_VALUE_ON_ZERO';
/*M!100616 SET @OLD_NOTE_VERBOSITY=@@NOTE_VERBOSITY, NOTE_VERBOSITY=0 */;

--
-- Current Database: `campus_ebike_db`
--

CREATE DATABASE IF NOT EXISTS `campus_ebike_db` DEFAULT CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;

USE `campus_ebike_db`;

--
-- Table structure for table `BIKE`
--

DROP TABLE IF EXISTS `BIKE`;
SET @saved_cs_client     = @@character_set_client;
SET character_set_client = utf8mb4;
CREATE TABLE `BIKE` (
  `BikeID` int(11) NOT NULL AUTO_INCREMENT,
  `ModelID` int(11) NOT NULL,
  `LocationID` int(11) NOT NULL,
  `State` enum('A','I','L','C','D','R','S','X') NOT NULL DEFAULT 'A' COMMENT 'A=Available, I=In Use, L=Low Battery, C=Charging, D=Damaged, R=Under Repair, S=Stolen, X=Disposed',
  `DeletionReason` varchar(255) DEFAULT NULL,
  `DeletionDate` datetime DEFAULT NULL,
  PRIMARY KEY (`BikeID`),
  KEY `fk_bike_model` (`ModelID`),
  KEY `fk_bike_location` (`LocationID`),
  CONSTRAINT `fk_bike_location` FOREIGN KEY (`LocationID`) REFERENCES `LOCATION` (`LocationID`),
  CONSTRAINT `fk_bike_model` FOREIGN KEY (`ModelID`) REFERENCES `MODEL` (`ModelID`)
) ENGINE=InnoDB AUTO_INCREMENT=25 DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
SET character_set_client = @saved_cs_client;

--
-- Dumping data for table `BIKE`
--

SET @OLD_AUTOCOMMIT=@@AUTOCOMMIT, @@AUTOCOMMIT=0;
LOCK TABLES `BIKE` WRITE;
ALTER TABLE `BIKE` DISABLE KEYS;
INSERT INTO `BIKE` VALUES
(1,1,1,'A',NULL,NULL),
(2,1,2,'A',NULL,NULL),
(3,2,3,'A',NULL,NULL),
(4,2,4,'A',NULL,NULL),
(5,3,5,'A',NULL,NULL),
(6,3,6,'A',NULL,NULL),
(7,4,1,'A',NULL,NULL),
(8,4,2,'A',NULL,NULL),
(9,5,3,'A',NULL,NULL),
(10,5,4,'A',NULL,NULL),
(11,6,5,'A',NULL,NULL),
(12,6,6,'A',NULL,NULL),
(13,1,1,'I',NULL,NULL),
(14,2,2,'I',NULL,NULL),
(15,3,3,'I',NULL,NULL),
(16,4,1,'L',NULL,NULL),
(17,5,2,'L',NULL,NULL),
(18,6,1,'C',NULL,NULL),
(19,1,2,'C',NULL,NULL),
(20,2,3,'D',NULL,NULL),
(21,3,5,'D',NULL,NULL),
(22,4,1,'R',NULL,NULL),
(23,5,4,'S',NULL,'2026-12-20 18:00:00'),
(24,6,6,'X','Frame cracked beyond economical repair','2026-11-18 15:30:00');
ALTER TABLE `BIKE` ENABLE KEYS;
UNLOCK TABLES;
COMMIT;
SET AUTOCOMMIT=@OLD_AUTOCOMMIT;

--
-- Table structure for table `DISCOUNT_HISTORY`
--

DROP TABLE IF EXISTS `DISCOUNT_HISTORY`;
SET @saved_cs_client     = @@character_set_client;
SET character_set_client = utf8mb4;
CREATE TABLE `DISCOUNT_HISTORY` (
  `DiscountID` int(11) NOT NULL AUTO_INCREMENT,
  `DiscountPercent` decimal(5,2) NOT NULL DEFAULT 40.00,
  `StartDate` datetime NOT NULL DEFAULT current_timestamp(),
  `EndDate` datetime DEFAULT NULL COMMENT 'NULL means currently active discount',
  PRIMARY KEY (`DiscountID`),
  KEY `index_discount_active` (`EndDate`),
  KEY `index_discount_start` (`StartDate`,`DiscountID`)
) ENGINE=InnoDB AUTO_INCREMENT=3 DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
SET character_set_client = @saved_cs_client;

--
-- Dumping data for table `DISCOUNT_HISTORY`
--

SET @OLD_AUTOCOMMIT=@@AUTOCOMMIT, @@AUTOCOMMIT=0;
LOCK TABLES `DISCOUNT_HISTORY` WRITE;
ALTER TABLE `DISCOUNT_HISTORY` DISABLE KEYS;
INSERT INTO `DISCOUNT_HISTORY` VALUES
(1,30.00,'2026-08-01 00:00:00','2026-10-31 23:59:59'),
(2,40.00,'2026-11-01 00:00:00',NULL);
ALTER TABLE `DISCOUNT_HISTORY` ENABLE KEYS;
UNLOCK TABLES;
COMMIT;
SET AUTOCOMMIT=@OLD_AUTOCOMMIT;

--
-- Table structure for table `LOCATION`
--

DROP TABLE IF EXISTS `LOCATION`;
SET @saved_cs_client     = @@character_set_client;
SET character_set_client = utf8mb4;
CREATE TABLE `LOCATION` (
  `LocationID` int(11) NOT NULL AUTO_INCREMENT,
  `LocationName` varchar(50) NOT NULL,
  `Capacity` int(11) NOT NULL DEFAULT 20,
  PRIMARY KEY (`LocationID`),
  UNIQUE KEY `LocationName` (`LocationName`)
) ENGINE=InnoDB AUTO_INCREMENT=7 DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
SET character_set_client = @saved_cs_client;

--
-- Dumping data for table `LOCATION`
--

SET @OLD_AUTOCOMMIT=@@AUTOCOMMIT, @@AUTOCOMMIT=0;
LOCK TABLES `LOCATION` WRITE;
ALTER TABLE `LOCATION` DISABLE KEYS;
INSERT INTO `LOCATION` VALUES
(1,'FTMK',12),
(2,'Library',10),
(3,'Hostel Lestari',10),
(4,'Hostel Kasturi',10),
(5,'Student Center',10),
(6,'Main Gate',8);
ALTER TABLE `LOCATION` ENABLE KEYS;
UNLOCK TABLES;
COMMIT;
SET AUTOCOMMIT=@OLD_AUTOCOMMIT;

--
-- Table structure for table `MODEL`
--

DROP TABLE IF EXISTS `MODEL`;
SET @saved_cs_client     = @@character_set_client;
SET character_set_client = utf8mb4;
CREATE TABLE `MODEL` (
  `ModelID` int(11) NOT NULL AUTO_INCREMENT,
  `ModelName` varchar(50) NOT NULL,
  PRIMARY KEY (`ModelID`),
  UNIQUE KEY `ModelName` (`ModelName`)
) ENGINE=InnoDB AUTO_INCREMENT=7 DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
SET character_set_client = @saved_cs_client;

--
-- Dumping data for table `MODEL`
--

SET @OLD_AUTOCOMMIT=@@AUTOCOMMIT, @@AUTOCOMMIT=0;
LOCK TABLES `MODEL` WRITE;
ALTER TABLE `MODEL` DISABLE KEYS;
INSERT INTO `MODEL` VALUES
(6,'Brompton Electric'),
(5,'Cannondale Tesoro'),
(4,'Cube Touring Hybrid'),
(3,'Giant Explore E+'),
(2,'Specialized Vado'),
(1,'Trek Allant+ 7');
ALTER TABLE `MODEL` ENABLE KEYS;
UNLOCK TABLES;
COMMIT;
SET AUTOCOMMIT=@OLD_AUTOCOMMIT;

--
-- Table structure for table `RATE_HISTORY`
--

DROP TABLE IF EXISTS `RATE_HISTORY`;
SET @saved_cs_client     = @@character_set_client;
SET character_set_client = utf8mb4;
CREATE TABLE `RATE_HISTORY` (
  `RateID` int(11) NOT NULL AUTO_INCREMENT,
  `ModelID` int(11) NOT NULL,
  `HourlyRate` decimal(5,2) NOT NULL DEFAULT 5.00,
  `StartDate` datetime NOT NULL DEFAULT current_timestamp(),
  `EndDate` datetime DEFAULT NULL COMMENT 'NULL means currently active rate',
  PRIMARY KEY (`RateID`),
  KEY `fk_rate_model` (`ModelID`),
  CONSTRAINT `fk_rate_model` FOREIGN KEY (`ModelID`) REFERENCES `MODEL` (`ModelID`) ON DELETE CASCADE
) ENGINE=InnoDB AUTO_INCREMENT=8 DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
SET character_set_client = @saved_cs_client;

--
-- Dumping data for table `RATE_HISTORY`
--

SET @OLD_AUTOCOMMIT=@@AUTOCOMMIT, @@AUTOCOMMIT=0;
LOCK TABLES `RATE_HISTORY` WRITE;
ALTER TABLE `RATE_HISTORY` DISABLE KEYS;
INSERT INTO `RATE_HISTORY` VALUES
(1,1,5.00,'2026-08-01 00:00:00',NULL),
(2,2,3.50,'2026-08-01 00:00:00',NULL),
(3,3,3.50,'2026-08-01 00:00:00','2026-10-31 23:59:59'),
(4,3,4.00,'2026-11-01 00:00:00',NULL),
(5,4,5.50,'2026-08-01 00:00:00',NULL),
(6,5,3.20,'2026-08-01 00:00:00',NULL),
(7,6,4.20,'2026-08-01 00:00:00',NULL);
ALTER TABLE `RATE_HISTORY` ENABLE KEYS;
UNLOCK TABLES;
COMMIT;
SET AUTOCOMMIT=@OLD_AUTOCOMMIT;

--
-- Table structure for table `RENTAL`
--

DROP TABLE IF EXISTS `RENTAL`;
SET @saved_cs_client     = @@character_set_client;
SET character_set_client = utf8mb4;
CREATE TABLE `RENTAL` (
  `RentalID` int(11) NOT NULL AUTO_INCREMENT,
  `UserID` int(11) NOT NULL,
  `BikeID` int(11) NOT NULL,
  `DiscountID` int(11) DEFAULT NULL,
  `RateID` int(11) DEFAULT NULL,
  `StartTime` datetime NOT NULL DEFAULT current_timestamp(),
  `EndTime` datetime DEFAULT NULL,
  `IsStolen` tinyint(1) NOT NULL DEFAULT 0,
  PRIMARY KEY (`RentalID`),
  KEY `fk_rental_user` (`UserID`),
  KEY `fk_rental_bike` (`BikeID`),
  KEY `index_rental_discount` (`DiscountID`),
  KEY `index_rental_rate` (`RateID`),
  CONSTRAINT `fk_rental_bike` FOREIGN KEY (`BikeID`) REFERENCES `BIKE` (`BikeID`) ON DELETE CASCADE,
  CONSTRAINT `fk_rental_discount` FOREIGN KEY (`DiscountID`) REFERENCES `DISCOUNT_HISTORY` (`DiscountID`),
  CONSTRAINT `fk_rental_rate` FOREIGN KEY (`RateID`) REFERENCES `RATE_HISTORY` (`RateID`),
  CONSTRAINT `fk_rental_user` FOREIGN KEY (`UserID`) REFERENCES `USER` (`UserID`) ON DELETE CASCADE
) ENGINE=InnoDB AUTO_INCREMENT=89 DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
SET character_set_client = @saved_cs_client;

--
-- Dumping data for table `RENTAL`
--

SET @OLD_AUTOCOMMIT=@@AUTOCOMMIT, @@AUTOCOMMIT=0;
LOCK TABLES `RENTAL` WRITE;
ALTER TABLE `RENTAL` DISABLE KEYS;
INSERT INTO `RENTAL` VALUES
(1,17,23,2,6,'2026-12-19 10:00:00','2026-12-20 18:00:00',1),
(2,6,13,2,1,'2027-01-01 09:00:00',NULL,0),
(3,7,14,2,2,'2027-01-01 14:30:00',NULL,0),
(4,15,15,NULL,4,'2027-01-01 18:00:00',NULL,0),
(5,5,2,1,1,'2026-08-05 09:00:00','2026-08-05 11:30:00',0),
(6,8,1,1,1,'2026-08-09 14:00:00','2026-08-09 16:45:00',0),
(7,9,4,1,2,'2026-08-12 08:30:00','2026-08-12 10:30:00',0),
(8,10,3,1,2,'2026-08-16 15:00:00','2026-08-16 17:15:00',0),
(9,11,6,1,3,'2026-08-19 10:00:00','2026-08-19 12:30:00',0),
(10,12,7,1,5,'2026-08-23 13:00:00','2026-08-23 15:00:00',0),
(11,13,10,1,6,'2026-08-26 16:00:00','2026-08-26 18:10:00',0),
(12,14,11,NULL,7,'2026-08-29 09:15:00','2026-08-29 11:15:00',0),
(13,16,2,NULL,1,'2026-09-02 09:00:00','2026-09-02 11:45:00',0),
(14,5,1,1,1,'2026-09-05 14:00:00','2026-09-05 16:30:00',0),
(15,8,2,1,1,'2026-09-08 10:30:00','2026-09-08 13:00:00',0),
(16,9,3,1,2,'2026-09-11 08:45:00','2026-09-11 11:15:00',0),
(17,10,4,1,2,'2026-09-14 15:15:00','2026-09-14 17:45:00',0),
(18,11,5,1,3,'2026-09-17 09:30:00','2026-09-17 12:00:00',0),
(19,12,6,1,3,'2026-09-20 13:30:00','2026-09-20 15:45:00',0),
(20,13,7,1,5,'2026-09-23 16:00:00','2026-09-23 18:15:00',0),
(21,14,10,NULL,6,'2026-09-26 10:00:00','2026-09-26 12:00:00',0),
(22,16,11,NULL,7,'2026-09-29 14:00:00','2026-09-29 16:00:00',0),
(23,5,2,1,1,'2026-10-02 08:30:00','2026-10-02 11:30:00',0),
(24,8,1,1,1,'2026-10-05 13:00:00','2026-10-05 15:45:00',0),
(25,9,2,1,1,'2026-10-08 16:00:00','2026-10-08 18:30:00',0),
(26,10,3,1,2,'2026-10-10 09:00:00','2026-10-10 11:30:00',0),
(27,11,4,1,2,'2026-10-13 14:00:00','2026-10-13 16:30:00',0),
(28,12,3,1,2,'2026-10-16 10:15:00','2026-10-16 12:45:00',0),
(29,13,6,1,3,'2026-10-19 08:45:00','2026-10-19 11:15:00',0),
(30,14,5,NULL,3,'2026-10-21 15:00:00','2026-10-21 17:30:00',0),
(31,16,8,NULL,5,'2026-10-24 09:30:00','2026-10-24 12:00:00',0),
(32,5,7,1,5,'2026-10-26 14:15:00','2026-10-26 16:30:00',0),
(33,8,10,1,6,'2026-10-28 11:00:00','2026-10-28 13:15:00',0),
(34,9,11,1,7,'2026-10-30 16:30:00','2026-10-30 18:30:00',0),
(35,10,2,2,1,'2026-11-02 09:00:00','2026-11-02 12:00:00',0),
(36,11,1,2,1,'2026-11-04 14:00:00','2026-11-04 16:45:00',0),
(37,12,2,2,1,'2026-11-07 10:00:00','2026-11-07 13:00:00',0),
(38,13,1,2,1,'2026-11-10 15:00:00','2026-11-10 17:30:00',0),
(39,14,4,NULL,2,'2026-11-12 08:30:00','2026-11-12 11:00:00',0),
(40,16,3,NULL,2,'2026-11-15 13:30:00','2026-11-15 16:00:00',0),
(41,5,4,2,2,'2026-11-17 09:45:00','2026-11-17 12:15:00',0),
(42,8,5,2,4,'2026-11-19 14:00:00','2026-11-19 16:30:00',0),
(43,9,6,2,4,'2026-11-21 10:15:00','2026-11-21 12:45:00',0),
(44,10,7,2,5,'2026-11-23 15:30:00','2026-11-23 18:00:00',0),
(45,11,8,2,5,'2026-11-25 09:00:00','2026-11-25 11:30:00',0),
(46,12,9,2,6,'2026-11-27 13:00:00','2026-11-27 15:15:00',0),
(47,13,10,2,6,'2026-11-28 16:00:00','2026-11-28 18:00:00',0),
(48,14,11,NULL,7,'2026-11-29 10:30:00','2026-11-29 12:30:00',0),
(49,14,2,NULL,1,'2026-12-09 09:00:00','2026-12-09 12:00:00',0),
(50,16,3,NULL,2,'2026-12-09 14:00:00','2026-12-09 16:30:00',0),
(51,16,6,NULL,4,'2026-12-10 08:30:00','2026-12-10 11:30:00',0),
(52,5,7,2,5,'2026-12-10 15:00:00','2026-12-10 17:30:00',0),
(53,8,2,2,1,'2026-12-11 09:15:00','2026-12-11 12:15:00',0),
(54,14,1,NULL,1,'2026-12-12 13:30:00','2026-12-12 16:00:00',0),
(55,9,4,2,2,'2026-12-13 10:00:00','2026-12-13 12:45:00',0),
(56,10,5,2,4,'2026-12-15 08:45:00','2026-12-15 11:30:00',0),
(57,16,8,NULL,5,'2026-12-16 14:30:00','2026-12-16 17:00:00',0),
(58,11,9,2,6,'2026-12-17 16:00:00','2026-12-17 18:15:00',0),
(59,14,2,NULL,1,'2026-12-18 09:00:00','2026-12-18 12:00:00',0),
(60,12,3,2,2,'2026-12-19 14:00:00','2026-12-19 16:45:00',0),
(61,13,6,2,4,'2026-12-20 11:00:00','2026-12-20 13:30:00',0),
(62,16,7,NULL,5,'2026-12-21 15:00:00','2026-12-21 17:30:00',0),
(63,14,10,NULL,6,'2026-12-23 09:30:00','2026-12-23 12:00:00',0),
(64,16,11,NULL,7,'2026-12-24 13:45:00','2026-12-24 16:00:00',0),
(65,5,2,2,1,'2026-12-25 09:00:00','2026-12-25 12:00:00',0),
(66,14,1,NULL,1,'2026-12-26 14:00:00','2026-12-26 16:30:00',0),
(67,8,4,2,2,'2026-12-27 10:30:00','2026-12-27 13:00:00',0),
(68,16,5,NULL,4,'2026-12-29 08:30:00','2026-12-29 11:00:00',0),
(69,9,8,2,5,'2026-12-30 15:00:00','2026-12-30 17:30:00',0),
(70,10,9,2,6,'2026-12-31 11:00:00','2026-12-31 13:15:00',0),
(71,14,2,NULL,1,'2027-01-01 08:00:00','2027-01-01 11:00:00',0),
(72,11,3,2,2,'2027-01-01 15:00:00','2027-01-01 17:30:00',0),
(73,12,2,2,1,'2027-01-02 09:00:00','2027-01-02 12:00:00',0),
(74,16,5,NULL,4,'2027-01-02 14:00:00','2027-01-02 16:30:00',0),
(75,13,4,2,2,'2027-01-03 10:00:00','2027-01-03 12:45:00',0),
(76,14,7,NULL,5,'2027-01-03 15:00:00','2027-01-03 17:30:00',0),
(77,14,2,NULL,1,'2027-01-04 08:30:00','2027-01-04 11:30:00',0),
(78,16,5,NULL,4,'2027-01-04 14:15:00','2027-01-04 16:45:00',0),
(79,16,4,NULL,2,'2027-01-05 09:00:00','2027-01-05 11:45:00',0),
(80,5,9,2,6,'2027-01-05 16:00:00','2027-01-05 18:15:00',0),
(81,5,2,2,1,'2027-01-06 09:00:00','2027-01-06 11:30:00',0),
(82,14,3,NULL,2,'2027-01-06 14:30:00','2027-01-06 17:00:00',0),
(83,14,2,NULL,1,'2027-01-07 01:20:00','2027-01-07 02:35:00',0),
(84,5,1,2,1,'2027-01-07 06:00:00','2027-01-07 07:10:00',0),
(85,16,4,NULL,2,'2027-01-07 06:45:00','2027-01-07 07:55:00',0),
(86,14,5,NULL,4,'2027-01-07 08:00:00','2027-01-07 09:05:00',0),
(87,8,8,2,5,'2027-01-07 08:10:00','2027-01-07 09:10:00',0),
(88,9,9,2,6,'2027-01-07 08:20:00','2027-01-07 09:15:00',0);
ALTER TABLE `RENTAL` ENABLE KEYS;
UNLOCK TABLES;
COMMIT;
SET AUTOCOMMIT=@OLD_AUTOCOMMIT;

--
-- Table structure for table `REPAIR`
--

DROP TABLE IF EXISTS `REPAIR`;
SET @saved_cs_client     = @@character_set_client;
SET character_set_client = utf8mb4;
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
) ENGINE=InnoDB AUTO_INCREMENT=14 DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
SET character_set_client = @saved_cs_client;

--
-- Dumping data for table `REPAIR`
--

SET @OLD_AUTOCOMMIT=@@AUTOCOMMIT, @@AUTOCOMMIT=0;
LOCK TABLES `REPAIR` WRITE;
ALTER TABLE `REPAIR` DISABLE KEYS;
INSERT INTO `REPAIR` VALUES
(1,3,22,'Front disc brake caliper alignment and pad replacement','2027-01-01 16:00:00',NULL,NULL),
(2,3,1,'Replaced worn rear brake cable and tuned shifting','2026-08-21 10:00:00','2026-08-22 14:00:00',22.00),
(3,4,3,'Patched rear tire puncture and trued wheel spokes','2026-09-17 09:00:00','2026-09-18 15:30:00',28.00),
(4,3,5,'Replaced cracked mudguard bracket and tightened stem','2026-10-19 11:00:00','2026-10-20 16:00:00',34.00),
(5,4,7,'Serviced pedal assist sensor connector and harness','2026-11-15 08:30:00','2026-11-16 14:30:00',40.00),
(6,3,9,'Replaced kickstand spring and adjusted chain tension','2026-12-09 10:00:00','2026-12-10 15:00:00',16.00),
(7,4,11,'Swapped damaged headlight LED module','2026-12-13 09:00:00','2026-12-14 14:00:00',20.00),
(8,3,2,'Flushed hydraulic disc brake mineral oil','2026-12-20 10:30:00','2026-12-21 16:00:00',24.00),
(9,4,4,'Replaced worn ergonomic handlebar grips','2026-12-27 11:00:00','2026-12-28 15:00:00',18.00),
(10,3,6,'Adjusted rear derailleur indexing','2027-01-01 12:00:00','2027-01-02 15:00:00',12.00),
(11,4,8,'Replaced front inner tube valve core','2027-01-03 14:00:00','2027-01-04 16:00:00',15.00),
(12,3,10,'Lubricated drivetrain and tightened crank bolt','2027-01-05 13:00:00','2027-01-06 16:00:00',10.00),
(13,4,12,'Replaced bell and adjusted reflector mount','2027-01-07 07:00:00','2027-01-07 08:30:00',8.00);
ALTER TABLE `REPAIR` ENABLE KEYS;
UNLOCK TABLES;
COMMIT;
SET AUTOCOMMIT=@OLD_AUTOCOMMIT;

--
-- Table structure for table `USER`
--

DROP TABLE IF EXISTS `USER`;
SET @saved_cs_client     = @@character_set_client;
SET character_set_client = utf8mb4;
CREATE TABLE `USER` (
  `UserID` int(11) NOT NULL AUTO_INCREMENT,
  `Name` varchar(100) NOT NULL,
  `Email` varchar(100) NOT NULL,
  `Username` varchar(20) NOT NULL,
  `PhoneNumber` varchar(20) NOT NULL,
  `Password` varchar(255) NOT NULL,
  `Role` enum('S','N','E','A') NOT NULL DEFAULT 'N' COMMENT 'S=Student, N=Non-Student, E=Employee/Staff, A=Admin',
  `DeletionReason` varchar(255) DEFAULT NULL,
  `DeletionDate` datetime DEFAULT NULL,
  PRIMARY KEY (`UserID`),
  UNIQUE KEY `Email` (`Email`),
  UNIQUE KEY `Username` (`Username`)
) ENGINE=InnoDB AUTO_INCREMENT=18 DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
SET character_set_client = @saved_cs_client;

--
-- Dumping data for table `USER`
--

SET @OLD_AUTOCOMMIT=@@AUTOCOMMIT, @@AUTOCOMMIT=0;
LOCK TABLES `USER` WRITE;
ALTER TABLE `USER` DISABLE KEYS;
INSERT INTO `USER` VALUES
(1,'System Administrator','admin@utem.edu.my','admin','012-3456789','5c8b3fc8eb7981f0cc4787d7c4c09549:12d207b6c42e8e98326054c55ea3ae3df5ee0b6e02b68ab19971806210cbc8ab','A',NULL,NULL),
(2,'Dr. Norazman IT Director','norazman@utem.edu.my','norazman','012-3456780','7074203afba65a30e9f2dab043ab6e8b:3d2378b2493d30247d429ee70874307b4dce91264435121557e4a1c7154bbff7','A',NULL,NULL),
(3,'Ahmad Workshop Staff','staff@utem.edu.my','staff','013-2223344','5a5702c15bcd7bd8290a6f6f90049cf1:3fde5fcdd83fd17dfe3824cb903763278df0ec94b7d80f5de581071af210f481','E',NULL,NULL),
(4,'Mohd Razak E-Bike Tech','razak@utem.edu.my','razak','013-2223355','faa35ab65ee087802ca009f46c84d1d3:64b603fe9b14d11b8fdfded5ad6cbaa06106871ee7f2dc068073d2828a2cf718','E',NULL,NULL),
(5,'Nurul Aisyah binti Rahman','b032510011@student.utem.edu.my','nurul11','011-23456701','842bec9dfbb9dc2b5874fb68dafc5b8b:cb705bc332e1bfbacf012b1f7096a7bcdee454127ddc15e06794df68c83da1c8','S',NULL,NULL),
(6,'Muhammad Amirul','b032510012@student.utem.edu.my','amirul','011-23456702','1e2e5b910c8d2058e9354adb3ab40eb9:258c6d613e43ee02c67cd09d2fcce5fce3bc227e9341a9deaaca0403e996819e','S',NULL,NULL),
(7,'Siti Hajar','b032510014@student.utem.edu.my','siti14','011-23456703','f59c99cf2d4b02cc32b3daed3929247b:c56575668cc6b62681e409508fd2bc20d44cda4c9f97c9feb3a2b7310191a122','S',NULL,NULL),
(8,'Chong Wei Lun','b032510018@student.utem.edu.my','chong18','011-23456704','c998cd2d8e90d165b09016e4a1576249:220bfbf90525701e7d09a21676b152d8000da1f410a6964ef50156474c28e70d','S',NULL,NULL),
(9,'Kavitha Nair','b032510029@student.utem.edu.my','kavitha29','011-23456705','ddb96c1188b57aafc5f37c1023d26f83:1326011fe24b1ea0d06b8a380c8d18399b872205e11c8257ec4adac33e9b2d47','S',NULL,NULL),
(10,'Irfan Hakim','b032510035@student.utem.edu.my','irfan35','011-23456706','71db305fc3b35aad1d5cef38ca1e1221:78c55732a1cfb35085ddcfda982f49161dc97e1a0509ff82fd84d694835ee7d3','S',NULL,NULL),
(11,'Farah Nadia','b032510022@student.utem.edu.my','farah22','011-23456707','06b0f225cc3dce02454a64bbf2aa1a48:ae1bf7f229486264b91cc9c6f3b4f3b348b3e9f5dc00564347316e9a93eb2652','S',NULL,NULL),
(12,'Danial Arif','b032510019@student.utem.edu.my','danial19','011-23456708','9c188ea5304ba035b8d500f879dc76af:0aff10b472db78fcff77ef9517a15146cd7932ba07bcd2dfd4eae01640f42512','S',NULL,NULL),
(13,'Aisyah Humaira','b032510025@student.utem.edu.my','aisyah25','011-23456709','8ed64010f30be80248b88fd2fbb18af0:cdc9e8509b536c0b7eca57dd98d2e756893ecbd71b1ded594831f8e34e52c79b','S',NULL,NULL),
(14,'John Visitor','john@gmail.com','john','016-5551101','5b61ccc13947580c54dc423118eff68e:f196571fff9f9a5cd8853281d763f2da831f2080c5eab2ec3271006ca90022fb','N',NULL,NULL),
(15,'Lim Beng Huat','benghuat@gmail.com','benghuat','016-5551102','12f959d84885a61d474539899c77c248:0487ad3bf84f35dd101eae853044dc7a8caa8842f55fde5fdd82b55fb09dbf60','N',NULL,NULL),
(16,'Tan Mei Ling','meiling@gmail.com','mei_ling','016-5551103','d274f07120193124d82e7c97aeb51379:73bbac9beb87fc0605a535d274207e1efa22ad3737453facca98c45a99f2ead8','N',NULL,NULL),
(17,'Hakim Zulkifli','b032510099@student.utem.edu.my','hakim99','011-23456799','6c5501afa6c3c614a31b52d015549c78:9e1b648d10d6a3e1a7695afb82d53b40a18f577bbc19d80acd51d33f006c2dc6','S','Banned for stealing Bike #23 (Rental #1)','2026-12-20 18:00:00');
ALTER TABLE `USER` ENABLE KEYS;
UNLOCK TABLES;
COMMIT;
SET AUTOCOMMIT=@OLD_AUTOCOMMIT;
SET TIME_ZONE=@OLD_TIME_ZONE;

SET SQL_MODE=@OLD_SQL_MODE;
SET FOREIGN_KEY_CHECKS=@OLD_FOREIGN_KEY_CHECKS;
SET UNIQUE_CHECKS=@OLD_UNIQUE_CHECKS;
SET CHARACTER_SET_CLIENT=@OLD_CHARACTER_SET_CLIENT;
SET CHARACTER_SET_RESULTS=@OLD_CHARACTER_SET_RESULTS;
SET COLLATION_CONNECTION=@OLD_COLLATION_CONNECTION;
/*M!100616 SET NOTE_VERBOSITY=@OLD_NOTE_VERBOSITY */;

-- Dump completed
