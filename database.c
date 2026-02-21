#include "database.h"
#include <string.h> // We need this for strcpy
#include <stdio.h>  // For printf
#include <stdlib.h> // For exit


// This function is "static" because it's a private helper.
// Only functions inside this database.c file can see it.
static void execute_sql(DbConnection *db, const char *sql)
{
    char *err_msg = 0;

    // sqlite3_exec is the main function to run SQL commands
    int rc = sqlite3_exec(db, sql, 0, 0, &err_msg);

    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error: %s\n", err_msg);
        sqlite3_free(err_msg);
        // We'll exit if we can't even create tables
        exit(1);
    }
}

// This is the public function defined in database.h
DbConnection *db_init(const char *db_file)
{
    DbConnection *db;

    // Try to open the database file.
    // SQLITE_OPEN_CREATE = create the file if it doesn't exist.
    // SQLITE_OPEN_READWRITE = open it for reading and writing.
    int rc = sqlite3_open_v2(db_file, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);

    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "Cannot open database: %s\n", sqlite3_errmsg(db));
        return NULL;
    }
    else
    {
        printf("Database opened successfully: %s\n", db_file);
    }

    // --- SQL commands to create our tables ---

    const char *sql_create_trips =
        "CREATE TABLE IF NOT EXISTS Trips ("
        "  trip_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  trip_name TEXT NOT NULL,"
        "  num_participants INTEGER NOT NULL"
        ");";

    const char *sql_create_participants =
        "CREATE TABLE IF NOT EXISTS Participants ("
        "  participant_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  trip_id INTEGER NOT NULL,"
        "  participant_index INTEGER NOT NULL,"
        "  participant_name TEXT,"
        "  FOREIGN KEY(trip_id) REFERENCES Trips(trip_id)"
        ");";

    const char *sql_create_transactions =
        "CREATE TABLE IF NOT EXISTS Transactions ("
        "  txn_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  trip_id INTEGER NOT NULL,"
        "  description TEXT,"
        "  amount_paid REAL NOT NULL,"
        "  payer_participant_id INTEGER NOT NULL,"
        "  FOREIGN KEY(trip_id) REFERENCES Trips(trip_id),"
        "  FOREIGN KEY(payer_participant_id) REFERENCES Participants(participant_id)"
        ");";

    const char *sql_create_splits =
        "CREATE TABLE IF NOT EXISTS Splits ("
        "  split_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  txn_id INTEGER NOT NULL,"
        "  participant_id INTEGER NOT NULL,"
        "  amount_owed REAL NOT NULL,"
        "  FOREIGN KEY(txn_id) REFERENCES Transactions(txn_id),"
        "  FOREIGN KEY(participant_id) REFERENCES Participants(participant_id)"
        ");";

    // --- Execute all our SQL commands ---
    printf("Creating tables if they don't exist...\n");
    execute_sql(db, sql_create_trips);
    execute_sql(db, sql_create_participants);
    execute_sql(db, sql_create_transactions);
    execute_sql(db, sql_create_splits);
    printf("...Tables created successfully.\n");

    return db;
}

// The public function to close the database
void db_close(DbConnection *db)
{
    if (db)
    {
        sqlite3_close(db);
        printf("Database closed.\n");
    }
}

long long db_create_trip(DbConnection *db, const char *trip_name, int num_participants)
{
    char *err_msg = 0;
    int rc;

    // --- Step 1: Insert the new trip into the 'Trips' table ---

    // We use sqlite3_mprintf to safely insert the text variable
    // %Q is like %s, but it adds quotes ('') around the string for SQL
    char *sql_insert_trip = sqlite3_mprintf(
        "INSERT INTO Trips (trip_name, num_participants) VALUES (%Q, %d);",
        trip_name, num_participants);

    rc = sqlite3_exec(db, sql_insert_trip, 0, 0, &err_msg);
    sqlite3_free(sql_insert_trip); // Free the formatted string

    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (insert trip): %s\n", err_msg);
        sqlite3_free(err_msg);
        return -1;
    }

    // --- Step 2: Get the ID of the trip we just created ---
    long long trip_id = sqlite3_last_insert_rowid(db);
    if (trip_id == 0)
    {
        fprintf(stderr, "Could not get last insert row ID\n");
        return -1;
    }

    // --- Step 3: Insert all participants into the 'Participants' table ---

    // We'll use a transaction for efficiency. This makes all N inserts
    // happen at once, which is much faster.
    sqlite3_exec(db, "BEGIN TRANSACTION;", 0, 0, 0);

    // Prepare a "statement" for inserting. This is safer and faster.
    sqlite3_stmt *stmt;
    const char *sql_insert_participant =
        "INSERT INTO Participants (trip_id, participant_index) VALUES (?, ?);";

    rc = sqlite3_prepare_v2(db, sql_insert_participant, -1, &stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return -1;
    }

    // Loop N times, once for each participant (0 to N-1)
    for (int i = 0; i < num_participants; i++)
    {
        sqlite3_bind_int64(stmt, 1, trip_id); // Bind trip_id to the 1st '?'
        sqlite3_bind_int(stmt, 2, i);         // Bind participant_index (i) to the 2nd '?'

        // Execute the statement
        if (sqlite3_step(stmt) != SQLITE_DONE)
        {
            fprintf(stderr, "Failed to insert participant %d: %s\n", i, sqlite3_errmsg(db));
        }

        // Reset the statement for the next loop
        sqlite3_reset(stmt);
    }

    // Clean up the statement
    sqlite3_finalize(stmt);

    // Commit (save) the transaction
    sqlite3_exec(db, "COMMIT;", 0, 0, 0);

    printf("Successfully created trip '%s' (ID: %lld) with %d participants.\n",
           trip_name, trip_id, num_participants);

    return trip_id;
}

TripInfo *db_get_all_trips(DbConnection *db, int *out_trip_count)
{
    sqlite3_stmt *stmt;
    const char *sql_count = "SELECT COUNT(*) FROM Trips;";
    int count = 0;

    // 1. First, count how many trips we have
    if (sqlite3_prepare_v2(db, sql_count, -1, &stmt, 0) != SQLITE_OK)
    {
        fprintf(stderr, "Failed to prepare count statement: %s\n", sqlite3_errmsg(db));
        *out_trip_count = 0;
        return NULL;
    }
    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        count = sqlite3_column_int(stmt, 0);
    }
    sqlite3_finalize(stmt);

    *out_trip_count = count;
    if (count == 0)
    {
        return NULL; // No trips, return NULL
    }

    // 2. Allocate memory for all the trips
    TripInfo *trips = (TripInfo *)malloc(sizeof(TripInfo) * count);
    if (trips == NULL)
    {
        fprintf(stderr, "Failed to allocate memory for trips array\n");
        *out_trip_count = 0;
        return NULL;
    }

    // 3. Fetch all trips and fill the array
    const char *sql_select = "SELECT trip_id, trip_name, num_participants FROM Trips ORDER BY trip_id DESC;";

    if (sqlite3_prepare_v2(db, sql_select, -1, &stmt, 0) != SQLITE_OK)
    {
        fprintf(stderr, "Failed to prepare select statement: %s\n", sqlite3_errmsg(db));
        free(trips);
        *out_trip_count = 0;
        return NULL;
    }

    int i = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW)
    {
        trips[i].trip_id = sqlite3_column_int64(stmt, 0);
        const unsigned char *name = sqlite3_column_text(stmt, 1);
        trips[i].num_participants = sqlite3_column_int(stmt, 2);

        // Safely copy the name
        strncpy(trips[i].trip_name, (const char *)name, 63);
        trips[i].trip_name[63] = '\0'; // Ensure null-termination

        i++;
    }
    sqlite3_finalize(stmt);

    printf("Fetched %d trips from database.\n", count);
    return trips;
}

void db_free_trips(TripInfo *trips)
{
    if (trips)
    {
        free(trips);
    }
}

static bool execute_delete(DbConnection *db, const char *sql, long long trip_id)
{
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare delete): %s\n", sqlite3_errmsg(db));
        return false;
    }

    // Bind the trip_id to the '?' in the SQL
    sqlite3_bind_int64(stmt, 1, trip_id);

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE)
    {
        fprintf(stderr, "SQL error (step delete): %s\n", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);
    return (rc == SQLITE_DONE);
}

bool db_delete_trip(DbConnection *db, long long trip_id)
{
    char *err_msg = 0;

    // Wrap everything in a transaction. If one part fails,
    // the whole thing is rolled back.
    sqlite3_exec(db, "BEGIN TRANSACTION;", 0, 0, &err_msg);

    // 1. Delete Splits
    // Deletes all splits belonging to transactions from this trip
    const char *sql_del_splits = "DELETE FROM Splits WHERE txn_id IN (SELECT txn_id FROM Transactions WHERE trip_id = ?);";
    if (!execute_delete(db, sql_del_splits, trip_id))
    {
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }

    // 2. Delete Transactions
    const char *sql_del_txns = "DELETE FROM Transactions WHERE trip_id = ?;";
    if (!execute_delete(db, sql_del_txns, trip_id))
    {
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }

    // 3. Delete Participants
    const char *sql_del_parts = "DELETE FROM Participants WHERE trip_id = ?;";
    if (!execute_delete(db, sql_del_parts, trip_id))
    {
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }

    // 4. Delete Trip
    const char *sql_del_trip = "DELETE FROM Trips WHERE trip_id = ?;";
    if (!execute_delete(db, sql_del_trip, trip_id))
    {
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }

    // If all steps succeeded, commit the changes
    sqlite3_exec(db, "COMMIT;", 0, 0, &err_msg);

    printf("Successfully deleted trip (ID: %lld)\n", trip_id);
    return true;
}


bool db_add_transaction(DbConnection *db, long long trip_id, const char *description, float amount, int payer_index)
{
    sqlite3_stmt *stmt;
    int rc;
    char *err_msg = 0;

    // --- Step 1: Get the database participant_id for the payer index ---
    long long payer_db_id = -1;
    const char *sql_get_payer = "SELECT participant_id FROM Participants WHERE trip_id = ? AND participant_index = ?;";

    rc = sqlite3_prepare_v2(db, sql_get_payer, -1, &stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare get_payer): %s\n", sqlite3_errmsg(db));
        return false;
    }
    sqlite3_bind_int64(stmt, 1, trip_id);
    sqlite3_bind_int(stmt, 2, payer_index);

    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        payer_db_id = sqlite3_column_int64(stmt, 0);
    }
    sqlite3_finalize(stmt);

    if (payer_db_id == -1)
    {
        fprintf(stderr, "Error: Could not find participant_id for payer_index %d\n", payer_index);
        return false;
    }

    // --- Begin Transaction ---
    sqlite3_exec(db, "BEGIN TRANSACTION;", 0, 0, &err_msg);

    // --- Step 2: Insert the main transaction ---
    long long txn_id = -1;
    const char *sql_insert_txn = "INSERT INTO Transactions (trip_id, description, amount_paid, payer_participant_id) VALUES (?, ?, ?, ?);";

    rc = sqlite3_prepare_v2(db, sql_insert_txn, -1, &stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare insert_txn): %s\n", sqlite3_errmsg(db));
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }
    sqlite3_bind_int64(stmt, 1, trip_id);
    sqlite3_bind_text(stmt, 2, description, -1, SQLITE_STATIC);
    sqlite3_bind_double(stmt, 3, amount);
    sqlite3_bind_int64(stmt, 4, payer_db_id);

    if (sqlite3_step(stmt) != SQLITE_DONE)
    {
        fprintf(stderr, "SQL error (step insert_txn): %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }
    sqlite3_finalize(stmt);

    txn_id = sqlite3_last_insert_rowid(db);

    // --- Step 3: Handle the splits (assuming equal split for now) ---

    // 3a. Get num_participants for this trip
    int num_participants = 0;
    const char *sql_get_count = "SELECT num_participants FROM Trips WHERE trip_id = ?;";
    rc = sqlite3_prepare_v2(db, sql_get_count, -1, &stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare get_count): %s\n", sqlite3_errmsg(db));
    }
    else
    {
        sqlite3_bind_int64(stmt, 1, trip_id); // <-- This was the bug we fixed last time
        if (sqlite3_step(stmt) == SQLITE_ROW)
        {
            num_participants = sqlite3_column_int(stmt, 0);
        }
    }
    sqlite3_finalize(stmt);

    if (num_participants <= 0)
    {
        fprintf(stderr, "Error: Invalid num_participants (%d) for trip_id %lld\n", num_participants, trip_id);
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }

    float split_amount = amount / num_participants;

    // 3b. Get all participant_ids for this trip
    const char *sql_get_all_parts = "SELECT participant_id FROM Participants WHERE trip_id = ?;";
    rc = sqlite3_prepare_v2(db, sql_get_all_parts, -1, &stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare get_all_parts): %s\n", sqlite3_errmsg(db));
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }

    // --- THIS IS THE FIX ---
    // We must bind the trip_id to the '?' in the query
    sqlite3_bind_int64(stmt, 1, trip_id);

    // 3c. Prepare the split insert statement
    sqlite3_stmt *split_stmt;
    const char *sql_insert_split = "INSERT INTO Splits (txn_id, participant_id, amount_owed) VALUES (?, ?, ?);";
    rc = sqlite3_prepare_v2(db, sql_insert_split, -1, &split_stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare insert_split): %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }

    // 3d. Loop and insert a split for each participant
    while (sqlite3_step(stmt) == SQLITE_ROW)
    {
        long long current_participant_id = sqlite3_column_int64(stmt, 0);

        sqlite3_bind_int64(split_stmt, 1, txn_id);
        sqlite3_bind_int64(split_stmt, 2, current_participant_id);
        sqlite3_bind_double(split_stmt, 3, split_amount);

        if (sqlite3_step(split_stmt) != SQLITE_DONE)
        {
            fprintf(stderr, "SQL error (step insert_split): %s\n", sqlite3_errmsg(db));
        }
        sqlite3_reset(split_stmt);
    }
    sqlite3_finalize(stmt);
    sqlite3_finalize(split_stmt);

    // --- Commit Transaction ---
    sqlite3_exec(db, "COMMIT;", 0, 0, &err_msg);

    printf("Successfully added transaction (ID: %lld) with equal split.\n", txn_id);
    return true;
}

static long long get_db_id_for_index(DbConnection *db, long long trip_id, int p_index)
{
    sqlite3_stmt *stmt;
    long long db_id = -1;
    const char *sql = "SELECT participant_id FROM Participants WHERE trip_id = ? AND participant_index = ?;";

    int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare get_db_id): %s\n", sqlite3_errmsg(db));
        return -1;
    }
    sqlite3_bind_int64(stmt, 1, trip_id);
    sqlite3_bind_int(stmt, 2, p_index);

    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        db_id = sqlite3_column_int64(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return db_id;
}

bool db_add_direct_debt(DbConnection *db, long long trip_id, float amount, int from_participant_index, int to_participant_index)
{
    char *err_msg = 0;

    // 1. Get the database IDs for both participants
    long long from_db_id = get_db_id_for_index(db, trip_id, from_participant_index); // Debtor
    long long to_db_id = get_db_id_for_index(db, trip_id, to_participant_index);     // Creditor

    if (from_db_id == -1 || to_db_id == -1)
    {
        fprintf(stderr, "Error: Could not find participant DB IDs for IOU.\n");
        return false;
    }

    // --- Begin Transaction ---
    sqlite3_exec(db, "BEGIN TRANSACTION;", 0, 0, &err_msg);

    // --- Step 2: Insert the "Transaction" ---
    // The "payer" is the person who IS OWED (the creditor).
    // The description makes it clear this is an IOU.
    char description[128];
    sprintf(description, "IOU from P%d to P%d", from_participant_index, to_participant_index);

    long long txn_id = -1;
    sqlite3_stmt *stmt;
    const char *sql_insert_txn = "INSERT INTO Transactions (trip_id, description, amount_paid, payer_participant_id) VALUES (?, ?, ?, ?);";

    int rc = sqlite3_prepare_v2(db, sql_insert_txn, -1, &stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare insert_iou_txn): %s\n", sqlite3_errmsg(db));
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }
    sqlite3_bind_int64(stmt, 1, trip_id);
    sqlite3_bind_text(stmt, 2, description, -1, SQLITE_STATIC);
    sqlite3_bind_double(stmt, 3, amount);
    sqlite3_bind_int64(stmt, 4, to_db_id); // The creditor is the "payer"

    if (sqlite3_step(stmt) != SQLITE_DONE)
    {
        fprintf(stderr, "SQL error (step insert_iou_txn): %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }
    sqlite3_finalize(stmt);

    txn_id = sqlite3_last_insert_rowid(db);

    // --- Step 3: Insert the "Split" ---
    // We create ONE split for the full amount, owed by the DEBTOR.
    const char *sql_insert_split = "INSERT INTO Splits (txn_id, participant_id, amount_owed) VALUES (?, ?, ?);";

    rc = sqlite3_prepare_v2(db, sql_insert_split, -1, &stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare insert_iou_split): %s\n", sqlite3_errmsg(db));
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }

    sqlite3_bind_int64(stmt, 1, txn_id);
    sqlite3_bind_int64(stmt, 2, from_db_id); // The debtor owes
    sqlite3_bind_double(stmt, 3, amount);    // The full amount

    if (sqlite3_step(stmt) != SQLITE_DONE)
    {
        fprintf(stderr, "SQL error (step insert_iou_split): %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }
    sqlite3_finalize(stmt);

    // --- Commit Transaction ---
    sqlite3_exec(db, "COMMIT;", 0, 0, &err_msg);

    printf("Successfully added direct debt (IOU) as transaction ID %lld.\n", txn_id);
    return true;
}

bool db_add_transaction_manual(
    DbConnection *db,
    long long trip_id,
    const char *description,
    float amount,
    int payer_index,
    float *manual_splits,
    int num_participants)
{
    sqlite3_stmt *stmt;
    int rc;
    char *err_msg = 0;

    // --- Step 1: Get the database participant_id for the payer index ---
    long long payer_db_id = get_db_id_for_index(db, trip_id, payer_index);
    if (payer_db_id == -1)
    {
        fprintf(stderr, "Error: Could not find participant_id for payer_index %d\n", payer_index);
        return false;
    }

    // --- Begin Transaction ---
    sqlite3_exec(db, "BEGIN TRANSACTION;", 0, 0, &err_msg);

    // --- Step 2: Insert the main transaction ---
    long long txn_id = -1;
    const char *sql_insert_txn = "INSERT INTO Transactions (trip_id, description, amount_paid, payer_participant_id) VALUES (?, ?, ?, ?);";

    rc = sqlite3_prepare_v2(db, sql_insert_txn, -1, &stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare insert_txn): %s\n", sqlite3_errmsg(db));
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }
    sqlite3_bind_int64(stmt, 1, trip_id);
    sqlite3_bind_text(stmt, 2, description, -1, SQLITE_STATIC);
    sqlite3_bind_double(stmt, 3, amount);
    sqlite3_bind_int64(stmt, 4, payer_db_id);

    if (sqlite3_step(stmt) != SQLITE_DONE)
    {
        fprintf(stderr, "SQL error (step insert_txn): %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }
    sqlite3_finalize(stmt);

    txn_id = sqlite3_last_insert_rowid(db);

    // --- Step 3: Handle the MANUAL splits ---

    // 3a. Prepare the split insert statement
    sqlite3_stmt *split_stmt;
    const char *sql_insert_split = "INSERT INTO Splits (txn_id, participant_id, amount_owed) VALUES (?, ?, ?);";
    rc = sqlite3_prepare_v2(db, sql_insert_split, -1, &split_stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare insert_split): %s\n", sqlite3_errmsg(db));
        sqlite3_exec(db, "ROLLBACK;", 0, 0, 0);
        return false;
    }

    // 3b. Loop and insert a split for each participant who owes
    for (int i = 0; i < num_participants; i++)
    {
        // Only insert if the amount owed is greater than 0
        if (manual_splits[i] > 0.001)
        { // Use an epsilon for float

            // Get the DB ID for this participant index
            long long current_participant_id = get_db_id_for_index(db, trip_id, i);
            if (current_participant_id == -1)
            {
                fprintf(stderr, "Error: Could not find participant_id for index %d\n", i);
                continue; // Skip this one
            }

            // Bind and execute
            sqlite3_bind_int64(split_stmt, 1, txn_id);
            sqlite3_bind_int64(split_stmt, 2, current_participant_id);
            sqlite3_bind_double(split_stmt, 3, manual_splits[i]);

            if (sqlite3_step(split_stmt) != SQLITE_DONE)
            {
                fprintf(stderr, "SQL error (step insert_split for P%d): %s\n", i, sqlite3_errmsg(db));
            }
            sqlite3_reset(split_stmt);
        }
    }
    sqlite3_finalize(split_stmt);

    // --- Commit Transaction ---
    sqlite3_exec(db, "COMMIT;", 0, 0, &err_msg);

    printf("Successfully added manual split transaction (ID: %lld).\n", txn_id);
    return true;
}

TransactionInfo *db_get_all_transactions(DbConnection *db, long long trip_id, int *out_txn_count)
{
    sqlite3_stmt *stmt;
    int count = 0;

    // 1. First, count how many transactions
    const char *sql_count = "SELECT COUNT(*) FROM Transactions WHERE trip_id = ?;";

    if (sqlite3_prepare_v2(db, sql_count, -1, &stmt, 0) != SQLITE_OK)
    {
        fprintf(stderr, "Failed to prepare count statement: %s\n", sqlite3_errmsg(db));
        *out_txn_count = 0;
        return NULL;
    }
    sqlite3_bind_int64(stmt, 1, trip_id);
    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        count = sqlite3_column_int(stmt, 0);
    }
    sqlite3_finalize(stmt);

    *out_txn_count = count;
    if (count == 0)
    {
        return NULL; // No transactions, return NULL
    }

    // 2. Allocate memory
    TransactionInfo *txns = (TransactionInfo *)malloc(sizeof(TransactionInfo) * count);
    if (txns == NULL)
    {
        fprintf(stderr, "Failed to allocate memory for txns array\n");
        *out_txn_count = 0;
        return NULL;
    }

    // 3. Fetch all transactions and fill the array
    // We must JOIN with Participants to get the payer's INDEX
    const char *sql_select =
        "SELECT t.txn_id, t.description, t.amount_paid, p.participant_index "
        "FROM Transactions AS t "
        "JOIN Participants AS p ON t.payer_participant_id = p.participant_id "
        "WHERE t.trip_id = ? ORDER BY t.txn_id DESC;";

    if (sqlite3_prepare_v2(db, sql_select, -1, &stmt, 0) != SQLITE_OK)
    {
        fprintf(stderr, "Failed to prepare select txns statement: %s\n", sqlite3_errmsg(db));
        free(txns);
        *out_txn_count = 0;
        return NULL;
    }

    sqlite3_bind_int64(stmt, 1, trip_id);

    int i = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW)
    {
        txns[i].txn_id = sqlite3_column_int64(stmt, 0);
        const unsigned char *desc = sqlite3_column_text(stmt, 1);
        txns[i].amount_paid = (float)sqlite3_column_double(stmt, 2);
        txns[i].payer_index = sqlite3_column_int(stmt, 3);

        // Safely copy the description
        strncpy(txns[i].description, (const char *)desc, 127);
        txns[i].description[127] = '\0'; // Ensure null-termination

        i++;
    }
    sqlite3_finalize(stmt);

    printf("Fetched %d transactions from database.\n", count);
    return txns;
}

void db_free_transactions(TransactionInfo *txns)
{
    if (txns)
    {
        free(txns);
    }
}

float *db_calculate_balances(DbConnection *db, long long trip_id, int num_participants)
{
    sqlite3_stmt *stmt;
    int rc;

    // 1. Create a "balances" array, initialized to 0.0
    float *balances = (float *)calloc(num_participants, sizeof(float));
    if (balances == NULL)
    {
        fprintf(stderr, "Failed to allocate memory for balances array\n");
        return NULL;
    }

    // 2. Get TOTAL PAID by each participant
    // We group by the payer_participant_id and SUM their payments.
    const char *sql_paid =
        "SELECT p.participant_index, SUM(t.amount_paid) "
        "FROM Transactions AS t "
        "JOIN Participants AS p ON t.payer_participant_id = p.participant_id "
        "WHERE t.trip_id = ? "
        "GROUP BY p.participant_index;";

    rc = sqlite3_prepare_v2(db, sql_paid, -1, &stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare total_paid): %s\n", sqlite3_errmsg(db));
        free(balances);
        return NULL;
    }
    sqlite3_bind_int64(stmt, 1, trip_id);

    // Loop through results and ADD to the balances
    while (sqlite3_step(stmt) == SQLITE_ROW)
    {
        int p_index = sqlite3_column_int(stmt, 0);
        float total_paid = (float)sqlite3_column_double(stmt, 1);
        if (p_index < num_participants)
        {
            balances[p_index] += total_paid;
        }
    }
    sqlite3_finalize(stmt);

    // 3. Get TOTAL OWED by each participant
    // We group by the participant_id in the Splits table and SUM their debts.
    const char *sql_owed =
        "SELECT p.participant_index, SUM(s.amount_owed) "
        "FROM Splits AS s "
        "JOIN Participants AS p ON s.participant_id = p.participant_id "
        "JOIN Transactions AS t ON s.txn_id = t.txn_id "
        "WHERE t.trip_id = ? "
        "GROUP BY p.participant_index;";

    rc = sqlite3_prepare_v2(db, sql_owed, -1, &stmt, 0);
    if (rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error (prepare total_owed): %s\n", sqlite3_errmsg(db));
        free(balances);
        return NULL;
    }
    sqlite3_bind_int64(stmt, 1, trip_id);

    // Loop through results and SUBTRACT from the balances
    while (sqlite3_step(stmt) == SQLITE_ROW)
    {
        int p_index = sqlite3_column_int(stmt, 0);
        float total_owed = (float)sqlite3_column_double(stmt, 1);
        if (p_index < num_participants)
        {
            balances[p_index] -= total_owed;
        }
    }
    sqlite3_finalize(stmt);

    printf("--- Net Balances (Trip %lld) ---\n", trip_id);
    for (int i = 0; i < num_participants; i++)
    {
        printf("  Participant %d: %.2f\n", i, balances[i]);
    }

    return balances;
}

void db_free_balances(float *balances)
{
    if (balances)
    {
        free(balances);
    }
}

int db_get_transaction_count(DbConnection *db, long long trip_id)
{
    sqlite3_stmt *stmt;
    int count = 0;
    const char *sql_count = "SELECT COUNT(*) FROM Transactions WHERE trip_id = ?;";

    if (sqlite3_prepare_v2(db, sql_count, -1, &stmt, 0) != SQLITE_OK)
    {
        fprintf(stderr, "Failed to prepare count statement: %s\n", sqlite3_errmsg(db));
        return 0;
    }
    sqlite3_bind_int64(stmt, 1, trip_id);

    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        count = sqlite3_column_int(stmt, 0);
    }

    sqlite3_finalize(stmt);
    return count;
}