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

static const CatalogEntity MODEL_ENTITY    = { "Model",    "MODEL",    "ModelName" };
static const CatalogEntity LOCATION_ENTITY = { "Location", "LOCATION", "LocationName" };

static int refreshCatalogRow(Database& db, mysqlpp::StoreQueryResult& result, int selectedID,
                             int& rowIndex, const char* label,
                             mysqlpp::StoreQueryResult (*fetchAll)(Database&)) {
    if (!Util::runQuery(result, "Query failed", fetchAll, db)) return -1;
    for (int index = 0, count = static_cast<int>(result.size()); index < count; ++index) {
        if (static_cast<int>(result[index][0]) == selectedID) {
            rowIndex = index;
            return 1;
        }
    }
    Util::showMessage(string("[ERROR] ") + label + " ID #" + to_string(selectedID) + " no longer exists.");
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

static bool renameCatalogEntity(Database& db, int currentUserID, int entityID, const CatalogEntity& entity, const string& currentName) {
    string newName;
    bool updated = false;
    if (!promptEntityName(db, string("Update ") + entity.label + " Name", entity, newName, entityID, currentName) ||
        !Util::verifySession(Query::isSessionValid, db, currentUserID, 'A') ||
        !Util::runQuery(updated, "Update failed", Query::updateField, db, entity.table, entityID, entity.nameColumn, newName)) {
        return false;
    }
    Util::showMessage(updated
        ? (string("[SUCCESS] ") + entity.label + " name updated to '" + newName + "'!")
        : (string("[ERROR] ") + entity.label + " #" + to_string(entityID) + " no longer exists."));
    return true;
}

static bool confirmDeleteEntity(Database& db, int currentUserID, const CatalogEntity& entity, int entityID,
                                const string& entityName, const char* warning = nullptr) {
    Util::printHeader(string("Delete ") + entity.label + ": " + entityName, 55, '-');
    if (warning != nullptr) cout << warning << "\n";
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

// --- Bike Models ---

static bool refreshBlockedDeleteRow(Database& db, mysqlpp::StoreQueryResult& result, int& rowIndex,
                                    const char* label, mysqlpp::StoreQueryResult (*fetchAll)(Database&), int& outStatus) {
    if (static_cast<int>(result[rowIndex]["TotalBikes"]) <= 0) return false;
    outStatus = refreshCatalogRow(db, result, static_cast<int>(result[rowIndex][0]), rowIndex, label, fetchAll);
    return true;
}

static bool deleteModelPrompt(Database& db, int currentUserID, mysqlpp::StoreQueryResult& result, int& rowIndex) {
    int status = 1;
    if (refreshBlockedDeleteRow(db, result, rowIndex, "Model", Query::getModelsWithRates, status) && status <= 0) {
        return status == 0;
    }
    const mysqlpp::Row& row = result[rowIndex];
    string modelName = string(row["Model Name"]);
    int totalBikes = static_cast<int>(row["TotalBikes"]);
    if (totalBikes > 0) {
        Util::showMessage("[ERROR] Cannot delete model '" + modelName + "':\n"
                          "There are " + to_string(totalBikes) + " bike record(s) (including disposed/stolen) referencing this model.\n"
                          "Models with existing bike records are preserved to protect fleet and rental history.");
        return false;
    }
    return confirmDeleteEntity(db, currentUserID, MODEL_ENTITY, static_cast<int>(row["Model ID"]), modelName,
                               "WARNING: Deleting this model will also permanently remove its rate history.");
}

static bool addModelPrompt(Database& db, int currentUserID) {
    string modelName;
    double hourlyRate = 0.0;
    if (!promptEntityName(db, "Add New Bike Model", MODEL_ENTITY, modelName) ||
        !Util::promptNumber("Enter Initial Hourly Rate in RM (e.g., 3.50, or 0 to cancel): ",
                            hourlyRate, 0.01, 999.99, "Hourly rate must be between RM 0.01 and RM 999.99.")) {
        return false;
    }
    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) return false;
    hourlyRate = Util::roundTwoDecimals(hourlyRate);
    int newModelID = 0;
    if (!Util::runQuery(newModelID, "Failed to add model", Query::addModelWithRate, db, modelName, hourlyRate)) return false;
    Util::showCard("Bike Model Added",
        "[SUCCESS] Bike Model '" + modelName + "' (ID #" + to_string(newModelID) + ") added successfully!\n"
        "Initial Rate: RM " + Util::formatNumber(hourlyRate) + " / hour (Active)\n");
    return true;
}

static bool inspectModel(Database& db, mysqlpp::StoreQueryResult& result, int selectedID, int rowIndex, bool isAdmin, int currentUserID) {
    char requiredRole = isAdmin ? 'A' : 'E';
    bool needsRefresh = false;
    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return false;
        if (needsRefresh) {
            int status = refreshCatalogRow(db, result, selectedID, rowIndex, "Model", Query::getModelsWithRates);
            if (status != 1) return status < 0;
            needsRefresh = false;
        }

        const mysqlpp::Row& row = result[rowIndex];
        string modelName = string(row["Model Name"]);
        double currentRate = static_cast<double>(row["HourlyRate"]);

        const Util::MenuItem items[] = {
            { isAdmin ? "Update Model Name" : "", 1 },
            { isAdmin ? "Update Hourly Rate" : "", 2 },
            { "View Rate History", 3 },
            { isAdmin ? "Delete Model" : "", 4 },
            { "Return to Model List", 5 }
        };

        int choice = Util::selectMenu("Selected Model: " + modelName, items, 62,
            "  Model ID:       #" + to_string(selectedID) + "\n"
            "  Model Name:     " + modelName + "\n"
            "  Current Rate:   RM " + Util::formatNumber(currentRate) + " / hour\n"
            "  Effective Date: " + (row["StartDate"].is_null() ? "N/A" : string(row["StartDate"])) + "\n");
        if (choice == 5) return false;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return false;
        if (choice == 1) {
            if (renameCatalogEntity(db, currentUserID, selectedID, MODEL_ENTITY, modelName)) needsRefresh = true;
        } else if (choice == 2) {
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
        } else if (choice == 3) {
            mysqlpp::StoreQueryResult history;
            Util::paginate(history, { "Rate History: " + modelName, "", 0, "No rate history found." },
                           Query::getRateHistory, db, selectedID);
        } else if (choice == 4 && deleteModelPrompt(db, currentUserID, result, rowIndex)) {
            return true;
        }
    }
}

// --- Campus Locations ---

static bool deleteLocationPrompt(Database& db, int currentUserID, mysqlpp::StoreQueryResult& result, int& rowIndex) {
    int status = 1;
    if (refreshBlockedDeleteRow(db, result, rowIndex, "Location", Query::getStationsWithCounts, status) && status <= 0) {
        return status == 0;
    }
    const mysqlpp::Row& row = result[rowIndex];
    string locationName = string(row["Location Name"]);
    int parkedBikes = static_cast<int>(row["Parked Bikes"]);
    int totalBikes = static_cast<int>(row["TotalBikes"]);
    if (totalBikes > 0) {
        Util::showMessage("[ERROR] Cannot delete location '" + locationName + "':\n"
            + (parkedBikes > 0
                ? ("There are currently " + to_string(parkedBikes) + " bike(s) parked at this location.\nPlease move or reassign those bikes before deleting this location.")
                : ("There are still " + to_string(totalBikes) + " bike record(s) referencing this location (in use, stolen, or disposed).")));
        return false;
    }
    return confirmDeleteEntity(db, currentUserID, LOCATION_ENTITY, static_cast<int>(row["Location ID"]), locationName);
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

static bool addLocationPrompt(Database& db, int currentUserID) {
    string locationName;
    int capacity = 0;
    if (!promptEntityName(db, "Add New Campus Location", LOCATION_ENTITY, locationName) ||
        !Util::promptNumber("Enter Docking Capacity (1-10000, or 0 to cancel): ",
                            capacity, 1, 10000, "Capacity must be between 1 and 10000.")) {
        return false;
    }
    if (!Util::verifySession(Query::isSessionValid, db, currentUserID, 'A')) return false;
    int newLocationID = 0;
    if (!Util::runQuery(newLocationID, "Failed to add location", Query::addLocation, db, locationName, capacity)) return false;
    Util::showCard("Campus Location Added",
        "[SUCCESS] Location '" + locationName + "' (ID #" + to_string(newLocationID) + ") added successfully!\n"
        "Docking Bay Capacity: " + to_string(capacity) + " bike(s)\n");
    return true;
}

static bool inspectLocation(Database& db, mysqlpp::StoreQueryResult& result, int selectedID, int rowIndex, bool isAdmin, int currentUserID) {
    char requiredRole = isAdmin ? 'A' : 'E';
    bool needsRefresh = false;
    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return false;
        if (needsRefresh) {
            int status = refreshCatalogRow(db, result, selectedID, rowIndex, "Location", Query::getStationsWithCounts);
            if (status != 1) return status < 0;
            needsRefresh = false;
        }

        const mysqlpp::Row& row = result[rowIndex];
        string locationName = string(row["Location Name"]);
        int capacity = static_cast<int>(row["Capacity"]);
        int parkedBikes = static_cast<int>(row["Parked Bikes"]);

        const Util::MenuItem items[] = {
            { "View Bikes at Location", 1 },
            { isAdmin ? "Update Location Name" : "", 2 },
            { isAdmin ? "Update Capacity" : "", 3 },
            { isAdmin ? "Delete Location" : "", 4 },
            { "Return to Location List", 5 }
        };

        int choice = Util::selectMenu("Selected Location: " + locationName, items, 65,
            "  Location ID:   #" + to_string(selectedID) + "\n"
            "  Location Name: " + locationName + "\n"
            "  Dock Capacity: " + to_string(capacity) + " bike(s)\n"
            "  Parked Bikes:  " + to_string(parkedBikes) + " bike(s)\n"
            "  Free Slots:    " + string(row["Free Slots"]) + " slot(s)\n");
        if (choice == 5) return false;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, requiredRole)) return false;
        if (choice == 1) {
            mysqlpp::StoreQueryResult bikes;
            Util::paginate(bikes, { "Bikes at " + locationName, "", 0, "No bikes currently parked at this location." },
                           Query::getStationBikes, db, selectedID, false);
            needsRefresh = true;
        } else if (choice == 2) {
            if (renameCatalogEntity(db, currentUserID, selectedID, LOCATION_ENTITY, locationName)) needsRefresh = true;
        } else if (choice == 3) {
            Util::printHeader("Update Docking Capacity", 55, '-');
            cout << "Location: " << locationName << "\n"
                 << "Current Capacity: " << capacity << " bike(s) (" << parkedBikes << " currently parked)\n\n";
            int minCapacity = (parkedBikes > 1) ? parkedBikes : 1;
            int maxCapacity = (parkedBikes > 10000) ? parkedBikes : 10000;
            int newCapacity = 0;
            int capacityStatus = 0;
            if (Util::promptNumber("Enter new Capacity (" + to_string(minCapacity) + "-" + to_string(maxCapacity) + ", or 0 to cancel): ",
                                   newCapacity, minCapacity, maxCapacity,
                                   (parkedBikes > 1)
                                       ? ("Capacity must be between " + to_string(minCapacity) + " and " + to_string(maxCapacity) + " bike(s).")
                                       : "Capacity must be between 1 and 10000.") &&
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
        } else if (choice == 4 && deleteLocationPrompt(db, currentUserID, result, rowIndex)) {
            return true;
        }
    }
}

void BikeManagement::manageCatalog(bool isLocations) {
    struct CatalogSpec {
        mysqlpp::StoreQueryResult (*fetchAll)(Database&);
        bool (*addPrompt)(Database&, int);
        bool (*deletePrompt)(Database&, int, mysqlpp::StoreQueryResult&, int&);
        bool (*inspectItem)(Database&, mysqlpp::StoreQueryResult&, int, int, bool, int);
        const char* adminTitle;
        const char* userTitle;
        int columns;
        const char* adminEmpty;
        const char* userEmpty;
    };
    static const CatalogSpec specs[] = {
        { Query::getModelsWithRates, addModelPrompt, deleteModelPrompt, inspectModel,
          "MANAGE MODELS", "BIKE MODELS", 4,
          "No bike models in the system. Press [A] to add a model.",
          "No bike models currently in the system." },
        { Query::getStationsWithCounts, addLocationPrompt, deleteLocationPrompt, inspectLocation,
          "MANAGE LOCATIONS", "CAMPUS LOCATIONS", 6,
          "No campus locations configured. Press [A] to add a location.",
          "No campus locations currently configured in the system." }
    };

    const CatalogSpec& spec = specs[isLocations ? 1 : 0];
    bool isAdmin = (currentRole == 'A');
    mysqlpp::StoreQueryResult result;
    bool needsRefresh = true;
    while (true) {
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
        Util::PageChoice page = Util::paginate(
            needsRefresh, result,
            { isAdmin ? spec.adminTitle : spec.userTitle, isAdmin ? "Update" : "View", spec.columns,
              isAdmin ? spec.adminEmpty : spec.userEmpty, isAdmin, isAdmin },
            spec.fetchAll, db);
        if (page.action == Util::PAGE_CANCEL) return;
        if (!Util::verifySession(Query::isSessionValid, db, currentUserID, currentRole)) return;
        if (page.action == Util::PAGE_ADD) {
            if (spec.addPrompt(db, currentUserID)) needsRefresh = true;
            continue;
        }
        if (page.id <= 0 || page.rowIndex < 0) continue;
        if (page.action == Util::PAGE_DELETE) {
            int deleteRowIndex = page.rowIndex;
            if (spec.deletePrompt(db, currentUserID, result, deleteRowIndex)) needsRefresh = true;
        } else if (spec.inspectItem(db, result, page.id, page.rowIndex, isAdmin, currentUserID)) {
            needsRefresh = true;
        }
    }
}
