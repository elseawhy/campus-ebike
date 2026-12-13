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

template <typename QueryFunc, typename InspectFunc>
static bool inspectCatalogRow(mysqlpp::StoreQueryResult& result, int selectedID, int rowIndex,
                              const char* entityLabel, QueryFunc&& queryFunc, InspectFunc&& onInspect) {
    bool needsRefresh = false;
    bool anyMutated = false;
    while (true) {
        if (needsRefresh) {
            if (!Util::runQuery(result, "Query failed", queryFunc)) break;
            needsRefresh = false;
            rowIndex = -1;
            for (int index = 0, count = static_cast<int>(result.size()); index < count && rowIndex < 0; ++index) {
                if (static_cast<int>(result[index][0]) == selectedID) rowIndex = index;
            }
            if (rowIndex < 0) {
                Util::showMessage(string("[ERROR] ") + entityLabel + " ID #" + to_string(selectedID) + " no longer exists.");
                return true;
            }
        }
        bool keepInspecting = onInspect(result[rowIndex], selectedID, needsRefresh);
        if (needsRefresh) anyMutated = true;
        if (!keepInspecting) break;
    }
    return anyMutated;
}

static bool promptUniqueName(Database& db, const string& headerTitle, const CatalogEntity& entity, string& outName) {
    Util::printHeader(headerTitle, 55, '=');
    outName = Util::readLine(string("Enter ") + entity.label + " Name (or 0 to cancel): ");
    if (outName.empty() || outName == "0") return false;
    if (outName.length() > 50) {
        Util::showMessage(string("[ERROR] ") + entity.label + " name must be at most 50 characters.");
        return false;
    }

    bool alreadyExists = false;
    if (!Util::runQuery(alreadyExists, "Query failed", Query::recordExists, db, entity.table, entity.nameColumn, outName, 0)) return false;
    if (alreadyExists) {
        Util::showMessage(string("[ERROR] A ") + entity.label + " named '" + outName + "' already exists in the system.");
        return false;
    }
    return true;
}

static bool renameCatalogEntity(Database& db, int entityID, const CatalogEntity& entity, const string& currentName) {
    string newName = Util::promptTextUpdate(
        string("Update ") + entity.label + " Name", "Name", currentName,
        string("Enter new ") + entity.label + " Name (or 0 to cancel): ", true);
    if (newName.empty()) return false;
    if (newName.length() > 50) {
        Util::showMessage(string("[ERROR] ") + entity.label + " name must be at most 50 characters.");
        return false;
    }

    bool updated = false;
    Util::runQuery("Update failed", [&]() {
        if (Query::recordExists(db, entity.table, entity.nameColumn, newName, entityID)) {
            Util::showMessage(string("[ERROR] A ") + entity.label + " named '" + newName + "' already exists.");
            return;
        }
        Query::updateField(db, entity.table, entityID, entity.nameColumn, newName);
        Util::showMessage(string("[SUCCESS] ") + entity.label + " name updated to '" + newName + "'!");
        updated = true;
    });
    return updated;
}

static bool confirmDeleteEntity(Database& db, const CatalogEntity& entity, int entityID,
                                const string& entityName, const char* warning = nullptr) {
    Util::printHeader(string("Delete ") + entity.label + ": " + entityName, 55, '-');
    if (warning != nullptr) cout << warning << "\n";
    if (!Util::confirm(string("Are you sure you want to delete ") + entity.label + " '" + entityName
                       + "' (ID #" + to_string(entityID) + ")? (y/n): ")) {
        return false;
    }
    if (!Util::runQuery("Delete failed", Query::deleteByID, db, entity.table, entityID)) return false;
    Util::showMessage(string("[SUCCESS] ") + entity.label + " '" + entityName + "' deleted successfully!");
    return true;
}

// --- Bike Models ---

static bool deleteModelPrompt(Database& db, const mysqlpp::Row& row) {
    string modelName = string(row["Model Name"]);
    int totalBikes = static_cast<int>(row["TotalBikes"]);
    if (totalBikes > 0) {
        Util::showMessage("[ERROR] Cannot delete model '" + modelName + "':\n"
                          "There are currently " + to_string(totalBikes) + " bike(s) registered under this model.\n"
                          "Please delete or reassign those bikes before deleting this model.");
        return false;
    }
    return confirmDeleteEntity(db, MODEL_ENTITY, static_cast<int>(row["Model ID"]), modelName,
                               "WARNING: Deleting this model will also permanently remove its rate history.");
}

void BikeManagement::manageModels() {
    bool isAdmin = (currentRole == 'A');
    auto queryFunc = [&]() { return Query::getModelsWithRates(db); };
    Util::runCrudLoop(
        { isAdmin ? "MANAGE MODELS" : "BIKE MODELS", isAdmin ? "Update" : "View", 4,
          isAdmin ? "No bike models in the system. Press [A] to add a model." : "No bike models currently in the system.",
          isAdmin, isAdmin },
        queryFunc,
        [&]() {
            string modelName;
            if (!promptUniqueName(db, "Add New Bike Model", MODEL_ENTITY, modelName)) return false;
            double hourlyRate = Util::getInput<double>("Enter Initial Hourly Rate in RM (e.g., 3.50, or 0 to cancel): ");
            if (hourlyRate <= 0.0) return false;
            if (hourlyRate > 999.99) {
                Util::showMessage("[ERROR] Hourly rate cannot exceed RM 999.99.");
                return false;
            }
            int newModelID = 0;
            if (!Util::runQuery(newModelID, "Failed to add model", Query::addModelWithRate, db, modelName, hourlyRate)) return false;
            Util::showCard("Bike Model Added",
                "[SUCCESS] Bike Model '" + modelName + "' (ID #" + to_string(newModelID) + ") added successfully!\n"
                "Initial Rate: RM " + Util::formatNumber(hourlyRate) + " / hour (Active)\n");
            return true;
        },
        [&](const mysqlpp::StoreQueryResult& result, const Util::PageChoice& page) {
            return deleteModelPrompt(db, result[page.rowIndex]);
        },
        [&](mysqlpp::StoreQueryResult& result, const Util::PageChoice& page) {
            return inspectCatalogRow(result, page.id, page.rowIndex, MODEL_ENTITY.label, queryFunc,
                [&](const mysqlpp::Row& row, int selectedID, bool& needsRefresh) {
                    string modelName = string(row["Model Name"]);
                    double currentRate = static_cast<double>(row["HourlyRate"]);

                    string info = "  Model ID:       #" + to_string(selectedID) + "\n"
                                + "  Model Name:     " + modelName + "\n"
                                + "  Current Rate:   RM " + Util::formatNumber(currentRate) + " / hour\n"
                                + "  Effective Date: " + (row["StartDate"].is_null() ? "N/A" : string(row["StartDate"])) + "\n";

                    const Util::MenuItem items[] = {
                        { isAdmin ? "Update Model Name" : "", 1 },
                        { isAdmin ? "Update Hourly Rate" : "", 2 },
                        { "View Rate History", 3 },
                        { isAdmin ? "Delete Model" : "", 4 },
                        { "Return to Model List", 5 }
                    };

                    int choice = Util::selectMenu("Selected Model: " + modelName, items, 62, info);
                    if (choice == 5) return false;
                    if (choice == 1) {
                        if (renameCatalogEntity(db, selectedID, MODEL_ENTITY, modelName)) needsRefresh = true;
                    } else if (choice == 2) {
                        Util::printHeader("Update Hourly Rate", 55, '-');
                        cout << "Current Rate: RM " << Util::formatNumber(currentRate) << " / hour\n\n";
                        double newRate = Util::getInput<double>("Enter new Hourly Rate in RM (e.g. 6.00, or 0 to cancel): ");
                        if (newRate <= 0.0 || newRate == currentRate) return true;
                        if (newRate > 999.99) {
                            Util::showMessage("[ERROR] Hourly rate cannot exceed RM 999.99.");
                        } else if (Util::runQuery("Rate update failed", Query::updateHourlyRate, db, selectedID, newRate)) {
                            Util::showMessage("[SUCCESS] Hourly rate updated to RM " + Util::formatNumber(newRate) + " / hour!");
                            needsRefresh = true;
                        }
                    } else if (choice == 3) {
                        mysqlpp::StoreQueryResult history;
                        Util::paginate(history, { "Rate History: " + modelName, "", 0, "No rate history found." },
                                       Query::getRateHistory, db, selectedID);
                    } else if (choice == 4 && deleteModelPrompt(db, row)) {
                        needsRefresh = true;
                        return false;
                    }
                    return true;
                });
        });
}

// --- Campus Locations ---

static bool deleteLocationPrompt(Database& db, const mysqlpp::Row& row) {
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
    return confirmDeleteEntity(db, LOCATION_ENTITY, static_cast<int>(row["Location ID"]), locationName);
}

int BikeManagement::selectLocation(Database& db, string& locationName, const string& header,
                                   bool requireFreeSlot, int* availableSlots) {
    mysqlpp::StoreQueryResult result;
    if (!Util::fetchResult(result, "No campus locations currently configured in the system.",
                           Query::getStationsWithCounts, db)) {
        return 0;
    }

    while (true) {
        Util::PageChoice page = Util::paginate(
            result, { header, "Select Location", 6, "", false, false, "Add", true });
        if (page.id <= 0 || page.rowIndex < 0) return 0;

        string name = string(result[page.rowIndex]["Location Name"]);
        int freeSlots = static_cast<int>(result[page.rowIndex]["Free Slots"]);
        if (requireFreeSlot && freeSlots <= 0) {
            Util::showMessage("[ERROR] Location '" + name + "' has no free docking slots.\nPlease choose another location.");
            continue;
        }

        locationName = name;
        if (availableSlots != nullptr) *availableSlots = freeSlots;
        return page.id;
    }
}

void BikeManagement::manageLocations() {
    bool isAdmin = (currentRole == 'A');
    auto queryFunc = [&]() { return Query::getStationsWithCounts(db); };
    Util::runCrudLoop(
        { isAdmin ? "MANAGE LOCATIONS" : "CAMPUS LOCATIONS", isAdmin ? "Update" : "View", 6,
          isAdmin ? "No campus locations configured. Press [A] to add a location."
                  : "No campus locations currently configured in the system.",
          isAdmin, isAdmin },
        queryFunc,
        [&]() {
            string locationName;
            if (!promptUniqueName(db, "Add New Campus Location", LOCATION_ENTITY, locationName)) return false;
            int capacity = Util::getInput("Enter Docking Capacity (e.g. 20, or 0 to cancel): ");
            int newLocationID = 0;
            if (capacity <= 0 || !Util::runQuery(newLocationID, "Failed to add location", Query::addLocation, db, locationName, capacity)) return false;
            Util::showCard("Campus Location Added",
                "[SUCCESS] Location '" + locationName + "' (ID #" + to_string(newLocationID) + ") added successfully!\n"
                "Docking Bay Capacity: " + to_string(capacity) + " bike(s)\n");
            return true;
        },
        [&](const mysqlpp::StoreQueryResult& result, const Util::PageChoice& page) {
            return deleteLocationPrompt(db, result[page.rowIndex]);
        },
        [&](mysqlpp::StoreQueryResult& result, const Util::PageChoice& page) {
            return inspectCatalogRow(result, page.id, page.rowIndex, LOCATION_ENTITY.label, queryFunc,
                [&](const mysqlpp::Row& row, int selectedID, bool& needsRefresh) {
                    string locationName = string(row["Location Name"]);
                    int capacity = static_cast<int>(row["Capacity"]);
                    int parkedBikes = static_cast<int>(row["Parked Bikes"]);

                    string info = "  Location ID:   #" + to_string(selectedID) + "\n"
                                + "  Location Name: " + locationName + "\n"
                                + "  Dock Capacity: " + to_string(capacity) + " bike(s)\n"
                                + "  Parked Bikes:  " + to_string(parkedBikes) + " bike(s)\n"
                                + "  Free Slots:    " + string(row["Free Slots"]) + " slot(s)\n";

                    const Util::MenuItem items[] = {
                        { "View Bikes at Location", 1 },
                        { isAdmin ? "Update Location Name" : "", 2 },
                        { isAdmin ? "Update Capacity" : "", 3 },
                        { isAdmin ? "Delete Location" : "", 4 },
                        { "Return to Location List", 5 }
                    };

                    int choice = Util::selectMenu("Selected Location: " + locationName, items, 65, info);
                    if (choice == 5) return false;
                    if (choice == 1) {
                        mysqlpp::StoreQueryResult bikes;
                        Util::paginate(bikes, { "Bikes at " + locationName, "", 0, "No bikes currently parked at this location." },
                                       Query::getStationBikes, db, selectedID, false);
                    } else if (choice == 2) {
                        if (renameCatalogEntity(db, selectedID, LOCATION_ENTITY, locationName)) needsRefresh = true;
                    } else if (choice == 3) {
                        Util::printHeader("Update Docking Capacity", 55, '-');
                        cout << "Location: " << locationName << "\n"
                             << "Current Capacity: " << capacity << " bike(s) (" << parkedBikes << " currently parked)\n\n";
                        int minCapacity = (parkedBikes > 1) ? parkedBikes : 1;
                        int newCapacity = Util::getInput("Enter new Capacity (minimum " + to_string(minCapacity) + ", or 0 to cancel): ");
                        if (newCapacity <= 0 || newCapacity == capacity) return true;
                        if (newCapacity < parkedBikes) {
                            Util::showMessage("[ERROR] Cannot set capacity to " + to_string(newCapacity) + ".\n"
                                              "There are currently " + to_string(parkedBikes) + " bikes parked at this location.\n"
                                              "Please reassign or move those bikes before reducing capacity.");
                        } else if (Util::runQuery("Update failed", Query::updateField<int>, db, "LOCATION", selectedID, "Capacity", newCapacity)) {
                            Util::showMessage("[SUCCESS] Capacity updated to " + to_string(newCapacity) + " bikes!");
                            needsRefresh = true;
                        }
                    } else if (choice == 4 && deleteLocationPrompt(db, row)) {
                        needsRefresh = true;
                        return false;
                    }
                    return true;
                });
        });
}
