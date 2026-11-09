#include "user/UserManagement.h"

void UserManagement::registerAccount(Database& db) {
    collectAndCreateUser(db, 'N', "New Account Registration");
}
