#ifndef SOLVER_H
#define SOLVER_H

#include <stdbool.h> // For 'bool' type

// Represents a single simplified transaction
typedef struct
{
    int from_index; // Participant index who pays
    int to_index;   // Participant index who receives
    float amount;   // Amount to pay
} SimplifiedTransaction;

// Solves the debt problem and returns minimal transactions
SimplifiedTransaction *solve_from_balances(float *balances, int num_participants, int *out_txn_count);

// Frees the memory for simplified transactions
void free_simplified_transactions(SimplifiedTransaction *txns);

#endif // SOLVER_H
