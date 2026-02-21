#include "solver.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

typedef struct
{
    int p_index;   // Participant index
    float balance; // Balance value
} BalanceEntry;

typedef struct
{
    BalanceEntry *entries;
    int size;
    int capacity;
} PriorityQueue;


static int parent(int i) { return (i - 1) / 2; }
static int left_child(int i) { return 2 * i + 1; }
static int right_child(int i) { return 2 * i + 2; }

static void swap_entries(BalanceEntry *a, BalanceEntry *b)
{
    BalanceEntry t = *a;
    *a = *b;
    *b = t;
}

// Move entry up until heap property holds
static void heapify_up(PriorityQueue *pq, int index, bool is_min_heap)
{
    int p = parent(index);
    bool ok = is_min_heap ? pq->entries[index].balance < pq->entries[p].balance
                          : pq->entries[index].balance > pq->entries[p].balance;

    if (index > 0 && ok)
    {
        swap_entries(&pq->entries[index], &pq->entries[p]);
        heapify_up(pq, p, is_min_heap);
    }
}

// Move entry down until heap property holds
static void heapify_down(PriorityQueue *pq, int index, bool is_min_heap)
{
    int left = left_child(index);
    int right = right_child(index);
    int target = index;

    bool cmpL = (left < pq->size) && (is_min_heap ? pq->entries[left].balance < pq->entries[target].balance : pq->entries[left].balance > pq->entries[target].balance);

    bool cmpR = (right < pq->size) && (is_min_heap ? pq->entries[right].balance < pq->entries[target].balance : pq->entries[right].balance > pq->entries[target].balance);

    if (cmpL)
        target = left;
    if (cmpR)
        target = right;

    if (target != index)
    {
        swap_entries(&pq->entries[index], &pq->entries[target]);
        heapify_down(pq, target, is_min_heap);
    }
}

static PriorityQueue *pq_create(int cap)
{
    PriorityQueue *pq = malloc(sizeof(PriorityQueue));
    pq->entries = malloc(sizeof(BalanceEntry) * cap);
    pq->size = 0;
    pq->capacity = cap;
    return pq;
}

static void pq_push(PriorityQueue *pq, BalanceEntry e, bool is_min_heap)
{
    if (pq->size == pq->capacity)
    {
        fprintf(stderr, "Heap full\n");
        return;
    }
    pq->entries[pq->size] = e;
    pq->size++;
    heapify_up(pq, pq->size - 1, is_min_heap);
}

static BalanceEntry pq_pop(PriorityQueue *pq, bool is_min_heap)
{
    BalanceEntry top = pq->entries[0];
    pq->entries[0] = pq->entries[pq->size - 1];
    pq->size--;
    heapify_down(pq, 0, is_min_heap);
    return top;
}

static void pq_free(PriorityQueue *pq)
{
    free(pq->entries);
    free(pq);
}


SimplifiedTransaction *solve_from_balances(float *balances, int n, int *out_count)
{

    // Separate into debtors (<0) and creditors (>0)
    PriorityQueue *debtors = pq_create(n);
    PriorityQueue *creditors = pq_create(n);

    for (int i = 0; i < n; i++)
    {
        if (balances[i] < -0.01)
            pq_push(debtors, (BalanceEntry){i, balances[i]}, true); // min-heap
        else if (balances[i] > 0.01)
            pq_push(creditors, (BalanceEntry){i, balances[i]}, false); // max-heap
    }

    // Allocate result list
    SimplifiedTransaction *res = malloc(sizeof(SimplifiedTransaction) * n);
    int count = 0;

    // Match largest debtor with largest creditor
    while (debtors->size > 0 && creditors->size > 0)
    {
        BalanceEntry d = pq_pop(debtors, true);
        BalanceEntry c = pq_pop(creditors, false);

        float amt = fminf(fabs(d.balance), c.balance);

        res[count++] = (SimplifiedTransaction){
            d.p_index, c.p_index, amt};

        d.balance += amt;
        c.balance -= amt;

        if (d.balance < -0.01)
            pq_push(debtors, d, true);
        if (c.balance > 0.01)
            pq_push(creditors, c, false);
    }

    pq_free(debtors);
    pq_free(creditors);

    *out_count = count;

    SimplifiedTransaction *final = realloc(res, count * sizeof(SimplifiedTransaction));
    return final ? final : res;
}

void free_simplified_transactions(SimplifiedTransaction *txns)
{
    if (txns)
        free(txns);
}
