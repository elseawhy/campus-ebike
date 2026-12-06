#include "bike/BikeManagement.h"
#include "Query.h"
#include "Util.h"
#include <iostream>

using namespace std;

// --- Shared Catalog Helpers ---

static bool promptUniqueName(Database& db,
                             const string& headerTitle,
                             const string& label,
                             const char* table,
                             const char* nameColumn,
                             string& outName) {
    Util::printHeader(headerTitle, 55, '=');
    outName = Util::readLine("Enter " + label + " Name (or 0 to cancel): ");
    if (outName.empty() || outName == "0") return false;

    bool alreadyExists = false;
    if (!Util::runQueryResult(alreadyExists, "Query failed", Query::recordExists, db, table, nameColumn, outName, "", 0)) {
        return false;
    }
    if (alreadyExists) {
        Util::showMessage("[ERROR] A " + label + " named '" + outName + "' already exists in the system.");
        return false;
    }
    return true;
}

static bool renameCatalogEntity(Database& db,
                                int entityID,
                                const string& label,
                                const char* table,
                                const char* idColumn,
                                const char* nameColumn,
                                const string& currentName,
                                string& statusMessage) {
    Util::printHeader("Update " + label + " Name", 55, '-');
    cout << "Current Name: " << currentName << "\n\n";
    string newName = Util::readLine("Enter new " + label + " Name (or 0 to cancel): ");
    if (newName.empty() || newName == "0" || newName == currentName) {
        statusMessage = "No changes made.";
        return false;
    }

    try {
        if (Query::recordExists(db, table, nameColumn, newName)) {
            Util::showMessage("[ERROR] A " + label + " named '" + newName + "' already exists.");
            return false;
        }
        Query::updateField(db, table, idColumn, entityID, nameColumn, newName);
        statusMessage = "[SUCCESS] " + label + " name updated to '" + newName + "'!";
        return true;
    } catch (const mysqlpp::Exception& exception) {
        Util::showError("Update failed", exception);
        return false;
    }
}

// --- Bike Models ---

static bool deleteModelPrompt(Database& db,
                              int modelID,
                              const string& modelName,
                              int totalBikes,
                              string* statusMessage = nullptr) {
    if (totalBikes > 0) {
        Util::showMessage("[ERROR] Cannot delete model '" + modelName + "':\n"
                          "There are currently " + to_string(totalBikes) + " bike(s) registered under this model.\n"
                          "Please delete or reassign those bikes before deleting this model.");
        return false;
    }

    Util::printHeader("Delete Model: " + modelName, 55, '-');
    cout << "WARNING: Deleting this model will also permanently remove its rate history.\n";
    if (!Util::confirm("Are you sure you want to delete '" + modelName + "' (ID #" + to_string(modelID) + ")? (y/n): ")) {
        if (statusMessage != nullptr) *statusMessage = "Deletion cancelled.";
        return false;
    }
    if (!Util::runQuery("Delete failed", Query::deleteByID, db, "MODEL", "ModelID", modelID)) return false;
    Util::showMessage("[SUCCESS] Model '" + modelName + "' deleted from system.");
    return true;
}

static void addModelFlow(Database& db) {
    string modelName;
    if (!promptUniqueName(db, "Add New Bike Model", "Model", "MODEL", "ModelName", modelName)) return;

    double hourlyRate = Util::getInput<double>("Enter Initial Hourly Rate in RM (e.g., 3.50, or 0 to cancel): ");
    if (hourlyRate <= 0.0) return;

    int newModelID = 0;
    if (Util::runQueryResult(newModelID, "Failed to add model", Query::addModelWithRate, db, modelName, hourlyRate)) {
        Util::showCard("Bike Model Added",
            "[SUCCESS] Bike Model '" + modelName + "' (ID #" + to_string(newModelID) + ") added successfully!\n"
            "Initial Rate: RM " + Util::formatMoney(hourlyRate) + " / hour (Active)\n");
    }
}

static void manageSelectedModel(Database& db, char currentRole, int selectedID) {
    bool needsRefresh = true;
    mysqlpp::StoreQueryResult modelResult;
    string statusMessage;

    while (true) {
        if (!Util::ensureLoaded(needsRefresh, modelResult, "Query failed",
                                "[ERROR] Model ID #" + to_string(selectedID) + " no longer exists.",
                                Query::getModelsWithRates, db, selectedID)) {
            return;
        }

        const mysqlpp::Row& row = modelResult[0];
        string modelName = string(row["Model Name"]);
        double currentRate = static_cast<double>(row["HourlyRate"]);
        int totalBikes = static_cast<int>(row["TotalBikes"]);
        bool isAdmin = (currentRole == 'A');

        string info = "  Model ID:       #" + to_string(selectedID) + "\n"
                    + "  Model Name:     " + modelName + "\n"
                    + "  Current Rate:   RM " + Util::formatMoney(currentRate) + " / hour\n"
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

        switch (Util::selectMenu("Selected Model: " + modelName, items, 62, info)) {
            case 1:
                if (renameCatalogEntity(db, selectedID, "Model", "MODEL", "ModelID", "ModelName", modelName, statusMessage)) {
                    needsRefresh = true;
                }
                break;
            case 2: {
                Util::printHeader("Update Hourly Rate", 55, '-');
                cout << "Current Rate: RM " << Util::formatMoney(currentRate) << " / hour\n\n";
                double newRate = Util::getInput<double>("Enter new Hourly Rate in RM (e.g. 6.00, or 0 to cancel): ");
                if (newRate <= 0.0 || newRate == currentRate) {
                    statusMessage = "Rate update cancelled.";
                } else if (Util::runQuery("Rate update failed", Query::updateHourlyRate, db, selectedID, newRate)) {
                    statusMessage = "[SUCCESS] Hourly rate updated to RM " + Util::formatMoney(newRate) + " / hour!";
                    needsRefresh = true;
                }
                break;
            }
            case 3:
                Util::fetchAndPrintTable("Rate History: " + modelName, "No rate history found.",
                                         Query::getRateHistory, db, selectedID);
                break;
            case 4:
                if (deleteModelPrompt(db, selectedID, modelName, totalBikes, &statusMessage)) return;
                break;
            case 5:
                return;
        }
    }
}

void BikeManagement::manageModels() {
    bool isAdmin = (currentRole == 'A');
    while (true) {
        mysqlpp::StoreQueryResult result;
        Util::PageChoice page = Util::fetchPageAction(
            result, "Failed to query models", isAdmin ? "MANAGE MODELS" : "BIKE MODELS",
            isAdmin ? "Update" : "View", 4, isAdmin, isAdmin,
            isAdmin ? "No bike models in the system. Press [A] to add a model." : "No bike models currently in the system.",
            Query::getModelsWithRates, db, 0);
        if (page.action == Util::PAGE_CANCEL) return;
        if (page.action == Util::PAGE_ADD) addModelFlow(db);
        else if (page.id > 0 && page.rowIndex >= 0) {
            if (page.action == Util::PAGE_DELETE) {
                deleteModelPrompt(db, page.id, string(result[page.rowIndex]["Model Name"]),
                                  static_cast<int>(result[page.rowIndex]["TotalBikes"]));
            } else {
                manageSelectedModel(db, currentRole, page.id);
            }
        }
    }
}

// --- Campus Locations ---

static bool deleteLocationPrompt(Database& db,
                                 int locationID,
                                 const string& locationName,
                                 int parkedBikes,
                                 int totalBikes,
                                 string* statusMessage = nullptr) {
    if (totalBikes > 0) {
        string reason = (parkedBikes > 0)
            ? ("There are currently " + to_string(parkedBikes) + " bike(s) parked at this location.\nPlease move or reassign those bikes before deleting this location.")
            : ("There are still " + to_string(totalBikes) + " bike record(s) referencing this location (in use, stolen, or disposed).");
        Util::showMessage("[ERROR] Cannot delete location '" + locationName + "':\n" + reason);
        return false;
    }

    Util::printHeader("Delete Location: " + locationName, 55, '-');
    if (!Util::confirm("Are you sure you want to delete Location '" + locationName + "' (ID #" + to_string(locationID) + ")? (y/n): ")) {
        if (statusMessage != nullptr) *statusMessage = "Deletion cancelled.";
        return false;
    }
    if (!Util::runQuery("Delete failed", Query::deleteByID, db, "LOCATION", "LocationID", locationID)) return false;
    Util::showMessage("[SUCCESS] Location '" + locationName + "' deleted successfully!");
    return true;
}

int BikeManagement::selectLocation(Database& db,
                                   string& locationName,
                                   const string& header,
                                   bool requireFreeSlot,
                                   int* availableSlots) {
    mysqlpp::StoreQueryResult result;
    if (!Util::fetchResult(result, "Failed to query locations",
                           "No campus locations currently configured in the system.",
                           Query::getStationsWithCounts, db, 0)) {
        return 0;
    }

    while (true) {
        int rowIndex = -1;
        int selectedID = Util::paginate(result, header, "Select Location", 6, &rowIndex);
        if (selectedID <= 0 || rowIndex < 0) return 0;

        string name = string(result[rowIndex]["Location Name"]);
        int freeSlots = static_cast<int>(result[rowIndex]["Free Slots"]);
        if (requireFreeSlot && freeSlots <= 0) {
            Util::showMessage("[ERROR] Location '" + name + "' has no free docking slots.\nPlease choose another location.");
            continue;
        }

        locationName = name;
        if (availableSlots != nullptr) *availableSlots = freeSlots;
        return selectedID;
    }
}

static void addLocationFlow(Database& db) {
    string locationName;
    if (!promptUniqueName(db, "Add New Campus Location", "Location", "LOCATION", "LocationName", locationName)) return;

    int capacity = Util::getInput("Enter Docking Capacity (e.g. 20, or 0 to cancel): ");
    if (capacity <= 0) return;

    int newLocationID = 0;
    if (Util::runQueryResult(newLocationID, "Failed to add location", Query::addLocation, db, locationName, capacity)) {
        Util::showCard("Campus Location Added",
            "[SUCCESS] Location '" + locationName + "' (ID #" + to_string(newLocationID) + ") added successfully!\n"
            "Docking Bay Capacity: " + to_string(capacity) + " bike(s)\n");
    }
}

static void manageSelectedLocation(Database& db, char currentRole, int selectedID) {
    bool needsRefresh = true;
    mysqlpp::StoreQueryResult locationResult;
    string statusMessage;

    while (true) {
        if (!Util::ensureLoaded(needsRefresh, locationResult, "Query failed",
                                "[ERROR] Location ID #" + to_string(selectedID) + " no longer exists.",
                                Query::getStationsWithCounts, db, selectedID)) {
            return;
        }

        const mysqlpp::Row& row = locationResult[0];
        string locationName = string(row["Location Name"]);
        int capacity = static_cast<int>(row["Capacity"]);
        int parkedBikes = static_cast<int>(row["Parked Bikes"]);
        int totalBikes = static_cast<int>(row["TotalBikes"]);
        bool isAdmin = (currentRole == 'A');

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

        switch (Util::selectMenu("Selected Location: " + locationName, items, 65, info)) {
            case 1:
                Util::fetchAndPrintTable("Bikes at " + locationName, "No bikes currently parked at this location.",
                                         Query::getBikesAtLocation, db, selectedID);
                break;
            case 2:
                if (renameCatalogEntity(db, selectedID, "Location", "LOCATION", "LocationID", "LocationName", locationName, statusMessage)) {
                    needsRefresh = true;
                }
                break;
            case 3: {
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
                break;
            }
            case 4:
                if (deleteLocationPrompt(db, selectedID, locationName, parkedBikes, totalBikes, &statusMessage)) return;
                break;
            case 5:
                return;
        }
    }
}

void BikeManagement::manageLocations() {
    bool isAdmin = (currentRole == 'A');
    while (true) {
        mysqlpp::StoreQueryResult result;
        Util::PageChoice page = Util::fetchPageAction(
            result, "Failed to query locations", isAdmin ? "MANAGE LOCATIONS" : "CAMPUS LOCATIONS",
            isAdmin ? "Update" : "View", 6, isAdmin, isAdmin,
            isAdmin ? "No campus locations configured. Press [A] to add a location."
                    : "No campus locations currently configured in the system.",
            Query::getStationsWithCounts, db, 0);
        if (page.action == Util::PAGE_CANCEL) return;
        if (page.action == Util::PAGE_ADD) addLocationFlow(db);
        else if (page.id > 0 && page.rowIndex >= 0) {
            if (page.action == Util::PAGE_DELETE) {
                deleteLocationPrompt(db, page.id, string(result[page.rowIndex]["Location Name"]),
                                     static_cast<int>(result[page.rowIndex]["Parked Bikes"]),
                                     static_cast<int>(result[page.rowIndex]["TotalBikes"]));
            } else {
                manageSelectedLocation(db, currentRole, page.id);
            }
        }
    }
}
