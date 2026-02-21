#include "raylib.h"
#define RAYGUI_IMPLEMENTATION
#include "raygui.h"
#include "raymath.h" // <-- THIS LINE FIXES 'Clamp'

// INCLUDE OUR MODULES
#include "database.h"
#include "solver.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include <math.h> // For fabs(), sinf(), cosf(), atan2f()

// --- (Color Defines) ---
#define BG_TOP_BAR (Color){55, 44, 89, 255}
#define BG_WINDOW (Color){86, 76, 118, 255}
#define PANEL_BG (Color){245, 245, 245, 255}
#define BUTTON_ACTIVE (Color){110, 100, 200, 255}
#define INFO_BG (Color){220, 230, 255, 255}
#define INFO_TEXT (Color){50, 100, 150, 255}

// --- Define a max for our arrays ---
#define MAX_PARTICIPANTS 100

// --- Struct for Graph Visualization ---
typedef struct
{
    Vector2 position;
    char label[32];
} GraphNode;

// --- (Helper Functions) ---

void update_participant_dropdown(char *dropdownText, int numParticipants)
{
    dropdownText[0] = '\0';
    for (int i = 0; i < numParticipants && i < MAX_PARTICIPANTS; i++)
    {
        char participantStr[32];
        sprintf(participantStr, "Participant %d", i);
        strcat(dropdownText, participantStr);
        if (i < numParticipants - 1)
        {
            strcat(dropdownText, ";");
        }
    }
}

void refresh_trips_list(DbConnection *db, TripInfo **all_trips, int *trip_count)
{
    if (*all_trips != NULL)
    {
        db_free_trips(*all_trips);
        *all_trips = NULL;
    }
    *all_trips = db_get_all_trips(db, trip_count);
}

void DrawArrowLine(Vector2 start, Vector2 end, float startRadius, float endRadius, float thickness, Color color)
{
    float angle = atan2f(end.y - start.y, end.x - start.x);

    // Calculate start and end points offset by the node radius
    Vector2 lineStart = {
        start.x + cosf(angle) * (startRadius + 1.0f),
        start.y + sinf(angle) * (startRadius + 1.0f)};
    Vector2 lineEnd = {
        end.x - cosf(angle) * (endRadius + 5.0f), // Stop 5px before for the head
        end.y - sinf(angle) * (endRadius + 5.0f)};

    DrawLineEx(lineStart, lineEnd, thickness, color);
}

// --- NEW: Helper function to draw JUST THE ARROW HEAD ---
void DrawArrowHead(Vector2 start, Vector2 end, float endRadius, Color color)
{
    float angle = atan2f(end.y - start.y, end.x - start.x);
    float arrowLength = 20.0f;
    float arrowAngle = 25.0f;

    // Calculate the point where the line ends and the head begins
    Vector2 headStart = {
        end.x - cosf(angle) * (endRadius + 1.0f),
        end.y - sinf(angle) * (endRadius + 1.0f)};

    // Calculate the two "wings" of the arrowhead
    Vector2 p1 = {
        headStart.x - arrowLength * cosf(angle - (arrowAngle * DEG2RAD)),
        headStart.y - arrowLength * sinf(angle - (arrowAngle * DEG2RAD))};
    Vector2 p2 = {
        headStart.x - arrowLength * cosf(angle + (arrowAngle * DEG2RAD)),
        headStart.y - arrowLength * sinf(angle + (arrowAngle * DEG2RAD))};

    // Draw the arrowhead
    DrawLineEx(headStart, p1, 2.0f, color);
    DrawLineEx(headStart, p2, 2.0f, color);
}
int main(void)
{
    // --- 0. Database Initialization ---
    printf("Attempting to initialize database...\n");
    DbConnection *db = db_init("trips.db");
    if (db == NULL)
    {
        printf("FATAL: Could not initialize database. Exiting.\n");
        return 1;
    }

    // --- 1. Initialization ---
    const int screenWidth = 1280;
    const int screenHeight = 720;
    InitWindow(screenWidth, screenHeight, "Trip Expense Manager");
    SetTargetFPS(60);

    // --- Load Custom Font ---
    Font customFont = LoadFont("font.ttf");
    if (customFont.texture.id == 0)
    {
        printf("WARNING: Font file not found, using default font.\n");
        customFont = GetFontDefault();
    }
    GuiSetFont(customFont);
    GuiSetStyle(DEFAULT, TEXT_SIZE, 20);

    // --- 2. UI State Variables ---

    int activeNavButton = 0;

    // "Create New Trip" form state
    char tripName[64] = "trip1";
    bool tripNameEditMode = false;
    int participantCount = 4;

    // Active Trip State
    long long active_trip_id = -1;
    int active_trip_num_participants = 0;

    // "Add Transaction" form state
    char txnDescription[128] = "Dinner";
    bool txnDescriptionEditMode = false;
    char txnAmountString[32] = "50.00";
    bool txnAmountEditMode = false;
    bool txnSplitEqually = true;
    char participantsDropdown[1024] = "";
    int participantsDropdownActive = 0; // For Payer

    // Manual Split State
    char manualSplitAmounts[MAX_PARTICIPANTS][32];
    bool manualSplitEditMode[MAX_PARTICIPANTS] = {0};
    Vector2 manualSplitScroll = {0, 0};

    // "Add Direct Debt" form state
    char iouAmountString[32] = "20.00";
    bool iouAmountEditMode = false;
    int iouFromDropdownActive = 0;
    int iouToDropdownActive = 1;

    // Trip List State
    TripInfo *all_trips = NULL;
    int trip_count = 0;
    Vector2 tripListScroll = {0, 0};
    Vector2 deleteListScroll = {0, 0};

    // Transaction List State
    TransactionInfo *active_txns = NULL;
    int active_txn_count = 0;
    Vector2 txnListScroll = {0, 0};
    int active_trip_txn_count = 0; // --- NEW: Stores count for enabling buttons ---

    // "Simplify Debts" State
    SimplifiedTransaction *simplified_txns = NULL;
    int simplified_txn_count = 0;
    Vector2 simplifyListScroll = {0, 0};

    // "Graph View" State
    GraphNode *graph_nodes = NULL;
    int draggedNodeIndex = -1;

    // Delete Confirmation State
    bool showDeleteDialog = false;
    int deleteDialogResult = -1;
    long long trip_id_to_delete = -1;
    char deleteDialogMessage[256];

    // This is the variable for GuiScrollPanel
    Rectangle view = {0};

    // Load all trips at startup
    refresh_trips_list(db, &all_trips, &trip_count);

    // --- 3. Main Game Loop ---
    while (!WindowShouldClose())
    {
        // --- Delete Confirmation Logic ---
        if (deleteDialogResult == 1)
        {
            if (trip_id_to_delete != -1)
            {
                bool success = db_delete_trip(db, trip_id_to_delete);
                if (success)
                {
                    if (active_trip_id == trip_id_to_delete)
                    {
                        active_trip_id = -1;
                        active_trip_num_participants = 0;
                        active_trip_txn_count = 0; // --- NEW: Reset count ---
                        if (active_txns != NULL)
                        {
                            db_free_transactions(active_txns);
                            active_txns = NULL;
                        }
                        if (simplified_txns != NULL)
                        {
                            free_simplified_transactions(simplified_txns);
                            simplified_txns = NULL;
                        }
                        if (graph_nodes != NULL)
                        {
                            free(graph_nodes);
                            graph_nodes = NULL;
                        }
                    }
                    refresh_trips_list(db, &all_trips, &trip_count);
                }
                else
                {
                    printf("UI: Failed to delete trip.\n");
                }
            }
            showDeleteDialog = false;
            deleteDialogResult = -1;
            trip_id_to_delete = -1;
        }
        else if (deleteDialogResult == 0)
        {
            showDeleteDialog = false;
            deleteDialogResult = -1;
            trip_id_to_delete = -1;
        }

        // --- 4. Drawing ---
        BeginDrawing();
        ClearBackground(BG_WINDOW);

        // --- Top Bar ---
        DrawRectangle(0, 0, screenWidth, 80, BG_TOP_BAR);
        DrawTextEx(customFont, "Trip Expense Manager", (Vector2){25, 20}, 36, 1, WHITE);
        DrawTextEx(customFont, "Simplify group expenses and settle debts effortlessly", (Vector2){25, 55}, 14, 1, LIGHTGRAY);

        // --- Left Sidebar ---
        DrawRectangle(20, 100, 280, screenHeight - 120, PANEL_BG);
        DrawRectangleLines(20, 100, 280, screenHeight - 120, LIGHTGRAY);
        GuiGroupBox((Rectangle){30, 110, 260, 160}, "Navigation");
        if (activeNavButton == 0)
            GuiSetState(STATE_PRESSED);
        if (GuiButton((Rectangle){40, 150, 240, 40}, "All Trips"))
            activeNavButton = 0;
        GuiSetState(STATE_NORMAL);
        if (activeNavButton == 1)
            GuiSetState(STATE_PRESSED);
        if (GuiButton((Rectangle){40, 200, 240, 40}, "Create New Trip"))
            activeNavButton = 1;
        GuiSetState(STATE_NORMAL);
        if (activeNavButton == 2)
            GuiSetState(STATE_PRESSED);
        if (GuiButton((Rectangle){40, 250, 240, 40}, "Delete Trip"))
            activeNavButton = 2;
        GuiSetState(STATE_NORMAL);

        // --- UPDATED: Sidebar Logic ---
        GuiGroupBox((Rectangle){30, 290 + 20, 260, 310}, "Active Trip");

        // These buttons are enabled if a trip is active
        if (active_trip_id == -1)
            GuiSetState(STATE_DISABLED);
        if (activeNavButton == 3)
            GuiSetState(STATE_PRESSED);
        if (GuiButton((Rectangle){40, 350, 240, 40}, "Add Transaction"))
            activeNavButton = 3;
        GuiSetState(STATE_NORMAL);

        if (active_trip_id == -1)
            GuiSetState(STATE_DISABLED);
        if (activeNavButton == 6)
            GuiSetState(STATE_PRESSED);
        if (GuiButton((Rectangle){40, 400, 240, 40}, "Add Direct Debt (IOU)"))
            activeNavButton = 6;
        GuiSetState(STATE_NORMAL);

        // These buttons are only enabled if a trip is active AND has transactions
        if (active_trip_id == -1 || active_trip_txn_count == 0)
            GuiSetState(STATE_DISABLED);
        if (activeNavButton == 4)
            GuiSetState(STATE_PRESSED);
        if (GuiButton((Rectangle){40, 450, 240, 40}, "View Transactions"))
        {
            activeNavButton = 4;
            if (active_txns != NULL)
            {
                db_free_transactions(active_txns);
                active_txns = NULL;
            }
            active_txns = db_get_all_transactions(db, active_trip_id, &active_txn_count);
        }
        GuiSetState(STATE_NORMAL);

        if (active_trip_id == -1 || active_trip_txn_count == 0)
            GuiSetState(STATE_DISABLED);
        if (activeNavButton == 5)
            GuiSetState(STATE_PRESSED);
        if (GuiButton((Rectangle){40, 500, 240, 40}, "Simplify Debts"))
        {
            activeNavButton = 5;
            if (simplified_txns != NULL)
            {
                free_simplified_transactions(simplified_txns);
                simplified_txns = NULL;
            }
            if (graph_nodes != NULL)
            {
                free(graph_nodes);
                graph_nodes = NULL;
            }
            float *balances = db_calculate_balances(db, active_trip_id, active_trip_num_participants);
            if (balances != NULL)
            {
                simplified_txns = solve_from_balances(balances, active_trip_num_participants, &simplified_txn_count);
                db_free_balances(balances);
            }
        }
        GuiSetState(STATE_NORMAL);

        if (active_trip_id == -1 || active_trip_txn_count == 0)
            GuiSetState(STATE_DISABLED);
        if (activeNavButton == 7)
            GuiSetState(STATE_PRESSED);
        if (GuiButton((Rectangle){40, 550, 240, 40}, "Graph View"))
        {
            activeNavButton = 7;
            if (graph_nodes != NULL)
            {
                free(graph_nodes);
                graph_nodes = NULL;
            }
            if (simplified_txns != NULL)
            {
                free_simplified_transactions(simplified_txns);
                simplified_txns = NULL;
            }

            float *balances = db_calculate_balances(db, active_trip_id, active_trip_num_participants);
            if (balances != NULL)
            {
                simplified_txns = solve_from_balances(balances, active_trip_num_participants, &simplified_txn_count);
                db_free_balances(balances);
            }
            if (active_trip_num_participants > 0)
            {
                graph_nodes = (GraphNode *)malloc(sizeof(GraphNode) * active_trip_num_participants);
                float angle_step = 360.0f / active_trip_num_participants;
                float radius = 200.0f;
                Vector2 center = {320 + (screenWidth - 340) / 2, 100 + (screenHeight - 120) / 2};
                for (int i = 0; i < active_trip_num_participants; i++)
                {
                    float angle = (angle_step * i) * DEG2RAD;
                    graph_nodes[i].position.x = center.x + cosf(angle) * radius;
                    graph_nodes[i].position.y = center.y + sinf(angle) * radius;
                    sprintf(graph_nodes[i].label, "P%d", i);
                }
            }
        }
        GuiSetState(STATE_NORMAL);
        // --- END UPDATED SIDEBAR ---

        // --- Main Content Panel ---
        Rectangle mainPanelRec = {320, 100, screenWidth - 340, screenHeight - 120};
        DrawRectangleRec(mainPanelRec, PANEL_BG);
        DrawRectangleLinesEx(mainPanelRec, 1, LIGHTGRAY);

        // --- View Switching Logic ---

        if (activeNavButton == 0) // "All Trips" View
        {
            DrawTextEx(customFont, "All Trips", (Vector2){335, 115}, 20, 1, DARKGRAY);
            Rectangle panelRec = {340, 150, screenWidth - 380, screenHeight - 180};
            float contentHeight = (float)trip_count * 50.0f + 20.0f;
            Rectangle contentRec = {panelRec.x, panelRec.y, panelRec.width - 20, contentHeight};
            GuiScrollPanel(panelRec, NULL, contentRec, &tripListScroll, &view);
            BeginScissorMode(view.x, view.y, view.width, view.height);
            {
                if (trip_count == 0)
                {
                    DrawTextEx(customFont, "No trips found. Click 'Create New Trip' to start.", (Vector2){350, 160}, 14, 1, GRAY);
                }
                for (int i = 0; i < trip_count; i++)
                {
                    if (GuiButton((Rectangle){contentRec.x + 10, contentRec.y + 10 + (i * 50) + tripListScroll.y, contentRec.width - 20, 40}, all_trips[i].trip_name))
                    {
                        active_trip_id = all_trips[i].trip_id;
                        active_trip_num_participants = all_trips[i].num_participants;

                        // --- NEW: Get transaction count on select ---
                        active_trip_txn_count = db_get_transaction_count(db, active_trip_id);

                        update_participant_dropdown(participantsDropdown, active_trip_num_participants);
                        for (int p = 0; p < active_trip_num_participants; p++)
                        {
                            strcpy(manualSplitAmounts[p], "0.00");
                            manualSplitEditMode[p] = false;
                        }
                        activeNavButton = 3;
                        printf("UI: Selected trip '%s' (ID: %lld) with %d transactions\n", all_trips[i].trip_name, active_trip_id, active_trip_txn_count);
                    }
                }
            }
            EndScissorMode();
        }
        else if (activeNavButton == 1) // "Create New Trip" View
        {
            DrawTextEx(customFont, "Create New Trip", (Vector2){335, 115}, 20, 1, DARKGRAY);
            DrawRectangle(340, 150, screenWidth - 380, 50, INFO_BG);
            DrawRectangleLines(340, 150, screenWidth - 380, 50, INFO_TEXT);
            DrawTextEx(customFont, "Info: Start a new trip and specify the number of participants (numbered 0 to N-1).", (Vector2){350, 165}, 14, 1, INFO_TEXT);
            GuiLabel((Rectangle){340, 220, 100, 30}, "Trip Name");
            if (GuiTextBox((Rectangle){340, 250, screenWidth - 380, 40}, tripName, 64, tripNameEditMode))
            {
                tripNameEditMode = !tripNameEditMode;
            }
            GuiLabel((Rectangle){340, 310, 150, 30}, "Number of Participants");
            if (GuiSpinner((Rectangle){340, 340, 150, 40}, NULL, &participantCount, 2, 100, false))
            {
            }
            GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, ColorToInt(BUTTON_ACTIVE));
            GuiSetStyle(BUTTON, TEXT_COLOR_NORMAL, ColorToInt(WHITE));
            if (GuiButton((Rectangle){340, 410, 150, 40}, "Create Trip"))
            {
                if (strlen(tripName) > 0 && participantCount > 1)
                {
                    long long new_trip_id = db_create_trip(db, tripName, participantCount);
                    if (new_trip_id != -1)
                    {
                        refresh_trips_list(db, &all_trips, &trip_count);
                        strcpy(tripName, "");
                        participantCount = 2;
                        activeNavButton = 0;
                    }
                    else
                    {
                        printf("UI: Trip creation FAILED.\n");
                    }
                }
                else
                {
                    printf("UI: Invalid input for trip. (Need name and >1 participant)\n");
                }
            }
            GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, 0x024663ff);
            GuiSetStyle(BUTTON, TEXT_COLOR_NORMAL, 0x81c0d1ff);
        }
        else if (activeNavButton == 2) // "Delete Trip" View
        {
            DrawTextEx(customFont, "Delete Trip", (Vector2){335, 115}, 20, 1, DARKGRAY);
            DrawTextEx(customFont, "Select a trip to permanently delete it.", (Vector2){335, 140}, 14, 1, RED);
            Rectangle panelRec = {340, 170, screenWidth - 380, screenHeight - 200};
            float contentHeight = (float)trip_count * 50.0f + 20.0f;
            Rectangle contentRec = {panelRec.x, panelRec.y, panelRec.width - 20, contentHeight};
            GuiScrollPanel(panelRec, NULL, contentRec, &deleteListScroll, &view);
            BeginScissorMode(view.x, view.y, view.width, view.height);
            {
                if (trip_count == 0)
                {
                    DrawTextEx(customFont, "No trips found.", (Vector2){350, 180}, 14, 1, GRAY);
                }
                for (int i = 0; i < trip_count; i++)
                {
                    char tripLabel[128];
                    sprintf(tripLabel, "%s (ID: %lld, %d participants)", all_trips[i].trip_name, all_trips[i].trip_id, all_trips[i].num_participants);
                    DrawTextEx(customFont, tripLabel, (Vector2){contentRec.x + 10, contentRec.y + 15 + (i * 50) + deleteListScroll.y}, 16, 1, DARKGRAY);
                    GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, (int)ColorToInt(MAROON));
                    GuiSetStyle(BUTTON, TEXT_COLOR_NORMAL, (int)ColorToInt(WHITE));
                    if (GuiButton((Rectangle){contentRec.x + contentRec.width - 100, contentRec.y + 10 + (i * 50) + deleteListScroll.y, 80, 30}, "Delete"))
                    {
                        trip_id_to_delete = all_trips[i].trip_id;
                        sprintf(deleteDialogMessage, "Are you sure you want to delete '%s'?\n\nThis action cannot be undone.", all_trips[i].trip_name);
                        showDeleteDialog = true;
                    }
                    GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, 0x024663ff);
                    GuiSetStyle(BUTTON, TEXT_COLOR_NORMAL, 0x81c0d1ff);
                }
            }
            EndScissorMode();
        }
        else if (activeNavButton == 3 && active_trip_id != -1) // "Add Transaction" View
        {
            DrawTextEx(customFont, "Add New Transaction", (Vector2){335, 115}, 20, 1, DARKGRAY);
            GuiLabel((Rectangle){340, 160, 100, 30}, "Description");
            if (GuiTextBox((Rectangle){340, 190, screenWidth - 380, 40}, txnDescription, 128, txnDescriptionEditMode))
            {
                txnDescriptionEditMode = !txnDescriptionEditMode;
            }
            GuiLabel((Rectangle){340, 250, 100, 30}, "Amount");
            if (GuiTextBox((Rectangle){340, 280, 150, 40}, txnAmountString, 32, txnAmountEditMode))
            {
                txnAmountEditMode = !txnAmountEditMode;
            }
            GuiLabel((Rectangle){510, 250, 100, 30}, "Paid by");
            GuiComboBox((Rectangle){510, 280, 200, 40}, participantsDropdown, &participantsDropdownActive);
            GuiLabel((Rectangle){340, 340, 100, 30}, "Split");
            if (GuiCheckBox((Rectangle){340, 370, 20, 20}, "Split equally", &txnSplitEqually))
            {
            }

            float saveButtonY;

            if (txnSplitEqually)
            {
                saveButtonY = 430;
            }
            else
            {
                saveButtonY = 610;
                GuiGroupBox((Rectangle){340, 400, screenWidth - 380, 200}, NULL);
                Rectangle panelRec = {340, 400, screenWidth - 380, 200};
                float contentHeight = (float)active_trip_num_participants * 40.0f + 20.0f;
                Rectangle contentRec = {panelRec.x, panelRec.y, panelRec.width - 20, contentHeight};
                GuiScrollPanel(panelRec, NULL, contentRec, &manualSplitScroll, &view);
                BeginScissorMode(view.x, view.y, view.width, view.height);
                {
                    for (int i = 0; i < active_trip_num_participants; i++)
                    {
                        char label[64];
                        sprintf(label, "Participant %d", i);
                        GuiLabel((Rectangle){contentRec.x + 10, contentRec.y + 10 + (i * 40) + manualSplitScroll.y, 150, 30}, label);

                        if (GuiTextBox((Rectangle){contentRec.x + 170, contentRec.y + 10 + (i * 40) + manualSplitScroll.y, 120, 30}, manualSplitAmounts[i], 32, manualSplitEditMode[i]))
                        {
                            manualSplitEditMode[i] = !manualSplitEditMode[i];
                        }
                    }
                }
                EndScissorMode();
            }

            GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, ColorToInt(BUTTON_ACTIVE));
            GuiSetStyle(BUTTON, TEXT_COLOR_NORMAL, ColorToInt(WHITE));

            if (GuiButton((Rectangle){340, saveButtonY, 180, 40}, "Save Transaction"))
            {
                float amount = (float)atof(txnAmountString);
                if (strlen(txnDescription) == 0)
                {
                    printf("UI Error: Description cannot be empty.\n");
                }
                else if (amount <= 0)
                {
                    printf("UI Error: Amount must be greater than 0.\n");
                }
                else if (txnSplitEqually)
                {
                    bool success = db_add_transaction(db, active_trip_id, txnDescription, amount, participantsDropdownActive);
                    if (success)
                    {
                        printf("UI: Transaction saved successfully!\n");
                        active_trip_txn_count++; // --- NEW: Increment count ---
                        strcpy(txnDescription, "");
                        strcpy(txnAmountString, "0.00");
                        participantsDropdownActive = 0;
                    }
                    else
                    {
                        printf("UI: FAILED to save transaction.\n");
                    }
                }
                else
                {
                    float total_split = 0;
                    float split_amounts[MAX_PARTICIPANTS];
                    for (int i = 0; i < active_trip_num_participants; i++)
                    {
                        split_amounts[i] = (float)atof(manualSplitAmounts[i]);
                        total_split += split_amounts[i];
                    }
                    if (fabs(total_split - amount) > 0.01)
                    {
                        printf("UI Error: Manual splits (%.2f) do not add up to total amount (%.2f).\n", total_split, amount);
                    }
                    else
                    {
                        bool success = db_add_transaction_manual(
                            db,
                            active_trip_id,
                            txnDescription,
                            amount,
                            participantsDropdownActive,
                            split_amounts,
                            active_trip_num_participants);
                        if (success)
                        {
                            printf("UI: Manual split transaction saved!\n");
                            active_trip_txn_count++; // --- NEW: Increment count ---
                            strcpy(txnDescription, "");
                            strcpy(txnAmountString, "0.00");
                            participantsDropdownActive = 0;
                            for (int p = 0; p < active_trip_num_participants; p++)
                            {
                                strcpy(manualSplitAmounts[p], "0.00");
                                manualSplitEditMode[p] = false;
                            }
                        }
                        else
                        {
                            printf("UI: FAILED to save manual split transaction.\n");
                        }
                    }
                }
            }
            GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, 0x024663ff);
            GuiSetStyle(BUTTON, TEXT_COLOR_NORMAL, 0x81c0d1ff);
        }
        else if (activeNavButton == 6 && active_trip_id != -1) // "Add Direct Debt" View
        {
            DrawTextEx(customFont, "Add Direct Debt (IOU)", (Vector2){335, 115}, 20, 1, DARKGRAY);
            GuiLabel((Rectangle){340, 160, 100, 30}, "Amount");
            if (GuiTextBox((Rectangle){340, 190, 150, 40}, iouAmountString, 32, iouAmountEditMode))
            {
                iouAmountEditMode = !iouAmountEditMode;
            }
            GuiLabel((Rectangle){340, 250, 200, 30}, "From (Owes)");
            GuiComboBox((Rectangle){340, 280, 200, 40}, participantsDropdown, &iouFromDropdownActive);
            GuiLabel((Rectangle){560, 250, 200, 30}, "To (Is Owed)");
            GuiComboBox((Rectangle){560, 280, 200, 40}, participantsDropdown, &iouToDropdownActive);
            GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, ColorToInt(BUTTON_ACTIVE));
            GuiSetStyle(BUTTON, TEXT_COLOR_NORMAL, ColorToInt(WHITE));
            if (GuiButton((Rectangle){340, 350, 150, 40}, "Save Debt"))
            {
                float amount = (float)atof(iouAmountString);
                if (amount <= 0)
                {
                    printf("UI Error: Amount must be greater than 0.\n");
                }
                else if (iouFromDropdownActive == iouToDropdownActive)
                {
                    printf("UI Error: 'From' and 'To' must be different participants.\n");
                }
                else
                {
                    bool success = db_add_direct_debt(db, active_trip_id, amount, iouFromDropdownActive, iouToDropdownActive);
                    if (success)
                    {
                        printf("UI: Direct debt saved successfully!\n");
                        active_trip_txn_count++; // --- NEW: Increment count ---
                        strcpy(iouAmountString, "0.00");
                    }
                    else
                    {
                        printf("UI: FAILED to save direct debt.\n");
                    }
                }
            }
            GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, 0x024663ff);
            GuiSetStyle(BUTTON, TEXT_COLOR_NORMAL, 0x81c0d1ff);
        }
        else if (activeNavButton == 4 && active_trip_id != -1) // "View Transactions" View
        {
            DrawTextEx(customFont, "View Transactions", (Vector2){335, 115}, 20, 1, DARKGRAY);

            Rectangle panelRec = {340, 150, screenWidth - 380, screenHeight - 180};
            float contentHeight = (float)active_txn_count * 60.0f + 20.0f;
            Rectangle contentRec = {panelRec.x, panelRec.y, panelRec.width - 20, contentHeight};

            GuiScrollPanel(panelRec, NULL, contentRec, &txnListScroll, &view);

            BeginScissorMode(view.x, view.y, view.width, view.height);
            {
                if (active_txn_count == 0)
                {
                    DrawTextEx(customFont, "No transactions found for this trip.", (Vector2){350, 160}, 14, 1, GRAY);
                }

                for (int i = 0; i < active_txn_count; i++)
                {
                    TransactionInfo *txn = &active_txns[i];

                    Rectangle itemRec = {contentRec.x + 10, contentRec.y + 10 + (i * 60) + txnListScroll.y, contentRec.width - 20, 50};
                    DrawRectangleRec(itemRec, Fade(LIGHTGRAY, 0.4f));
                    DrawRectangleLinesEx(itemRec, 1, GRAY);

                    DrawTextEx(customFont, txn->description, (Vector2){itemRec.x + 10, itemRec.y + 5}, 20, 1, BLACK);

                    char details[128];
                    sprintf(details, "%.2f paid by Participant %d", txn->amount_paid, txn->payer_index);
                    DrawTextEx(customFont, details, (Vector2){itemRec.x + 10, itemRec.y + 25}, 16, 1, DARKGRAY);
                }
            }
            EndScissorMode();
        }
        else if (activeNavButton == 5 && active_trip_id != -1) // "Simplify Debts" View
        {
            DrawTextEx(customFont, "Simplify Debts", (Vector2){335, 115}, 20, 1, DARKGRAY);

            Rectangle panelRec = {340, 150, screenWidth - 380, screenHeight - 180};
            float contentHeight = (float)simplified_txn_count * 60.0f + 20.0f;
            Rectangle contentRec = {panelRec.x, panelRec.y, panelRec.width - 20, contentHeight};

            GuiScrollPanel(panelRec, NULL, contentRec, &simplifyListScroll, &view);

            BeginScissorMode(view.x, view.y, view.width, view.height);
            {
                if (simplified_txn_count == 0)
                {
                    DrawTextEx(customFont, "All debts are settled!", (Vector2){350, 160}, 14, 1, GRAY);
                }

                for (int i = 0; i < simplified_txn_count; i++)
                {
                    SimplifiedTransaction *txn = &simplified_txns[i];

                    Rectangle itemRec = {contentRec.x + 10, contentRec.y + 10 + (i * 60) + simplifyListScroll.y, contentRec.width - 20, 50};
                    DrawRectangleRec(itemRec, Fade(LIME, 0.4f));
                    DrawRectangleLinesEx(itemRec, 1, DARKGREEN);

                    char debt_text[256];
                    sprintf(debt_text, "Participant %d  owes  Participant %d", txn->from_index, txn->to_index);
                    DrawTextEx(customFont, debt_text, (Vector2){itemRec.x + 10, itemRec.y + 12}, 20, 1, DARKGREEN);

                    char amount_text[64];
                    sprintf(amount_text, "%.2f", txn->amount);
                    DrawTextEx(customFont, amount_text, (Vector2){itemRec.x + itemRec.width - 150, itemRec.y + 12}, 20, 1, BLACK);
                }
            }
            EndScissorMode();
        }
        else if (activeNavButton == 7 && active_trip_id != -1)
        {
            DrawTextEx(customFont, "Debt Graph (Click and drag nodes)", (Vector2){335, 115}, 20, 1, DARKGRAY);

            // --- Handle Mouse Drag Logic (Unchanged) ---
            if (graph_nodes != NULL)
            {
                if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
                {
                    for (int i = 0; i < active_trip_num_participants; i++)
                    {
                        if (CheckCollisionPointCircle(GetMousePosition(), graph_nodes[i].position, 30))
                        {
                            draggedNodeIndex = i;
                            break;
                        }
                    }
                }
                if (IsMouseButtonDown(MOUSE_LEFT_BUTTON) && draggedNodeIndex != -1)
                {
                    Vector2 mousePos = GetMousePosition();
                    float newX = Clamp(mousePos.x, mainPanelRec.x + 30, mainPanelRec.x + mainPanelRec.width - 30);
                    float newY = Clamp(mousePos.y, mainPanelRec.y + 30, mainPanelRec.y + mainPanelRec.height - 30);
                    graph_nodes[draggedNodeIndex].position = (Vector2){newX, newY};
                }
                if (IsMouseButtonReleased(MOUSE_LEFT_BUTTON))
                {
                    draggedNodeIndex = -1;
                }
            }

            // --- NEW DRAW ORDER ---

            // 1. Draw all Edges (Lines ONLY)
            if (simplified_txns != NULL)
            {
                for (int i = 0; i < simplified_txn_count; i++)
                {
                    SimplifiedTransaction *txn = &simplified_txns[i];
                    Vector2 startPos = graph_nodes[txn->from_index].position;
                    Vector2 endPos = graph_nodes[txn->to_index].position;

                    // Draw just the line, from edge to edge
                    DrawArrowLine(startPos, endPos, 30.0f, 30.0f, 2.0f, MAROON);
                }
            }

            // 2. Draw all Nodes (On top of lines)
            if (graph_nodes != NULL)
            {
                for (int i = 0; i < active_trip_num_participants; i++)
                {
                    Color nodeColor = (i == draggedNodeIndex) ? YELLOW : BUTTON_ACTIVE;
                    DrawCircleV(graph_nodes[i].position, 30, nodeColor);
                    DrawCircleLines(graph_nodes[i].position.x, graph_nodes[i].position.y, 30, DARKGRAY);
                    Vector2 textSize = MeasureTextEx(customFont, graph_nodes[i].label, 20, 1);
                    DrawTextEx(customFont, graph_nodes[i].label,
                               (Vector2){graph_nodes[i].position.x - textSize.x / 2, graph_nodes[i].position.y - textSize.y / 2},
                               20, 1, WHITE);
                }
            }

            // 3. Draw all Arrowheads (On top of destination node)
            if (simplified_txns != NULL)
            {
                for (int i = 0; i < simplified_txn_count; i++)
                {
                    SimplifiedTransaction *txn = &simplified_txns[i];
                    Vector2 startPos = graph_nodes[txn->from_index].position;
                    Vector2 endPos = graph_nodes[txn->to_index].position;

                    DrawArrowHead(startPos, endPos, 30.0f, MAROON);

                    // 4. Draw all text
                    char amount_text[64];
                    sprintf(amount_text, "%.2f", txn->amount);
                    float angle = atan2f(endPos.y - startPos.y, endPos.x - startPos.x);
                    Vector2 textPos = {(startPos.x + endPos.x) / 2, (startPos.y + endPos.y) / 2};
                    textPos.x += sinf(angle) * 15;
                    textPos.y -= cosf(angle) * 15;

                    DrawTextEx(customFont, amount_text, textPos, 16, 1, BLACK);
                }
            }
        }
        else // Default "empty" state
        {
            DrawTextEx(customFont, "No active trip. Create or select a trip.", (Vector2){335, 115}, 20, 1, DARKGRAY);
        }

        // --- Draw UI Modals ---
        if (showDeleteDialog)
        {
            DrawRectangle(0, 0, screenWidth, screenHeight, Fade(BLACK, 0.7f));
            deleteDialogResult = GuiMessageBox(
                (Rectangle){(screenWidth - 400) / 2, (screenHeight - 200) / 2, 400, 200},
                "Confirm Delete",
                deleteDialogMessage,
                "Yes;No");
        }

        EndDrawing();
    }

    // --- 5. De-Initialization ---
    UnloadFont(customFont);
    db_free_trips(all_trips);
    if (active_txns != NULL)
        db_free_transactions(active_txns);
    if (simplified_txns != NULL)
        free_simplified_transactions(simplified_txns);
    if (graph_nodes != NULL)
        free(graph_nodes);
    db_close(db);
    CloseWindow();

    return 0;
}