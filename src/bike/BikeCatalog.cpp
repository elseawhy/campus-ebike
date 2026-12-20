#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

// --- Shared Catalog Helpers ---

struct CatalogEntity {
    const char* label;
    const char* table;
    const char* nameColumn;
};

static const CatalogEntity CATALOG_ENTITIES[2] = {
    { "Model",    "MODEL",    "ModelName" },
    { "Location", "LOCATION", "LocationName" }
};

static int refreshCatalogRow(Database& db, mysqlpp::StoreQueryResult& result, int selectedID,
                             int& rowIndex, bool isLocations) {
    if (!Util::runQuery(result, "Query failed",
                        isLocations ? Query::getStationsWithCounts : Query::getModelsWithRates, db)) {
        return -1;
    }
    for (int index = 0, count = static_cast<int>(result.size()); index < count; ++index) {
        if (static_cast<int>(result[index][0]) == selectedID) {
            rowIndex = index;
            return 1;
        }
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
                        db, entity.table, entity.nameColumn, outName, excludeID)) {
        return false;
    }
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
        if (isLocations) {
            int parkedBikes = static_cast<int>(row["Parked Bikes"]);
            Util::showMessage("[ERROR] Cannot delete location '" + entityName + "':\n"
                + (parkedBikes > 0
                    ? ("There are currently " + to_string(parkedBikes) + " bike(s) parked at this location.\nPlease move or reassign those bikes before deleting this location.")
                    : ("There are still " + to_string(totalBikes) + " bike record(s) referencing this location (in use, stolen, or disposed).")));
        } else {
            Util::showMessage("[ERROR] Cannot delete model '" + entityName + "':\n"
                              "There are " + to_string(totalBikes) + " bike record(s) (including disposed/stolen) referencing this model.\n"
                              "Models with existing bike records are preserved to protect fleet and rental history.");
        }
        return false;
    }

    Util::printHeader(string("Delete ") + entity.label + ": " + entityName, 55, '-');
    if (!isLocations) cout << "WARNING: Deleting this model will also permanently remove its rate history.\n";
    if (!Util::confirm(string("Are you sure you want to delete ") + entity.label + " '" + entityName
                       + "' (ID #" + to_string(entityID) + ")? (y/n): ")) {
        return false;
    }
    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) return false;
    bool deleted = false;
    if (!Util::runQuery(deleted, "Delete failed", Query::deleteCatalogEntity, db, entity.table, entityID)) return false;
    Util::showMessage(deleted
        ? (string("[SUCCESS] ") + entity.label + " '" + entityName + "' deleted successfully!")
        : (string("[ERROR] Cannot delete ") + entity.label + " '" + entityName + "' (referenced by existing bikes or already deleted)."));
    return true;
}

static bool inspectCatalogItem(Database& db, mysqlpp::StoreQueryResult& result, int selectedID,
                               int rowIndex, bool isAdmin, int currentUserID, bool isLocations) {
    const CatalogEntity& entity = CATALOG_ENTITIES[isLocations ? 1 : 0];
    char requiredRole = isAdmin ? 'A' : 'E';
    bool needsRefresh = false;

    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return false;
        if (needsRefresh) {
            int status = refreshCatalogRow(db, result, selectedID, rowIndex, isLocations);
            if (status != 1) return status < 0;
            needsRefresh = false;
        }

        const mysqlpp::Row& row = result[rowIndex];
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
                ? ("  Location ID:   #" + to_string(selectedID) + "\n"
                   "  Location Name: " + entityName + "\n"
                   "  Dock Capacity: " + string(row["Capacity"]) + " bike(s)\n"
                   "  Parked Bikes:  " + string(row["Parked Bikes"]) + " bike(s)\n"
                   "  Free Slots:    " + string(row["Free Slots"]) + " slot(s)\n")
                : ("  Model ID:       #" + to_string(selectedID) + "\n"
                   "  Model Name:     " + entityName + "\n"
                   "  Current Rate:   RM " + Util::formatNumber(static_cast<double>(row["HourlyRate"])) + " / hour\n"
                   "  Effective Date: " + (row["StartDate"].is_null() ? "N/A" : string(row["StartDate"])) + "\n"));
        if (choice == 5) return false;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return false;

        if (choice == 1) {
            string newName;
            bool updated = false;
            if (promptEntityName(db, string("Update ") + entity.label + " Name", entity, newName, selectedID, entityName) &&
                Util::verifySession(Query::isSessionValid, db, currentUserID, 'A') &&
                Util::runQuery(updated, "Update failed", Query::updateField, db, entity.table, selectedID, entity.nameColumn, newName, false)) {
                Util::showMessage(updated
                    ? (string("[SUCCESS] ") + entity.label + " name updated to '" + newName + "'!")
                    : (string("[ERROR] ") + entity.label + " #" + to_string(selectedID) + " no longer exists."));
                needsRefresh = true;
            }
        } else if (choice == 2) {
            if (isLocations) {
                int capacity = static_cast<int>(row["Capacity"]);
                int parkedBikes = static_cast<int>(row["Parked Bikes"]);
                Util::printHeader("Update Docking Capacity", 55, '-');
                cout << "Location: " << entityName << "\n"
                     << "Current Capacity: " << capacity << " bike(s) (" << parkedBikes << " currently parked)\n\n";
                int minCapacity = (parkedBikes > 1) ? parkedBikes : 1;
                int maxCapacity = (parkedBikes > 10000) ? parkedBikes : 10000;
                int newCapacity = 0;
                int capacityStatus = 0;
                if (Util::promptNumber("Enter new Capacity (" + to_string(minCapacity) + "-" + to_string(maxCapacity) + ", or 0 to cancel): ",
                                       newCapacity, minCapacity, maxCapacity,
                                       "Capacity must be between " + to_string(minCapacity) + " and " + to_string(maxCapacity) + " bike(s).") &&
                    newCapacity != capacity &&
                    Util::verifySession(Query::isSessionValid, db, currentUserID, 'A') &&
                    Util::runQuery(capacityStatus, "Update failed", Query::updateLocationCapacity, db, selectedID, newCapacity)) {
                    Util::showMessage(capacityStatus > 0
                        ? ("[SUCCESS] Capacity updated to " + to_string(newCapacity) + " bikes!")
                        : (capacityStatus < 0
                            ? "[ERROR] Cannot set capacity below the number of currently parked bikes."
                            : ("[ERROR] Location #" + to_string(selectedID) + " no longer exists.")));
                    needsRefresh = true;
                }
            } else {
                double currentRate = static_cast<double>(row["HourlyRate"]);
                Util::printHeader("Update Hourly Rate", 55, '-');
                cout << "Current Rate: RM " << Util::formatNumber(currentRate) << " / hour\n\n";
                double newRate = 0.0;
                if (Util::promptNumber("Enter new Hourly Rate in RM (e.g. 6.00, or 0 to cancel): ",
                                       newRate, 0.01, 999.99, "Hourly rate must be between RM 0.01 and RM 999.99.")) {
                    newRate = Util::roundTwoDecimals(newRate);
                    if (newRate != currentRate) {
                        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) return false;
                        bool updated = false;
                        if (Util::runQuery(updated, "Rate update failed", Query::updateHourlyRate, db, selectedID, newRate)) {
                            Util::showMessage(updated
                                ? ("[SUCCESS] Hourly rate updated to RM " + Util::formatNumber(newRate) + " / hour!")
                                : ("[ERROR] Model #" + to_string(selectedID) + " no longer exists."));
                            needsRefresh = true;
                        }
                    }
                }
            }
        } else if (choice == 3) {
            mysqlpp::StoreQueryResult subList;
            if (isLocations) {
                Util::paginate(subList, { "Bikes at " + entityName, "", 0, "No bikes currently parked at this location." },
                               Query::getStationBikes, db, selectedID, false);
                needsRefresh = true;
            } else {
                Util::paginate(subList, { "Rate History: " + entityName, "", 0, "No rate history found." },
                               Query::getRateHistory, db, selectedID);
            }
        } else if (choice == 4 && deleteCatalogItem(db, currentUserID, result, rowIndex, isLocations)) {
            return true;
        }
    }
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

        string name = string(result[page.rowIndex]["Location Name"]);
        int freeSlots = static_cast<int>(result[page.rowIndex]["Free Slots"]);
        if (requireFreeSlot && freeSlots <= 0) {
            Util::showMessage("[ERROR] Location '" + name + "' has no free docking slots.\nPlease choose another location.");
            needsRefresh = true;
            continue;
        }

        locationName = name;
        if (availableSlots != nullptr) *availableSlots = freeSlots;
        return page.id;
    }
}

void BikeManagement::manageCatalog(bool isLocations) {
    bool isAdmin = (currentRole == 'A');
    mysqlpp::StoreQueryResult result;
    bool needsRefresh = true;
    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
        Util::PageChoice page = Util::paginate(
            needsRefresh, result,
            isLocations
                ? Util::PageConfig{ isAdmin ? "MANAGE LOCATIONS" : "CAMPUS LOCATIONS", isAdmin ? "Update" : "View", 6,
                                    isAdmin ? "No campus locations configured. Press [A] to add a location."
                                            : "No campus locations currently configured in the system.", isAdmin, isAdmin }
                : Util::PageConfig{ isAdmin ? "MANAGE MODELS" : "BIKE MODELS", isAdmin ? "Update" : "View", 4,
                                    isAdmin ? "No bike models in the system. Press [A] to add a model."
                                            : "No bike models currently in the system.", isAdmin, isAdmin },
            isLocations ? Query::getStationsWithCounts : Query::getModelsWithRates, db);
        if (page.action == Util::PAGE_CANCEL) return;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
        if (page.action == Util::PAGE_ADD) {
            string entityName;
            if (!promptEntityName(db, isLocations ? "Add New Campus Location" : "Add New Bike Model",
                                  CATALOG_ENTITIES[isLocations ? 1 : 0], entityName)) {
                continue;
            }
            if (isLocations) {
                int capacity = 0;
                int newLocationID = 0;
                if (Util::promptNumber("Enter Docking Capacity (1-10000, or 0 to cancel): ",
                                       capacity, 1, 10000, "Capacity must be between 1 and 10000.") &&
                    Util::verifySession(Query::isSessionValid, db, currentUserID, 'A') &&
                    Util::runQuery(newLocationID, "Failed to add location", Query::addLocation, db, entityName, capacity)) {
                    Util::showCard("Campus Location Added",
                        "[SUCCESS] Location '" + entityName + "' (ID #" + to_string(newLocationID) + ") added successfully!\n"
                        "Docking Bay Capacity: " + to_string(capacity) + " bike(s)\n");
                    needsRefresh = true;
                }
            } else {
                double hourlyRate = 0.0;
                int newModelID = 0;
                if (Util::promptNumber("Enter Initial Hourly Rate in RM (e.g., 3.50, or 0 to cancel): ",
                                       hourlyRate, 0.01, 999.99, "Hourly rate must be between RM 0.01 and RM 999.99.")) {
                    hourlyRate = Util::roundTwoDecimals(hourlyRate);
                    if (Util::verifySession(Query::isSessionValid, db, currentUserID, 'A') &&
                        Util::runQuery(newModelID, "Failed to add model", Query::addModelWithRate, db, entityName, hourlyRate)) {
                        Util::showCard("Bike Model Added",
                            "[SUCCESS] Bike Model '" + entityName + "' (ID #" + to_string(newModelID) + ") added successfully!\n"
                            "Initial Rate: RM " + Util::formatNumber(hourlyRate) + " / hour (Active)\n");
                        needsRefresh = true;
                    }
                }
            }
            continue;
        }
        if (page.id <= 0 || page.rowIndex < 0) continue;
        if (page.action == Util::PAGE_DELETE) {
            if (deleteCatalogItem(db, currentUserID, result, page.rowIndex, isLocations)) needsRefresh = true;
        } else if (inspectCatalogItem(db, result, page.id, page.rowIndex, isAdmin, currentUserID, isLocations)) {
            needsRefresh = true;
        }
    }
}
