#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"

using namespace std;

// --- Shared Catalog Helpers ---

static mysqlpp::StoreQueryResult getStationsWithCounts(Database& db) {
    return db(R"(SELECT l.LocationID AS 'Location ID', l.LocationName AS 'Location Name', COUNT(b.State = 'A' OR NULL) AS Available,
              COUNT(b.State NOT IN ('I', 'S', 'X') OR NULL) AS 'Parked Bikes', l.Capacity,
              GREATEST(0, l.Capacity - COUNT(b.State NOT IN ('I', 'S', 'X') OR NULL)) AS 'Free Slots', COUNT(b.BikeID) AS TotalBikes
              FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID GROUP BY l.LocationID, l.LocationName, l.Capacity ORDER BY l.LocationID ASC;)");
}

static int updateLocationCapacity(Database& db, int locationID, int newCapacity) {
    mysqlpp::Transaction transaction(db.conn);
    if (int status = Query::checkLocationCapacity(db, locationID, -newCapacity); status < 0) return status;
    db.execute("UPDATE LOCATION SET Capacity = %0 WHERE LocationID = %1;", newCapacity, locationID);
    transaction.commit();
    return 1;
}

static int addCatalogEntity(Database& db, const string& name, double initialValue) {
    if (initialValue < 0.0) return static_cast<int>(db.execute("INSERT INTO LOCATION (LocationName, Capacity) VALUES (%0q, %1);", name, static_cast<int>(-initialValue)).insert_id());
    mysqlpp::Transaction transaction(db.conn);
    int newModelID = static_cast<int>(db.execute("INSERT INTO MODEL (ModelName) VALUES (%0q);", name).insert_id());
    db.execute("INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) VALUES (%0, %1, NOW(), NULL);", newModelID, initialValue);
    transaction.commit();
    return newModelID;
}

struct CatalogEntity { const char *label, *table, *nameColumn; };

static const CatalogEntity CATALOG_ENTITIES[2] = { { "Model", "MODEL", "ModelName" }, { "Location", "LOCATION", "LocationName" } };

static int refreshCatalogRow(Database& db, mysqlpp::StoreQueryResult& result, int& rowIndex) {
    int selectedID = static_cast<int>(result[rowIndex][0]);
    if (!Util::runQuery(result, "Query failed", result.field_name(0)[0] == 'L' ? getStationsWithCounts : Query::getModelsWithRates, db)) return -1;
    for (int index = 0, count = static_cast<int>(result.size()); index < count; ++index)
        if (static_cast<int>(result[index][0]) == selectedID) {
            rowIndex = index;
            return 1;
        }
    Util::showMessage(string("[ERROR] ") + CATALOG_ENTITIES[result.field_name(0)[0] == 'L'].label
                      + " ID #" + to_string(selectedID) + " no longer exists.");
    return 0;
}

static bool promptEntityName(Database& db, const CatalogEntity& entity, string& outName, int excludeID = 0) {
    outName = Util::promptTextUpdate(excludeID > 0 ? (string("Update ") + entity.label + " Name") : (entity.table[0] == 'L' ? "Add New Campus Location" : "Add New Bike Model"),
        excludeID > 0 ? "Name" : entity.label, outName, string("Enter ") + (excludeID > 0 ? "new " : "") + entity.label + " Name (or 0 to cancel): ", 50);
    if (outName.empty()) return false;
    if (bool alreadyExists = false; !Util::runQuery(alreadyExists, "Query failed", Query::recordExists, db, entity.table, entity.nameColumn, outName, excludeID)) return false;
    else if (!alreadyExists) return true;
    Util::showMessage(string("[ERROR] A ") + entity.label + " named '" + outName + "' already exists" + (excludeID > 0 ? "." : " in the system."));
    return false;
}

static bool deleteCatalogItem(Database& db, int currentUserID, mysqlpp::StoreQueryResult& result, int& rowIndex, bool isLocations) {
    const CatalogEntity& entity = CATALOG_ENTITIES[isLocations];
    if (int status = static_cast<int>(result[rowIndex]["TotalBikes"]) > 0 ? refreshCatalogRow(db, result, rowIndex) : 1; status <= 0) return status == 0;
    const mysqlpp::Row& row = result[rowIndex];
    int entityID = static_cast<int>(row[0]), totalBikes = static_cast<int>(row["TotalBikes"]);
    string entityName = string(row[1]);
    if (totalBikes > 0) {
        int parkedBikes = isLocations ? static_cast<int>(row["Parked Bikes"]) : 0;
        Util::showMessage(isLocations
            ? ("[ERROR] Cannot delete location '" + entityName + "':\n"
               + (parkedBikes > 0 ? ("There are currently " + to_string(parkedBikes) + " bike(s) parked at this location.\nPlease move or reassign those bikes before deleting this location.")
                                  : ("There are still " + to_string(totalBikes) + " bike record(s) referencing this location (in use, stolen, or disposed).")))
            : ("[ERROR] Cannot delete model '" + entityName + "':\nThere are " + to_string(totalBikes)
               + " bike record(s) (including disposed/stolen) referencing this model.\nModels with existing bike records are preserved to protect fleet and rental history."));
        return false;
    }

    if (!Util::confirm(string("Delete ") + entity.label + ": " + entityName, isLocations ? "" : "WARNING: Deleting this model will also permanently remove its rate history.\n",
            string("Are you sure you want to delete ") + entity.label + " '" + entityName + "' (ID #" + to_string(entityID) + ")? (y/n): ") ||
        !Util::verifySession(db, currentUserID, 'A')) return false;
    if (mysqlpp::SimpleResult deleteResult; !Util::runQuery(deleteResult, "Delete failed", db,
            isLocations ? "DELETE FROM LOCATION WHERE LocationID = %0 AND NOT EXISTS (SELECT 1 FROM BIKE WHERE LocationID = %0);"
                        : "DELETE FROM MODEL WHERE ModelID = %0 AND NOT EXISTS (SELECT 1 FROM BIKE WHERE ModelID = %0);", entityID)) return false;
    else Util::showMessage(deleteResult.rows() > 0 ? (string("[SUCCESS] ") + entity.label + " '" + entityName + "' deleted successfully!")
                                                   : (string("[ERROR] Cannot delete ") + entity.label + " '" + entityName + "' (referenced by existing bikes or already deleted)."));
    return true;
}

int BikeManagement::selectLocation(Database& db, string& locationName, const string& header, int* availableSlots) {
    mysqlpp::StoreQueryResult result;
    for (bool needsRefresh = true; ; ) {
        Util::PageChoice page = Util::paginate(needsRefresh, result,
            { header, "Select Location", 6, "No campus locations currently configured in the system.", false, false, "Add", true }, getStationsWithCounts, db);
        if (page.id <= 0 || page.rowIndex < 0) return 0;
        locationName = string(result[page.rowIndex]["Location Name"]);
        int freeSlots = static_cast<int>(result[page.rowIndex]["Free Slots"]);
        if (header.find("Pick-up") == string::npos && freeSlots <= 0) {
            Util::showMessage("[ERROR] Location '" + locationName + "' has no free docking slots.\nPlease choose another location.");
            needsRefresh = true;
            continue;
        }
        if (availableSlots != nullptr) *availableSlots = freeSlots;
        return page.id;
    }
}

void BikeManagement::manageCatalog(Database& db, int currentUserID, char currentRole, bool isLocations) {
    const CatalogEntity& entity = CATALOG_ENTITIES[isLocations];
    bool isAdmin = (currentRole == 'A'), needsRefresh = true;
    mysqlpp::StoreQueryResult result;
    while (Util::verifySession(db, currentUserID, currentRole)) {
        Util::PageChoice page = Util::paginate(needsRefresh, result,
            { isLocations ? (isAdmin ? "MANAGE LOCATIONS" : "CAMPUS LOCATIONS") : (isAdmin ? "MANAGE MODELS" : "BIKE MODELS"),
              isAdmin ? "Update" : "View", isLocations ? 6 : 4,
              isLocations ? (isAdmin ? "No campus locations configured. Press [A] to add a location." : "No campus locations currently configured in the system.")
                          : (isAdmin ? "No bike models in the system. Press [A] to add a model." : "No bike models currently in the system."),
              isAdmin, isAdmin }, isLocations ? getStationsWithCounts : Query::getModelsWithRates, db);
        if (page.action == Util::PAGE_CANCEL || !Util::verifySession(db, currentUserID, currentRole)) return;
        if (page.action == Util::PAGE_ADD) {
            int capacity = 0, newEntityID = 0;
            double hourlyRate = 0.0;
            if (string entityName; promptEntityName(db, entity, entityName) &&
                (isLocations ? Util::promptNumber("Enter Docking Capacity (1-10000, or 0 to cancel): ", capacity, 1, 10000, "Capacity must be between 1 and 10000.")
                             : Util::promptNumber("Enter Initial Hourly Rate in RM (e.g., 3.50, or 0 to cancel): ", hourlyRate, 0.01, 999.99, "Hourly rate must be between RM 0.01 and RM 999.99.")) &&
                Util::verifySession(db, currentUserID, 'A') &&
                Util::runQuery(newEntityID, isLocations ? "Failed to add location" : "Failed to add model", addCatalogEntity, db, entityName, isLocations ? static_cast<double>(-capacity) : hourlyRate)) {
                Util::showCard(isLocations ? "Campus Location Added" : "Bike Model Added",
                    string("[SUCCESS] ") + (isLocations ? "Location '" : "Bike Model '") + entityName + "' (ID #" + to_string(newEntityID) + ") added successfully!\n"
                    + (isLocations ? ("Docking Bay Capacity: " + to_string(capacity) + " bike(s)\n") : ("Initial Rate: RM " + Util::formatNumber(hourlyRate) + " / hour (Active)\n")));
                needsRefresh = true;
            }
        } else if (page.id <= 0 || page.rowIndex < 0) continue;
        else if (page.action == Util::PAGE_DELETE) needsRefresh = deleteCatalogItem(db, currentUserID, result, page.rowIndex, isLocations);
        else for (bool itemNeedsRefresh = false; ; ) {
            if (!Util::verifySession(db, currentUserID, currentRole)) return;
            if (int status = itemNeedsRefresh ? refreshCatalogRow(db, result, page.rowIndex) : 1; status != 1) {
                if (status < 0) needsRefresh = true;
                break;
            }
            itemNeedsRefresh = false;

            const mysqlpp::Row& row = result[page.rowIndex];
            string entityName = string(row[1]);
            int choice = Util::selectMenu(string("Selected ") + entity.label + ": " + entityName, {
                { isLocations ? 3 : 1, isLocations ? "View Bikes at Location" : (isAdmin ? "Update Model Name" : "") },
                { isLocations ? 1 : 2, isAdmin ? (isLocations ? "Update Location Name" : "Update Hourly Rate") : "" },
                { isLocations ? 2 : 3, isLocations ? (isAdmin ? "Update Capacity" : "") : "View Rate History" },
                { 4, isAdmin ? (string("Delete ") + entity.label) : "" }, { 5, string("Return to ") + entity.label + " List" }
            }, isLocations ? 65 : 62,
                isLocations
                    ? ("  Location ID:   #" + to_string(page.id) + "\n  Location Name: " + entityName + "\n  Dock Capacity: " + string(row["Capacity"])
                       + " bike(s)\n  Parked Bikes:  " + string(row["Parked Bikes"]) + " bike(s)\n  Free Slots:    " + string(row["Free Slots"]) + " slot(s)\n")
                    : ("  Model ID:       #" + to_string(page.id) + "\n  Model Name:     " + entityName + "\n  Current Rate:   RM " + Util::formatNumber(static_cast<double>(row["HourlyRate"]))
                       + " / hour\n  Effective Date: " + (row["StartDate"].is_null() ? "N/A" : string(row["StartDate"])) + "\n"));
            if (choice == 5) break;
            if (!Util::verifySession(db, currentUserID, currentRole)) return;

            if (choice == 1) {
                if (bool updated = false; promptEntityName(db, entity, entityName, page.id) &&
                    Util::verifySession(db, currentUserID, 'A') &&
                    Util::runQuery(updated, "Update failed", Query::updateField, db, entity.table, page.id, entity.nameColumn, entityName)) {
                    Util::showMessage(updated
                        ? (string("[SUCCESS] ") + entity.label + " name updated to '" + entityName + "'!")
                        : (string("[ERROR] ") + entity.label + " #" + to_string(page.id) + " no longer exists."));
                    itemNeedsRefresh = true;
                }
            } else if (choice == 2 && isLocations) {
                int capacity = static_cast<int>(row["Capacity"]), parkedBikes = static_cast<int>(row["Parked Bikes"]),
                    minCapacity = (parkedBikes > 1) ? parkedBikes : 1, maxCapacity = (parkedBikes > 10000) ? parkedBikes : 10000, newCapacity = 0;
                Util::printHeader("Update Docking Capacity", -55, "Location: " + entityName + "\nCurrent Capacity: " + to_string(capacity) + " bike(s) (" + to_string(parkedBikes) + " currently parked)\n\n");
                if (Util::promptNumber("Enter new Capacity (" + to_string(minCapacity) + "-" + to_string(maxCapacity) + ", or 0 to cancel): ", newCapacity, minCapacity, maxCapacity,
                                       "Capacity must be between " + to_string(minCapacity) + " and " + to_string(maxCapacity) + " bike(s).") &&
                    newCapacity != capacity && Util::verifySession(db, currentUserID, 'A') &&
                    Util::runQuery(capacity, "Update failed", updateLocationCapacity, db, page.id, newCapacity)) {
                    Util::showMessage(capacity > 0 ? ("[SUCCESS] Capacity updated to " + to_string(newCapacity) + " bikes!")
                        : (capacity == -1 ? "[ERROR] Cannot set capacity below the number of currently parked bikes." : ("[ERROR] Location #" + to_string(page.id) + " no longer exists.")));
                    itemNeedsRefresh = true;
                }
            } else if (choice == 2) {
                double currentRate = static_cast<double>(row["HourlyRate"]), newRate = 0.0;
                Util::printHeader("Update Hourly Rate", -55, "Current Rate: RM " + Util::formatNumber(currentRate) + " / hour\n\n");
                if (bool updated = false; Util::promptNumber("Enter new Hourly Rate in RM (e.g. 6.00, or 0 to cancel): ", newRate, 0.01, 999.99, "Hourly rate must be between RM 0.01 and RM 999.99.") &&
                    newRate != currentRate && Util::verifySession(db, currentUserID, 'A') &&
                    Util::runQuery(updated, "Rate update failed", Query::updatePricingHistory, db, page.id, newRate)) {
                    Util::showMessage(updated ? ("[SUCCESS] Hourly rate updated to RM " + Util::formatNumber(newRate) + " / hour!") : ("[ERROR] Model #" + to_string(page.id) + " no longer exists."));
                    itemNeedsRefresh = true;
                }
            } else if (choice == 3) {
                mysqlpp::StoreQueryResult subList;
                if (isLocations) Util::paginate(subList, { "Bikes at " + entityName, "", 0, "No bikes currently parked at this location." }, db,
                    R"(SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name',
                    CASE b.State WHEN 'A' THEN 'Available' WHEN 'I' THEN 'In Use' WHEN 'L' THEN 'Low Battery' WHEN 'C' THEN 'Charging'
                    WHEN 'D' THEN 'Damaged' WHEN 'R' THEN 'Under Repair' WHEN 'S' THEN 'Stolen' WHEN 'X' THEN 'Disposed' ELSE b.State END AS 'State'
                    FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID WHERE b.LocationID = %0 AND b.State NOT IN ('I', 'S', 'X') ORDER BY b.BikeID ASC;)", page.id);
                else Util::paginate(subList, { "Rate History: " + entityName, "", 0, "No rate history found." }, db,
                    R"(SELECT RateID AS 'Rate ID', CONCAT('RM ', FORMAT(HourlyRate, 2)) AS 'Rate (RM/hr)',
                    COALESCE(DATE_FORMAT(StartDate, '%%Y-%%m-%%d %%H:%%i:%%s'), 'N/A') AS 'Start Date',
                    COALESCE(DATE_FORMAT(EndDate, '%%Y-%%m-%%d %%H:%%i:%%s'), 'Active Now') AS 'End Date'
                    FROM RATE_HISTORY WHERE ModelID = %0 ORDER BY StartDate DESC, RateID DESC;)", page.id);
                itemNeedsRefresh = isLocations;
            } else if (deleteCatalogItem(db, currentUserID, result, page.rowIndex, isLocations)) {
                needsRefresh = true;
                break;
            }
        }
    }
}
