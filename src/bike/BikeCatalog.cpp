#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"

using namespace std;

// --- Shared Catalog Helpers ---

static mysqlpp::StoreQueryResult getStationsWithCounts() {
    return Database::query(R"(SELECT l.LocationID AS 'Location ID', l.LocationName AS 'Location Name', COUNT(b.State = 'A' OR NULL) AS Available,
              COUNT(b.State NOT IN ('I', 'S', 'X') OR NULL) AS 'Parked Bikes', l.Capacity,
              GREATEST(0, l.Capacity - COUNT(b.State NOT IN ('I', 'S', 'X') OR NULL)) AS 'Free Slots', COUNT(b.BikeID) AS TotalBikes
              FROM LOCATION l LEFT JOIN BIKE b ON l.LocationID = b.LocationID GROUP BY l.LocationID, l.LocationName, l.Capacity ORDER BY l.LocationID ASC;)");
}

static int updateLocationCapacity(int locationID, int newCapacity) {
    int status = Query::checkLocationCapacity(locationID, 0, newCapacity);
    if (status < 0) return status;
    Database::execute("UPDATE LOCATION SET Capacity = %0 WHERE LocationID = %1;", newCapacity, locationID);
    return 1;
}

static int addCatalogEntity(bool isLocation, const string& name, double initialValue) {
    if (isLocation) return static_cast<int>(Database::execute("INSERT INTO LOCATION (LocationName, Capacity) VALUES (%0q, %1);", name, static_cast<int>(initialValue)).insert_id());
    int newModelID = static_cast<int>(Database::execute("INSERT INTO MODEL (ModelName) VALUES (%0q);", name).insert_id());
    Database::execute("INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) VALUES (%0, %1, NOW(), NULL);", newModelID, initialValue);
    return newModelID;
}

static const char *CATALOG_LABELS[] = { "Model", "Location" }, *CATALOG_TABLES[] = { "MODEL", "LOCATION" },
                  *CATALOG_ID_COLUMNS[] = { "ModelID", "LocationID" }, *CATALOG_NAME_COLUMNS[] = { "ModelName", "LocationName" };

static int refreshCatalogRow(bool isLocation, mysqlpp::StoreQueryResult& result, int& rowIndex) {
    int selectedID = static_cast<int>(result[rowIndex][0]);
    if (!runQuery(result, "Query failed", isLocation ? getStationsWithCounts : Query::getModelsWithRates)) return -1;
    for (int index = 0, count = static_cast<int>(result.size()); index < count; ++index)
        if (static_cast<int>(result[index][0]) == selectedID) return (rowIndex = index, 1);
    Util::showMessage(string("[ERROR] ") + CATALOG_LABELS[isLocation] + " ID #" + to_string(selectedID) + " no longer exists.");
    return 0;
}

static bool promptEntityName(bool isLocation, string& outName, int excludeID = 0) {
    bool isUpdate = !outName.empty(), alreadyExists = false;
    outName = Util::promptTextUpdate(isUpdate ? (string("Update ") + CATALOG_LABELS[isLocation] + " Name") : (isLocation ? "Add New Campus Location" : "Add New Bike Model"),
        CATALOG_LABELS[isLocation], outName, string("Enter ") + (isUpdate ? "new " : "") + CATALOG_LABELS[isLocation] + " Name (or 0 to cancel): ", 50);
    if (outName.empty() || !runQuery(alreadyExists, "Query failed", Query::recordExists, CATALOG_TABLES[isLocation], CATALOG_ID_COLUMNS[isLocation], CATALOG_NAME_COLUMNS[isLocation], outName, isUpdate ? excludeID : 0)) return false;
    if (!alreadyExists) return true;
    Util::showMessage(string("[ERROR] A ") + CATALOG_LABELS[isLocation] + " named '" + outName + "' already exists" + (isUpdate ? "." : " in the system."));
    return false;
}

static bool deleteCatalogItem(bool isLocations, mysqlpp::StoreQueryResult& result, int& rowIndex) {
    int status = static_cast<int>(result[rowIndex]["TotalBikes"]) > 0 ? refreshCatalogRow(isLocations, result, rowIndex) : 1;
    if (status <= 0) return status == 0;

    const mysqlpp::Row& row = result[rowIndex];
    int entityID = static_cast<int>(row[0]), totalBikes = static_cast<int>(row["TotalBikes"]),
        parkedBikes = isLocations ? static_cast<int>(row["Parked Bikes"]) : 0;
    string entityName = string(row[1]);

    if (totalBikes > 0) {
        Util::showMessage(isLocations
            ? ("[ERROR] Cannot delete location '" + entityName + "':\n"
               + (parkedBikes > 0 ? ("There are currently " + to_string(parkedBikes) + " bike(s) parked at this location.\nPlease move or reassign those bikes before deleting this location.")
                                  : ("There are still " + to_string(totalBikes) + " bike record(s) referencing this location (in use, stolen, or disposed).")))
            : ("[ERROR] Cannot delete model '" + entityName + "':\nThere are " + to_string(totalBikes)
               + " bike record(s) (including disposed/stolen) referencing this model.\nModels with existing bike records are preserved to protect fleet and rental history."));
        return false;
    }

    bool deleted = false;
    if (!Util::confirm(string("Delete ") + CATALOG_LABELS[isLocations] + ": " + entityName, isLocations ? "" : "WARNING: Deleting this model will also permanently remove its rate history.\n",
            string("Are you sure you want to delete ") + CATALOG_LABELS[isLocations] + " '" + entityName + "' (ID #" + to_string(entityID) + ")? (y/n): ") ||
        !verifySession('A') ||
        !runQuery(deleted, "Delete failed",
            isLocations ? "DELETE FROM LOCATION WHERE LocationID = %0 AND NOT EXISTS (SELECT 1 FROM BIKE WHERE LocationID = %0);"
                        : "DELETE FROM MODEL WHERE ModelID = %0 AND NOT EXISTS (SELECT 1 FROM BIKE WHERE ModelID = %0);", entityID)) return false;
    Util::showMessage(deleted ? (string("[SUCCESS] ") + CATALOG_LABELS[isLocations] + " '" + entityName + "' deleted successfully!")
                              : (string("[ERROR] Cannot delete ") + CATALOG_LABELS[isLocations] + " '" + entityName + "' (referenced by existing bikes or already deleted)."));
    return true;
}

int BikeManagement::selectLocation(string& locationName, const string& header, int* availableSlots) {
    mysqlpp::StoreQueryResult result;
    for (bool needsRefresh = true; ; ) {
        Util::PageChoice page = paginate(needsRefresh, result,
            { header, "Select Location", -6, "No campus locations currently configured in the system." }, getStationsWithCounts);
        if (page.id <= 0 || page.rowIndex < 0) return 0;

        locationName = string(result[page.rowIndex]["Location Name"]);
        int freeSlots = static_cast<int>(result[page.rowIndex]["Free Slots"]);
        if (header.find("Pick-up") == string::npos && freeSlots <= 0) {
            Util::showMessage("[ERROR] Location '" + locationName + "' has no free docking slots.\nPlease choose another location.");
            needsRefresh = true;
        } else {
            if (availableSlots != nullptr) *availableSlots = freeSlots;
            return page.id;
        }
    }
}

void BikeManagement::manageCatalog(bool isLocations) {
    bool isAdmin = (Database::currentRole == 'A'), needsRefresh = true;
    mysqlpp::StoreQueryResult result;
    while (verifySession(Database::currentRole)) {
        Util::PageChoice page = paginate(needsRefresh, result,
            { isLocations ? (isAdmin ? "MANAGE LOCATIONS" : "CAMPUS LOCATIONS") : (isAdmin ? "MANAGE MODELS" : "BIKE MODELS"),
              isAdmin ? "Update" : "View", isLocations ? 6 : 4,
              isLocations ? (isAdmin ? "No campus locations configured. Press [A] to add a location." : "No campus locations currently configured in the system.")
                          : (isAdmin ? "No bike models in the system. Press [A] to add a model." : "No bike models currently in the system."),
              isAdmin ? "Add" : "", isAdmin }, isLocations ? getStationsWithCounts : Query::getModelsWithRates);
        if (page.action == Util::PAGE_CANCEL || !verifySession(Database::currentRole)) return;
        else if (page.action == Util::PAGE_ADD) {
            int capacity = 0, newEntityID = 0;
            double hourlyRate = 0.0;
            string entityName;
            if (promptEntityName(isLocations, entityName) &&
                (isLocations ? Util::promptNumber("Enter Docking Capacity (1-10000, or 0 to cancel): ", capacity, 1, 10000, "Capacity must be between 1 and 10000.")
                             : Util::promptNumber("Enter Initial Hourly Rate in RM (e.g., 3.50, or 0 to cancel): ", hourlyRate, 0.01, 999.99, "Hourly rate must be between RM 0.01 and RM 999.99.")) &&
                verifySession('A') &&
                runQuery<true>(newEntityID, isLocations ? "Failed to add location" : "Failed to add model", addCatalogEntity, isLocations, entityName, isLocations ? static_cast<double>(capacity) : hourlyRate)) {
                Util::showCard(isLocations ? "Campus Location Added" : "Bike Model Added",
                    string("[SUCCESS] ") + (isLocations ? "Location '" : "Bike Model '") + entityName + "' (ID #" + to_string(newEntityID) + ") added successfully!\n"
                    + (isLocations ? ("Docking Bay Capacity: " + to_string(capacity) + " bike(s)\n") : ("Initial Rate: RM " + Util::formatNumber(hourlyRate) + " / hour (Active)\n")));
                needsRefresh = true;
            }
        } else if (page.id <= 0 || page.rowIndex < 0) continue;
        else if (page.action == Util::PAGE_DELETE) needsRefresh = deleteCatalogItem(isLocations, result, page.rowIndex);
        else for (bool itemNeedsRefresh = false; ; ) {
            if (!verifySession(Database::currentRole)) return;
            int status = itemNeedsRefresh ? refreshCatalogRow(isLocations, result, page.rowIndex) : 1;
            if (status != 1) {
                if (status < 0) needsRefresh = true;
                break;
            }
            itemNeedsRefresh = false;

            const mysqlpp::Row& row = result[page.rowIndex];
            string entityName = string(row[1]);
            int choice = Util::selectMenu(string("Selected ") + CATALOG_LABELS[isLocations] + ": " + entityName, {
                { isLocations ? 3 : 1, isLocations ? "View Bikes at Location" : (isAdmin ? "Update Model Name" : "") },
                { isLocations ? 1 : 2, isAdmin ? (isLocations ? "Update Location Name" : "Update Hourly Rate") : "" },
                { isLocations ? 2 : 3, isLocations ? (isAdmin ? "Update Capacity" : "") : "View Rate History" },
                { 4, isAdmin ? (string("Delete ") + CATALOG_LABELS[isLocations]) : "" }
            }, isLocations ? 65 : 62,
                isLocations
                    ? ("  Location ID:   #" + to_string(page.id) + "\n  Location Name: " + entityName + "\n  Dock Capacity: " + string(row["Capacity"])
                       + " bike(s)\n  Parked Bikes:  " + string(row["Parked Bikes"]) + " bike(s)\n  Free Slots:    " + string(row["Free Slots"]) + " slot(s)\n")
                    : ("  Model ID:       #" + to_string(page.id) + "\n  Model Name:     " + entityName + "\n  Current Rate:   RM " + Util::formatNumber(static_cast<double>(row["HourlyRate"]))
                       + " / hour\n  Effective Date: " + (row["StartDate"].is_null() ? "N/A" : string(row["StartDate"])) + "\n"));
            if (choice == 0) break;
            else if (!verifySession(Database::currentRole)) return;
            else if (choice == 1) {
                bool updated = false;
                if (promptEntityName(isLocations, entityName, page.id) &&
                    verifySession('A') &&
                    runQuery(updated, "Update failed", Query::updateField, CATALOG_TABLES[isLocations], CATALOG_ID_COLUMNS[isLocations], page.id, CATALOG_NAME_COLUMNS[isLocations], entityName)) {
                    Util::showMessage(updated
                        ? (string("[SUCCESS] ") + CATALOG_LABELS[isLocations] + " name updated to '" + entityName + "'!")
                        : (string("[ERROR] ") + CATALOG_LABELS[isLocations] + " #" + to_string(page.id) + " no longer exists."));
                    itemNeedsRefresh = true;
                }
            } else if (choice == 2 && isLocations) {
                int capacity = static_cast<int>(row["Capacity"]), parkedBikes = static_cast<int>(row["Parked Bikes"]),
                    minCapacity = (parkedBikes > 1) ? parkedBikes : 1, maxCapacity = (parkedBikes > 10000) ? parkedBikes : 10000, newCapacity = 0, updateStatus = 0;
                Util::printHeader("Update Docking Capacity", -55, "Location: " + entityName + "\nCurrent Capacity: " + to_string(capacity) + " bike(s) (" + to_string(parkedBikes) + " currently parked)\n\n");
                if (Util::promptNumber("Enter new Capacity (" + to_string(minCapacity) + "-" + to_string(maxCapacity) + ", or 0 to cancel): ", newCapacity, minCapacity, maxCapacity,
                                       "Capacity must be between " + to_string(minCapacity) + " and " + to_string(maxCapacity) + " bike(s).") &&
                    newCapacity != capacity && verifySession('A') &&
                    runQuery<true>(updateStatus, "Update failed", updateLocationCapacity, page.id, newCapacity)) {
                    Util::showMessage(updateStatus > 0 ? ("[SUCCESS] Capacity updated to " + to_string(newCapacity) + " bikes!")
                        : (updateStatus == -1 ? "[ERROR] Cannot set capacity below the number of currently parked bikes." : ("[ERROR] Location #" + to_string(page.id) + " no longer exists.")));
                    itemNeedsRefresh = true;
                }
            } else if (choice == 2) {
                double currentRate = static_cast<double>(row["HourlyRate"]), newRate = 0.0;
                bool updated = false;
                Util::printHeader("Update Hourly Rate", -55, "Current Rate: RM " + Util::formatNumber(currentRate) + " / hour\n\n");
                if (Util::promptNumber("Enter new Hourly Rate in RM (e.g. 6.00, or 0 to cancel): ", newRate, 0.01, 999.99, "Hourly rate must be between RM 0.01 and RM 999.99.") &&
                    newRate != currentRate && verifySession('A') &&
                    runQuery<true>(updated, "Rate update failed", Query::updatePricingHistory, page.id, newRate)) {
                    Util::showMessage(updated ? ("[SUCCESS] Hourly rate updated to RM " + Util::formatNumber(newRate) + " / hour!") : ("[ERROR] Model #" + to_string(page.id) + " no longer exists."));
                    itemNeedsRefresh = true;
                }
            } else if (choice == 3) {
                mysqlpp::StoreQueryResult subList;
                if (isLocations) paginate(subList, { "Bikes at " + entityName, "", 0, "No bikes currently parked at this location." },
                    R"(SELECT b.BikeID AS 'Bike ID', m.ModelName AS 'Model Name',
                    CASE b.State WHEN 'A' THEN 'Available' WHEN 'I' THEN 'In Use' WHEN 'L' THEN 'Low Battery' WHEN 'C' THEN 'Charging'
                    WHEN 'D' THEN 'Damaged' WHEN 'R' THEN 'Under Repair' WHEN 'S' THEN 'Stolen' WHEN 'X' THEN 'Disposed' ELSE b.State END AS 'State'
                    FROM BIKE b JOIN MODEL m ON b.ModelID = m.ModelID WHERE b.LocationID = %0 AND b.State NOT IN ('I', 'S', 'X') ORDER BY b.BikeID ASC;)", page.id);
                else paginate(subList, { "Rate History: " + entityName, "", 0, "No rate history found." },
                    R"(SELECT RateID AS 'Rate ID', CONCAT('RM ', FORMAT(HourlyRate, 2)) AS 'Rate (RM/hr)',
                    COALESCE(DATE_FORMAT(StartDate, '%%Y-%%m-%%d %%H:%%i:%%s'), 'N/A') AS 'Start Date',
                    COALESCE(DATE_FORMAT(EndDate, '%%Y-%%m-%%d %%H:%%i:%%s'), 'Active Now') AS 'End Date'
                    FROM RATE_HISTORY WHERE ModelID = %0 ORDER BY StartDate DESC, RateID DESC;)", page.id);
                itemNeedsRefresh = isLocations;
            } else if (deleteCatalogItem(isLocations, result, page.rowIndex)) {
                needsRefresh = true;
                break;
            }
        }
    }
}
