#ifndef DATABASE_H
#define DATABASE_H

#include <sqlite3.h>
#include <stdbool.h>

typedef struct
{
    long long trip_id;
    int num_participants;
    char trip_name[64];
} TripInfo;

typedef struct
{
    long long txn_id;
    char description[128];
    float amount_paid;
    int payer_index; 
} TransactionInfo;

typedef sqlite3 DbConnection;

// Initializes the database
DbConnection *db_init(const char *db_file);

// Closes the database
void db_close(DbConnection *db);

// Creates a new trip
long long db_create_trip(DbConnection *db, const char *trip_name, int num_participants);

// Fetches all trips
TripInfo *db_get_all_trips(DbConnection *db, int *out_trip_count);

// Frees memory for TripInfo array
void db_free_trips(TripInfo *trips);

// Deletes a trip and its data
bool db_delete_trip(DbConnection *db, long long trip_id);

// Adds a new equal-split transaction
bool db_add_transaction(DbConnection *db, long long trip_id, const char *description, float amount, int payer_index);

// Adds a direct debt between two participants
bool db_add_direct_debt(DbConnection *db, long long trip_id, float amount, int from_participant_index, int to_participant_index);

// Adds a new transaction with manual split
bool db_add_transaction_manual(DbConnection *db, long long trip_id, const char *description, float amount, int payer_index, float *manual_splits, int num_participants);

// Fetches all transactions for a trip
TransactionInfo *db_get_all_transactions(DbConnection *db, long long trip_id, int *out_txn_count);

// Frees memory for transaction array
void db_free_transactions(TransactionInfo *txns);

// Calculates all balances for a trip
float *db_calculate_balances(DbConnection *db, long long trip_id, int num_participants);

// Frees the balances array
void db_free_balances(float *balances);

// Gets total transaction count for a trip
int db_get_transaction_count(DbConnection *db, long long trip_id);

#endif // DATABASE_H
