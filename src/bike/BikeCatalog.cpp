#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"

using namespace std;

// --- Shared Catalog Helpers ---

static int addModelWithRate(Database& db, const string& modelName, double hourlyRate) {
    mysqlpp::Transaction transaction(db.getConnection());
    int newModelID = static_cast<int>(db.execute("INSERT INTO MODEL (ModelName) VALUES (%0q);", modelName).insert_id());
    db.execute("INSERT INTO RATE_HISTORY (ModelID, HourlyRate, StartDate, EndDate) VALUES (%0, %1, NOW(), NULL);", newModelID, hourlyRate);
    transaction.commit();
    return newModelID;
}

struct CatalogEntity { const char *label, *table, *nameColumn; };

static const CatalogEntity CATALOG_ENTITIES[2] = { { "Model", "MODEL", "ModelName" }, { "Location", "LOCATION", "LocationName" } };

static int refreshCatalogRow(Database& db, mysqlpp::StoreQueryResult& result, int selectedID,
                             int& rowIndex, bool isLocations) {
    if (!Util::runQuery(result, "Query failed", isLocations ? Query::getStationsWithCounts : Query::getModelsWithRates, db)) return -1;
    for (int index = 0, count = static_cast<int>(result.size()); index < count; ++index) {
        if (static_cast<int>(result[index][0]) == selectedID) { rowIndex = index; return 1; }
    }
    Util::showMessage(string("[ERROR] ") + CATALOG_ENTITIES[isLocations ? 1 : 0].label
                      + " ID #" + to_string(selectedID) + " no longer exists.");
    return 0;
}

static bool promptEntityName(Database& db, const string& headerTitle, const CatalogEntity& entity,
                             string& outName, int excludeID = 0, const string& currentName = "") {
    outName = Util::promptTextUpdate(
        headerTitle, excludeID > 0 ? "Name" : entity.label, currentName,
        string("Enter ") + (excludeID > 0 ? "new " : "") + entity.label + " Name (or 0 to cancel): ",
        true, 50, excludeID > 0 ? '-' : '=');
    if (outName.empty()) return false;

    bool alreadyExists = false;
    if (!Util::runQuery(alreadyExists, "Query failed", Query::recordExists,
                        db, entity.table, entity.nameColumn, outName, excludeID)) return false;
    if (alreadyExists) {
        Util::showMessage(string("[ERROR] A ") + entity.label + " named '" + outName + "' already exists"
                          + (excludeID > 0 ? "." : " in the system."));
        return false;
    }
    return true;
}

static bool deleteCatalogItem(Database& db, int currentUserID, mysqlpp::StoreQueryResult& result,
                              int& rowIndex, bool isLocations) {
    const CatalogEntity& entity = CATALOG_ENTITIES[isLocations ? 1 : 0];
    if (static_cast<int>(result[rowIndex]["TotalBikes"]) > 0) {
        int status = refreshCatalogRow(db, result, static_cast<int>(result[rowIndex][0]), rowIndex, isLocations);
        if (status <= 0) return status == 0;
    }
    const mysqlpp::Row& row = result[rowIndex];
    int entityID = static_cast<int>(row[0]);
    string entityName = string(row[1]);
    int totalBikes = static_cast<int>(row["TotalBikes"]);
    if (totalBikes > 0) {
        int parkedBikes = isLocations ? static_cast<int>(row["Parked Bikes"]) : 0;
        Util::showMessage(isLocations
            ? ("[ERROR] Cannot delete location '" + entityName + "':\n"
               + (parkedBikes > 0
                   ? ("There are currently " + to_string(parkedBikes) + " bike(s) parked at this location.\nPlease move or reassign those bikes before deleting this location.")
                   : ("There are still " + to_string(totalBikes) + " bike record(s) referencing this location (in use, stolen, or disposed).")))
            : ("[ERROR] Cannot delete model '" + entityName + "':\n"
               "There are " + to_string(totalBikes) + " bike record(s) (including disposed/stolen) referencing this model.\n"
               "Models with existing bike records are preserved to protect fleet and rental history."));
        return false;
    }

    if (!Util::confirm(string("Delete ") + entity.label + ": " + entityName,
            isLocations ? "" : "WARNING: Deleting this model will also permanently remove its rate history.\n",
            string("Are you sure you want to delete ") + entity.label + " '" + entityName
            + "' (ID #" + to_string(entityID) + ")? (y/n): ", 55, '-', false)) return false;
    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) return false;
    bool deleted = false;
    if (!Util::runQuery(deleted, "Delete failed", Query::deleteCatalogEntity, db, entity.table, entityID)) return false;
    Util::showMessage(deleted
        ? (string("[SUCCESS] ") + entity.label + " '" + entityName + "' deleted successfully!")
        : (string("[ERROR] Cannot delete ") + entity.label + " '" + entityName + "' (referenced by existing bikes or already deleted)."));
    return true;
}

int BikeManagement::selectLocation(Database& db, string& locationName, const string& header,
                                   bool requireFreeSlot, int* availableSlots) {
    mysqlpp::StoreQueryResult result;
    bool needsRefresh = true;

    while (true) {
        Util::PageChoice page = Util::paginate(
            needsRefresh, result,
            { header, "Select Location", 6,
              "No campus locations currently configured in the system.", false, false, "Add", true },
            Query::getStationsWithCounts, db);
        if (page.id <= 0 || page.rowIndex < 0) return 0;

        locationName = string(result[page.rowIndex]["Location Name"]);
        int freeSlots = static_cast<int>(result[page.rowIndex]["Free Slots"]);
        if (requireFreeSlot && freeSlots <= 0) {
            Util::showMessage("[ERROR] Location '" + locationName + "' has no free docking slots.\nPlease choose another location.");
            needsRefresh = true;
            continue;
        }
        if (availableSlots != nullptr) *availableSlots = freeSlots;
        return page.id;
    }
}

void BikeManagement::manageCatalog(bool isLocations) {
    const CatalogEntity& entity = CATALOG_ENTITIES[isLocations ? 1 : 0];
    bool isAdmin = (currentRole == 'A');
    mysqlpp::StoreQueryResult result;
    bool needsRefresh = true;
    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
        Util::PageChoice page = Util::paginate(
            needsRefresh, result,
            { isLocations ? (isAdmin ? "MANAGE LOCATIONS" : "CAMPUS LOCATIONS") : (isAdmin ? "MANAGE MODELS" : "BIKE MODELS"),
              isAdmin ? "Update" : "View", isLocations ? 6 : 4,
              isLocations ? (isAdmin ? "No campus locations configured. Press [A] to add a location."
                                     : "No campus locations currently configured in the system.")
                          : (isAdmin ? "No bike models in the system. Press [A] to add a model."
                                     : "No bike models currently in the system."),
              isAdmin, isAdmin },
            isLocations ? Query::getStationsWithCounts : Query::getModelsWithRates, db);
        if (page.action == Util::PAGE_CANCEL) return;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
        if (page.action == Util::PAGE_ADD) {
            string entityName;
            if (!promptEntityName(db, isLocations ? "Add New Campus Location" : "Add New Bike Model", entity, entityName)) continue;
            int newEntityID = 0;
            if (isLocations) {
                int capacity = 0;
                if (Util::promptNumber("Enter Docking Capacity (1-10000, or 0 to cancel): ",
                                       capacity, 1, 10000, "Capacity must be between 1 and 10000.") &&
                    Util::verifySession(Query::isSessionValid, db, currentUserID, 'A') &&
                    Util::runQuery(newEntityID, "Failed to add location", Query::addLocation, db, entityName, capacity)) {
                    Util::showCard("Campus Location Added",
                        "[SUCCESS] Location '" + entityName + "' (ID #" + to_string(newEntityID) + ") added successfully!\n"
                        "Docking Bay Capacity: " + to_string(capacity) + " bike(s)\n");
                    needsRefresh = true;
                }
            } else {
                double hourlyRate = 0.0;
                if (Util::promptNumber("Enter Initial Hourly Rate in RM (e.g., 3.50, or 0 to cancel): ",
                                       hourlyRate, 0.01, 999.99, "Hourly rate must be between RM 0.01 and RM 999.99.") &&
                    Util::verifySession(Query::isSessionValid, db, currentUserID, 'A') &&
                    Util::runQuery(newEntityID, "Failed to add model", addModelWithRate, db, entityName, hourlyRate)) {
                    Util::showCard("Bike Model Added",
                        "[SUCCESS] Bike Model '" + entityName + "' (ID #" + to_string(newEntityID) + ") added successfully!\n"
                        "Initial Rate: RM " + Util::formatNumber(hourlyRate) + " / hour (Active)\n");
                    needsRefresh = true;
                }
            }
            continue;
        }
        if (page.id <= 0 || page.rowIndex < 0) continue;
        if (page.action == Util::PAGE_DELETE) {
            if (deleteCatalogItem(db, currentUserID, result, page.rowIndex, isLocations)) needsRefresh = true;
            continue;
        }

        bool itemNeedsRefresh = false;
        while (true) {
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
            if (itemNeedsRefresh) {
                int status = refreshCatalogRow(db, result, page.id, page.rowIndex, isLocations);
                if (status != 1) { if (status < 0) needsRefresh = true; break; }
                itemNeedsRefresh = false;
            }

            const mysqlpp::Row& row = result[page.rowIndex];
            string entityName = string(row[1]);
            const Util::MenuItem items[] = {
                { isLocations ? "View Bikes at Location" : (isAdmin ? "Update Model Name" : ""), isLocations ? 3 : 1 },
                { isAdmin ? (isLocations ? "Update Location Name" : "Update Hourly Rate") : "", isLocations ? 1 : 2 },
                { isLocations ? (isAdmin ? "Update Capacity" : "") : "View Rate History", isLocations ? 2 : 3 },
                { isAdmin ? (string("Delete ") + entity.label) : "", 4 },
                { string("Return to ") + entity.label + " List", 5 }
            };

            int choice = Util::selectMenu(
                string("Selected ") + entity.label + ": " + entityName, items, isLocations ? 65 : 62,
                isLocations
                    ? ("  Location ID:   #" + to_string(page.id) + "\n"
                       "  Location Name: " + entityName + "\n"
                       "  Dock Capacity: " + string(row["Capacity"]) + " bike(s)\n"
                       "  Parked Bikes:  " + string(row["Parked Bikes"]) + " bike(s)\n"
                       "  Free Slots:    " + string(row["Free Slots"]) + " slot(s)\n")
                    : ("  Model ID:       #" + to_string(page.id) + "\n"
                       "  Model Name:     " + entityName + "\n"
                       "  Current Rate:   RM " + Util::formatNumber(static_cast<double>(row["HourlyRate"])) + " / hour\n"
                       "  Effective Date: " + (row["StartDate"].is_null() ? "N/A" : string(row["StartDate"])) + "\n"));
            if (choice == 5) break;
            if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;

            bool updated = false;
            if (choice == 1) {
                string newName;
                if (promptEntityName(db, string("Update ") + entity.label + " Name", entity, newName, page.id, entityName) &&
                    Util::verifySession(Query::isSessionValid, db, currentUserID, 'A') &&
                    Util::runQuery(updated, "Update failed", Query::updateField, db, entity.table, page.id, entity.nameColumn, newName, "")) {
                    Util::showMessage(updated
                        ? (string("[SUCCESS] ") + entity.label + " name updated to '" + newName + "'!")
                        : (string("[ERROR] ") + entity.label + " #" + to_string(page.id) + " no longer exists."));
                    itemNeedsRefresh = true;
                }
            } else if (choice == 2) {
                if (isLocations) {
                    int capacity = static_cast<int>(row["Capacity"]), parkedBikes = static_cast<int>(row["Parked Bikes"]);
                    int minCapacity = (parkedBikes > 1) ? parkedBikes : 1, maxCapacity = (parkedBikes > 10000) ? parkedBikes : 10000, newCapacity = 0;
                    Util::printHeader("Update Docking Capacity", 55, '-',
                        "Location: " + entityName + "\nCurrent Capacity: " + to_string(capacity)
                        + " bike(s) (" + to_string(parkedBikes) + " currently parked)\n\n");
                    if (Util::promptNumber("Enter new Capacity (" + to_string(minCapacity) + "-" + to_string(maxCapacity) + ", or 0 to cancel): ",
                                           newCapacity, minCapacity, maxCapacity,
                                           "Capacity must be between " + to_string(minCapacity) + " and " + to_string(maxCapacity) + " bike(s).") &&
                        newCapacity != capacity &&
                        Util::verifySession(Query::isSessionValid, db, currentUserID, 'A') &&
                        Util::runQuery(capacity, "Update failed", Query::updateLocationCapacity, db, page.id, newCapacity)) {
                        Util::showMessage(capacity > 0
                            ? ("[SUCCESS] Capacity updated to " + to_string(newCapacity) + " bikes!")
                            : (capacity < 0
                                ? "[ERROR] Cannot set capacity below the number of currently parked bikes."
                                : ("[ERROR] Location #" + to_string(page.id) + " no longer exists.")));
                        itemNeedsRefresh = true;
                    }
                } else {
                    double currentRate = static_cast<double>(row["HourlyRate"]), newRate = 0.0;
                    Util::printHeader("Update Hourly Rate", 55, '-',
                        "Current Rate: RM " + Util::formatNumber(currentRate) + " / hour\n\n");
                    if (Util::promptNumber("Enter new Hourly Rate in RM (e.g. 6.00, or 0 to cancel): ",
                                           newRate, 0.01, 999.99, "Hourly rate must be between RM 0.01 and RM 999.99.") &&
                        newRate != currentRate &&
                        Util::verifySession(Query::isSessionValid, db, currentUserID, 'A') &&
                        Util::runQuery(updated, "Rate update failed", Query::updatePricingHistory, db, page.id, newRate)) {
                        Util::showMessage(updated
                            ? ("[SUCCESS] Hourly rate updated to RM " + Util::formatNumber(newRate) + " / hour!")
                            : ("[ERROR] Model #" + to_string(page.id) + " no longer exists."));
                        itemNeedsRefresh = true;
                    }
                }
            } else if (choice == 3) {
                mysqlpp::StoreQueryResult subList;
                if (isLocations) {
                    Util::paginate(subList, { "Bikes at " + entityName, "", 0, "No bikes currently parked at this location." },
                                   Query::getStationBikes, db, page.id, false);
                    itemNeedsRefresh = true;
                } else {
                    Util::paginate(subList, { "Rate History: " + entityName, "", 0, "No rate history found." },
                                   Query::getPricingHistory, db, page.id);
                }
            } else if (choice == 4 && deleteCatalogItem(db, currentUserID, result, page.rowIndex, isLocations)) {
                needsRefresh = true;
                break;
            }
        }
    }
}
