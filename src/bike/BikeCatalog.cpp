#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

// --- Shared Catalog Helpers ---

struct CatalogEntity {
    const char* label;
    const char* table;
    const char* idColumn;
    const char* nameColumn;
};

static const CatalogEntity MODEL_ENTITY    = { "Model",    "MODEL",    "ModelID",    "ModelName" };
static const CatalogEntity LOCATION_ENTITY = { "Location", "LOCATION", "LocationID", "LocationName" };

static bool promptUniqueName(Database& db, const string& headerTitle, const CatalogEntity& entity, string& outName) {
    Util::printHeader(headerTitle, 55, '=');
    outName = Util::readLine(string("Enter ") + entity.label + " Name (or 0 to cancel): ");
    if (outName.empty() || outName == "0") return false;

    bool alreadyExists = false;
    if (!Util::runQuery(alreadyExists, "Query failed", Query::recordExists, db, entity.table, entity.nameColumn, outName, "", 0)) return false;
    if (alreadyExists) {
        Util::showMessage(string("[ERROR] A ") + entity.label + " named '" + outName + "' already exists in the system.");
        return false;
    }
    return true;
}

static bool renameCatalogEntity(Database& db, int entityID, const CatalogEntity& entity,
                                const string& currentName, string& statusMessage) {
    Util::printHeader(string("Update ") + entity.label + " Name", 55, '-');
    cout << "Current Name: " << currentName << "\n\n";
    string newName = Util::readLine(string("Enter new ") + entity.label + " Name (or 0 to cancel): ");
    if (newName.empty() || newName == "0" || newName == currentName) {
        statusMessage = "No changes made.";
        return false;
    }

    try {
        if (Query::recordExists(db, entity.table, entity.nameColumn, newName)) {
            Util::showMessage(string("[ERROR] A ") + entity.label + " named '" + newName + "' already exists.");
            return false;
        }
        Query::updateField(db, entity.table, entity.idColumn, entityID, entity.nameColumn, newName);
        statusMessage = string("[SUCCESS] ") + entity.label + " name updated to '" + newName + "'!";
        return true;
    } catch (const mysqlpp::Exception& exception) {
        Util::showMessage(string("[ERROR] Update failed: ") + exception.what(), true);
        return false;
    }
}

static bool confirmDeleteEntity(Database& db, const CatalogEntity& entity, int entityID,
                                const string& entityName, const char* warning, string* statusMessage) {
    Util::printHeader(string("Delete ") + entity.label + ": " + entityName, 55, '-');
    if (warning != nullptr) cout << warning << "\n";
    if (!Util::confirm(string("Are you sure you want to delete ") + entity.label + " '" + entityName
                       + "' (ID #" + to_string(entityID) + ")? (y/n): ")) {
        if (statusMessage != nullptr) *statusMessage = "Deletion cancelled.";
        return false;
    }
    if (!Util::runQuery("Delete failed", Query::deleteByID, db, entity.table, entity.idColumn, entityID)) return false;
    Util::showMessage(string("[SUCCESS] ") + entity.label + " '" + entityName + "' deleted successfully!");
    return true;
}

// --- Bike Models ---

static bool deleteModelPrompt(Database& db, const mysqlpp::Row& row, string* statusMessage = nullptr) {
    string modelName = string(row["Model Name"]);
    int totalBikes = static_cast<int>(row["TotalBikes"]);
    if (totalBikes > 0) {
        Util::showMessage("[ERROR] Cannot delete model '" + modelName + "':\n"
                          "There are currently " + to_string(totalBikes) + " bike(s) registered under this model.\n"
                          "Please delete or reassign those bikes before deleting this model.");
        return false;
    }
    return confirmDeleteEntity(db, MODEL_ENTITY, static_cast<int>(row["Model ID"]), modelName,
                               "WARNING: Deleting this model will also permanently remove its rate history.", statusMessage);
}

void BikeManagement::manageModels() {
    bool isAdmin = (currentRole == 'A');
    while (true) {
        mysqlpp::StoreQueryResult result;
        Util::PageChoice page = Util::paginate(
            result, { isAdmin ? "MANAGE MODELS" : "BIKE MODELS", isAdmin ? "Update" : "View", 4,
                      isAdmin ? "No bike models in the system. Press [A] to add a model." : "No bike models currently in the system.",
                      isAdmin, isAdmin },
            Query::getModelsWithRates, db, 0);
        if (page.action == Util::PAGE_CANCEL) return;
        if (page.action == Util::PAGE_ADD) {
            string modelName;
            if (!promptUniqueName(db, "Add New Bike Model", MODEL_ENTITY, modelName)) continue;
            double hourlyRate = Util::getInput<double>("Enter Initial Hourly Rate in RM (e.g., 3.50, or 0 to cancel): ");
            int newModelID = 0;
            if (hourlyRate > 0.0 && Util::runQuery(newModelID, "Failed to add model", Query::addModelWithRate, db, modelName, hourlyRate)) {
                Util::showCard("Bike Model Added",
                    "[SUCCESS] Bike Model '" + modelName + "' (ID #" + to_string(newModelID) + ") added successfully!\n"
                    "Initial Rate: RM " + Util::formatNumber(hourlyRate) + " / hour (Active)\n");
            }
            continue;
        }
        if (page.id <= 0 || page.rowIndex < 0) continue;
        if (page.action == Util::PAGE_DELETE) {
            deleteModelPrompt(db, result[page.rowIndex]);
            continue;
        }

        int selectedID = page.id;
        bool needsRefresh = true;
        mysqlpp::StoreQueryResult modelResult;
        string statusMessage;

        while (true) {
            if (!Util::fetchResult(needsRefresh, modelResult, "[ERROR] Model ID #" + to_string(selectedID) + " no longer exists.",
                                   Query::getModelsWithRates, db, selectedID)) {
                break;
            }

            const mysqlpp::Row& row = modelResult[0];
            string modelName = string(row["Model Name"]);
            double currentRate = static_cast<double>(row["HourlyRate"]);

            string info = "  Model ID:       #" + to_string(selectedID) + "\n"
                        + "  Model Name:     " + modelName + "\n"
                        + "  Current Rate:   RM " + Util::formatNumber(currentRate) + " / hour\n"
                        + "  Effective Date: " + (row["StartDate"].is_null() ? "N/A" : string(row["StartDate"])) + "\n"
                        + (statusMessage.empty() ? "" : ("  " + statusMessage + "\n"));
            statusMessage.clear();

            const Util::MenuItem items[] = {
                { isAdmin ? "Update Model Name" : "", 1 },
                { isAdmin ? "Update Hourly Rate" : "", 2 },
                { "View Rate History", 3 },
                { isAdmin ? "Delete Model" : "", 4 },
                { "Return to Model List", 5 }
            };

            int choice = Util::selectMenu("Selected Model: " + modelName, items, 62, info);
            if (choice == 5) break;
            if (choice == 1) {
                if (renameCatalogEntity(db, selectedID, MODEL_ENTITY, modelName, statusMessage)) needsRefresh = true;
            } else if (choice == 2) {
                Util::printHeader("Update Hourly Rate", 55, '-');
                cout << "Current Rate: RM " << Util::formatNumber(currentRate) << " / hour\n\n";
                double newRate = Util::getInput<double>("Enter new Hourly Rate in RM (e.g. 6.00, or 0 to cancel): ");
                if (newRate <= 0.0 || newRate == currentRate) {
                    statusMessage = "Rate update cancelled.";
                } else if (Util::runQuery("Rate update failed", Query::updateHourlyRate, db, selectedID, newRate)) {
                    statusMessage = "[SUCCESS] Hourly rate updated to RM " + Util::formatNumber(newRate) + " / hour!";
                    needsRefresh = true;
                }
            } else if (choice == 3) {
                mysqlpp::StoreQueryResult history;
                Util::paginate(history, { "Rate History: " + modelName, "", 0, "No rate history found." },
                               Query::getRateHistory, db, selectedID);
            } else if (choice == 4 && deleteModelPrompt(db, row, &statusMessage)) {
                break;
            }
        }
    }
}

// --- Campus Locations ---

static bool deleteLocationPrompt(Database& db, const mysqlpp::Row& row, string* statusMessage = nullptr) {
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
    return confirmDeleteEntity(db, LOCATION_ENTITY, static_cast<int>(row["Location ID"]), locationName, nullptr, statusMessage);
}

int BikeManagement::selectLocation(Database& db, string& locationName, const string& header,
                                   bool requireFreeSlot, int* availableSlots) {
    mysqlpp::StoreQueryResult result;
    if (!Util::fetchResult(result, "No campus locations currently configured in the system.",
                           Query::getStationsWithCounts, db, 0)) {
        return 0;
    }

    while (true) {
        Util::PageChoice page = Util::paginate(result, { header, "Select Location", 6 });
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
    while (true) {
        mysqlpp::StoreQueryResult result;
        Util::PageChoice page = Util::paginate(
            result, { isAdmin ? "MANAGE LOCATIONS" : "CAMPUS LOCATIONS", isAdmin ? "Update" : "View", 6,
                      isAdmin ? "No campus locations configured. Press [A] to add a location."
                              : "No campus locations currently configured in the system.",
                      isAdmin, isAdmin },
            Query::getStationsWithCounts, db, 0);
        if (page.action == Util::PAGE_CANCEL) return;
        if (page.action == Util::PAGE_ADD) {
            string locationName;
            if (!promptUniqueName(db, "Add New Campus Location", LOCATION_ENTITY, locationName)) continue;
            int capacity = Util::getInput("Enter Docking Capacity (e.g. 20, or 0 to cancel): ");
            int newLocationID = 0;
            if (capacity > 0 && Util::runQuery(newLocationID, "Failed to add location", Query::addLocation, db, locationName, capacity)) {
                Util::showCard("Campus Location Added",
                    "[SUCCESS] Location '" + locationName + "' (ID #" + to_string(newLocationID) + ") added successfully!\n"
                    "Docking Bay Capacity: " + to_string(capacity) + " bike(s)\n");
            }
            continue;
        }
        if (page.id <= 0 || page.rowIndex < 0) continue;
        if (page.action == Util::PAGE_DELETE) {
            deleteLocationPrompt(db, result[page.rowIndex]);
            continue;
        }

        int selectedID = page.id;
        bool needsRefresh = true;
        mysqlpp::StoreQueryResult locationResult;
        string statusMessage;

        while (true) {
            if (!Util::fetchResult(needsRefresh, locationResult, "[ERROR] Location ID #" + to_string(selectedID) + " no longer exists.",
                                   Query::getStationsWithCounts, db, selectedID)) {
                break;
            }

            const mysqlpp::Row& row = locationResult[0];
            string locationName = string(row["Location Name"]);
            int capacity = static_cast<int>(row["Capacity"]);
            int parkedBikes = static_cast<int>(row["Parked Bikes"]);

            string info = "  Location ID:   #" + to_string(selectedID) + "\n"
                        + "  Location Name: " + locationName + "\n"
                        + "  Dock Capacity: " + to_string(capacity) + " bike(s)\n"
                        + "  Parked Bikes:  " + to_string(parkedBikes) + " bike(s)\n"
                        + "  Free Slots:    " + string(row["Free Slots"]) + " slot(s)\n"
                        + (statusMessage.empty() ? "" : ("  " + statusMessage + "\n"));
            statusMessage.clear();

            const Util::MenuItem items[] = {
                { "View Bikes at Location", 1 },
                { isAdmin ? "Update Location Name" : "", 2 },
                { isAdmin ? "Update Capacity" : "", 3 },
                { isAdmin ? "Delete Location" : "", 4 },
                { "Return to Location List", 5 }
            };

            int choice = Util::selectMenu("Selected Location: " + locationName, items, 65, info);
            if (choice == 5) break;
            if (choice == 1) {
                mysqlpp::StoreQueryResult bikes;
                Util::paginate(bikes, { "Bikes at " + locationName, "", 0, "No bikes currently parked at this location." },
                               Query::getBikes, db, selectedID, '\0', false);
            } else if (choice == 2) {
                if (renameCatalogEntity(db, selectedID, LOCATION_ENTITY, locationName, statusMessage)) needsRefresh = true;
            } else if (choice == 3) {
                Util::printHeader("Update Docking Capacity", 55, '-');
                cout << "Location: " << locationName << "\n"
                     << "Current Capacity: " << capacity << " bike(s) (" << parkedBikes << " currently parked)\n\n";
                int newCapacity = Util::getInput("Enter new Capacity (minimum " + to_string(parkedBikes) + ", or 0 to cancel): ");
                if (newCapacity <= 0 || newCapacity == capacity) {
                    statusMessage = "No changes made.";
                } else if (newCapacity < parkedBikes) {
                    Util::showMessage("[ERROR] Cannot set capacity to " + to_string(newCapacity) + ".\n"
                                      "There are currently " + to_string(parkedBikes) + " bikes parked at this location.\n"
                                      "Please reassign or move those bikes before reducing capacity.");
                } else if (Util::runQuery("Update failed", Query::updateField<int>, db, "LOCATION", "LocationID", selectedID, "Capacity", newCapacity)) {
                    statusMessage = "[SUCCESS] Capacity updated to " + to_string(newCapacity) + " bikes!";
                    needsRefresh = true;
                }
            } else if (choice == 4 && deleteLocationPrompt(db, row, &statusMessage)) {
                break;
            }
        }
    }
}
