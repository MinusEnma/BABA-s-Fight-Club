#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include "../player/player.h"
#include "../dice/dice.h"

// Display error message and terminate program.
void die_with_error(char *error_msg) {
    printf("%s\n", error_msg);
    exit(-1);
}

// Send message to client.
void send_message(int client_sock, const char *message) {
    if (send(client_sock, message, strlen(message), 0) < 0) {
        die_with_error("Error: send() Failed.");
    }
}

// Send a combat message to both players.
void broadcast_message(
    int client_sock1,
    int client_sock2,
    const char *message
) {
    printf("%s", message);

    send_message(client_sock1, message);
    send_message(client_sock2, message);
}

// Log detailed combat information on the server,
// while sending simplified information to both clients.
void broadcast_combat_message(
    int client_sock1,
    int client_sock2,
    const char *server_message,
    const char *client_message
) {
    printf("%s", server_message);

    send_message(client_sock1, client_message);
    send_message(client_sock2, client_message);
}

// Receive one line of text from client.
int receive_line(int client_sock, char *buffer, int size) {
    int i = 0;
    char ch;

    while (i < size - 1) {
        int n = recv(client_sock, &ch, 1, 0);

        // Return -1 only when the connection is closed or an error occurs.
        if (n <= 0) {
            return -1;
        }

        // A newline ends the current line.
        if (ch == '\n') {
            break;
        }

        buffer[i++] = ch;
    }

    buffer[i] = '\0';
    return i;
}

// Clear the terminal screen.
void clear_screen(void) {
    printf("\033[2J\033[H");
    fflush(stdout);
}

// Convert selection number into fighting style.
const char *get_style_name(int selection) {
    switch (selection) {
        case 1: return "Boxing";
        case 2: return "Muay Thai";
        case 3: return "Taekwondo";
        case 4: return "Brazilian Jiu-Jitsu";
        case 5: return "Karate";
        default: return "Unknown";
    }
}

// Send a player's hand to their respective client.
void send_player_hand(int client_sock, Player *player) {
    char message[256];

    send_message(client_sock,
        "===== YOUR HAND =====\n");

    char energy_message[64];

    snprintf(energy_message, sizeof(energy_message),
             "Available Energy: %d\n", player->energy);

    send_message(client_sock, energy_message);

    for (int i = 0; i < player->hand_count; i++) {

        // Retrieve card information using its ID.
        const Card *card = card_get(player->hand[i]);

        if (card == NULL) {
            continue;
        }
        
        if (card->type == CARD_ATTACK) {
            snprintf(message, sizeof(message),
                 "%d. %-23s | %-61s | Energy: %-2d | Base Damage: %-3d | Stagger Damage: %d\n",
                 i + 1,
                 card->name,
                 card->description,
                 card->energy_cost,
                 card->damage,
                 card->stagger_damage);
        }
        else if (card->type == CARD_BLOCK){
            snprintf(message, sizeof(message),
                 "%d. %-23s | %-61s | Energy: %-2d | Base Block: %d\n",
                 i + 1,
                 card->name,
                 card->description,
                 card->energy_cost,
                 card->defense_value);
        }
        else if (card->type == CARD_EVADE){
            snprintf(message, sizeof(message),
                 "%d. %-23s | %-61s | Energy: %-2d | Base Evade: %d\n",
                 i + 1,
                 card->name,
                 card->description,
                 card->energy_cost,
                 card->defense_value);
        }
        

        send_message(client_sock, message);
    }

    send_message(client_sock, "END OF HAND\n");
}


// Send the available draft cards to one player.
void send_draft_options(int client_sock, Player *player,
                        uint8_t *pool, int *pool_count) {
    char message[256];

    *pool_count = card_pool_for_style(
        (FightingStyle)player->style,
        pool,
        CARD_COUNT
    );

    send_message(client_sock, "DRAFT_START\n");

    if (*pool_count <= 0) {
        send_message(client_sock,
            "DRAFT_SKIPPED: No cards available for this fighting style.\n");
        send_message(client_sock, "END OF DRAFT OPTIONS\n");
        return;
    }

    for (int i = 0; i < *pool_count; i++) {
        const Card *card = card_get(pool[i]);

        if (card == NULL) {
            continue;
        }

        if (card->type == CARD_ATTACK) {
            snprintf(message, sizeof(message),
                 "%d. %-23s | %-61s | Energy: %-2d | Base Damage: %-3d | Stagger Damage: %d\n",
                 i + 1,
                 card->name,
                 card->description,
                 card->energy_cost,
                 card->damage,
                 card->stagger_damage);
        }
        else if (card->type == CARD_BLOCK){
            snprintf(message, sizeof(message),
                 "%d. %-23s | %-61s | Energy: %-2d | Base Block: %d\n",
                 i + 1,
                 card->name,
                 card->description,
                 card->energy_cost,
                 card->defense_value);
        }
        else if (card->type == CARD_EVADE){
            snprintf(message, sizeof(message),
                 "%d. %-23s | %-61s | Energy: %-2d | Base Evade: %d\n",
                 i + 1,
                 card->name,
                 card->description,
                 card->energy_cost,
                 card->defense_value);
        }

        send_message(client_sock, message);
    }

    send_message(client_sock, "END OF DRAFT OPTIONS\n");
}

// Handle one player's two draft selections.
int draft_player(int client_sock, Player *player,
                 uint8_t *pool, int pool_count) {
    char command[256];
    char message[128];
    uint8_t selected[2];
    int selected_count = 0;

    while (selected_count < 2) {
        int n = receive_line(client_sock, command, sizeof(command));

        if (n <= 0) {
            return 0;
        }

        int choice;
        char extra;

        // Only accept commands in the format: DRAFT <number>
        if (sscanf(command, "DRAFT %d %c", &choice, &extra) != 1) {
            send_message(client_sock,
                "DRAFT_INVALID: Use DRAFT followed by a card number.\n");
            continue;
        }

        if (choice < 1 || choice > pool_count) {
            send_message(client_sock,
                "DRAFT_INVALID: Invalid card number.\n");
            continue;
        }

        uint8_t card_id = pool[choice - 1];

        // Prevent selecting the same card twice in one draft.
        if (selected_count > 0 && card_id == selected[0]) {
            send_message(client_sock,
                "DRAFT_INVALID: You already selected that card.\n");
            continue;
        }

        if (!player_add_drafted_card(player, card_id)) {
            send_message(client_sock,
                "DRAFT_INVALID: Unable to add that card.\n");
            continue;
        }

        selected[selected_count++] = card_id;

        const Card *card = card_get(card_id);

        printf("Player drafted: %s\n", card->name);

        snprintf(message, sizeof(message),
                 "DRAFT_SELECTED: %s (%d/2)\n",
                 card->name,
                 selected_count);

        send_message(client_sock, message);
    }

    return 1;
}

// Coordinate the draft phase for both players.
int draft_phase(int client_sock1, int client_sock2,
                Player *player1, Player *player2) {
    uint8_t pool1[CARD_COUNT];
    uint8_t pool2[CARD_COUNT];
    int pool_count1 = 0;
    int pool_count2 = 0;

    int total1 = player1->deck_count + player1->discard_count
               + player1->hand_count + player1->combo_count;

    int total2 = player2->deck_count + player2->discard_count
               + player2->hand_count + player2->combo_count;

    // Each player needs room for exactly two new cards.
    if (MAX_DECK - total1 < 2) {
        send_message(client_sock1,
            "DRAFT_START\n"
            "DRAFT_SKIPPED: Not enough deck space for two cards.\n"
            "END OF DRAFT OPTIONS\n");
    } else {
        send_draft_options(client_sock1, player1, pool1, &pool_count1);
    }

    if (MAX_DECK - total2 < 2) {
        send_message(client_sock2,
            "DRAFT_START\n"
            "DRAFT_SKIPPED: Not enough deck space for two cards.\n"
            "END OF DRAFT OPTIONS\n");
    } else {
        send_draft_options(client_sock2, player2, pool2, &pool_count2);
    }

    printf("\n======= CARD DRAFT PHASE =======\n");

    // Player 1 makes their selections.
    if (pool_count1 > 0) {
        if (!draft_player(client_sock1, player1, pool1, pool_count1)) {
            printf("Player 1 disconnected during drafting.\n");
            return 0;
        }
    }

    // Player 2 makes their selections.
    if (pool_count2 > 0) {
        if (!draft_player(client_sock2, player2, pool2, pool_count2)) {
            printf("Player 2 disconnected during drafting.\n");
            return 0;
        }
    }

    send_message(client_sock1, "DRAFT_COMPLETE\n");
    send_message(client_sock2, "DRAFT_COMPLETE\n");

    printf("Both players completed the draft.\n");

    return 1;
}


// Update a player's highest raw dice roll.
void record_highest_roll(Player *player, int raw_roll) {
    if (raw_roll > player->match_stats.highest_roll) {
        player->match_stats.highest_roll = raw_roll;
    }
}

// Execute one selected action.
void execute_action(
    Player *attacker,
    Player *defender,
    int action_number,
    int client_sock1,
    int client_sock2
) {
    // Stop the action if either player has been defeated.
    if (attacker->hp <= 0 || defender->hp <= 0) {
        return;
    }

    uint8_t card_id = attacker->combo[action_number];
    const Card *card = card_get(card_id);

    char message[256];
    char client_message[256];

    if (card == NULL) {
        snprintf(message, sizeof(message),
                 "%s has an invalid card in their action queue.\n",
                 attacker->name);

        broadcast_combat_message(
            client_sock1,
            client_sock2,
            message,
            "An invalid action was skipped.\n"
        );
        return;
    }

    snprintf(message, sizeof(message),
    "%s uses %s!\n",
    attacker->name, card->name);

    snprintf(client_message, sizeof(client_message),
        "%s: %s\n",
        attacker->name, card->name);

    broadcast_combat_message(
        client_sock1,
        client_sock2,
        message,
        client_message
    );

    // Activate defensive cards.
    if (card->type == CARD_BLOCK || card->type == CARD_EVADE) {

        int defense_roll = 0;
        int defense_total = 0;

        player_activate_defense(
            attacker,
            card,
            &defense_roll,
            &defense_total
        );

        if (card->type == CARD_BLOCK) {

            record_highest_roll(attacker, defense_roll);

            snprintf(message, sizeof(message),
                "Block roll: %d\nBlock total: %d\n",
                defense_roll,
                defense_total
            );

            snprintf(client_message, sizeof(client_message),
                "Block: %d(+%d)\n",
                card->defense_value,
                defense_roll
            );
        }
        else {
            snprintf(message, sizeof(message),
                "Evade roll: %d\nEvade total: %d\n",
                defense_roll,
                defense_total
            );

            snprintf(client_message, sizeof(client_message),
                "Evade: %d\n",
                defense_total
            );
        }

        if (card->type == CARD_BLOCK) {
            broadcast_combat_message(
                client_sock1,
                client_sock2,
                message,
                client_message
            );
        }
        else {
            // Only display Evade activation details on the server.
            printf("%s", message);
        }
    }

    // Process attack cards.
    else if (card->type == CARD_ATTACK) {

        int attack_roll = player_roll_card(attacker, card);

        bool defender_was_stunned = player_is_stunned(defender);

        HitResult result = player_receive_attack(defender, card, attack_roll);

        // Record the attacker's raw dice roll.
        record_highest_roll(attacker, attack_roll);

        // Track the attacker's highest calculated damage.
        if (result.attack_total > attacker->match_stats.highest_damage) {
            attacker->match_stats.highest_damage = result.attack_total;
        }

        // Count attacks that actually reduce the opponent's HP.
        if (result.hp_lost > 0) {
            attacker->match_stats.successful_attacks++;
        }

        // Record the defender's evade roll, if an Evade check occurred.
        if (result.evade_checked) {
            record_highest_roll(defender, result.evade_roll);
        }

        // Count successful dodges.
        if (result.evaded) {
            defender->match_stats.successful_dodges++;
        }

        // Count blocks that completely absorb an attack.
        if (!result.evaded &&
            result.attack_total > 0 &&
            result.blocked == result.attack_total) {

            defender->match_stats.successful_blocks++;
        }

        if (result.evade_checked) {
            snprintf(message, sizeof(message),
                "Attack roll: %d\n"
                "Attack total: %d\n"
                "Evade roll: %d\n"
                "Evade total: %d\n"
                "Result: %s\n"
                "Blocked damage: %d\n"
                "HP damage: %d\n"
                "%s HP remaining: %d\n"
                "%s stagger remaining: %d\n",
                attack_roll,
                result.attack_total,
                result.evade_roll,
                result.evade_total,
                result.evaded ? "Dodged" : "Hit",
                result.blocked,
                result.hp_lost,
                defender->name,
                defender->hp,
                defender->name,
                defender->stagger
            );

            snprintf(client_message, sizeof(client_message),
                "Attack: %d(+%d)\n"
                "Evade: %d(+%d)\n"
                "%s!\n"
                "%s HP: %d | Stagger: %d\n",
                result.attack_base,
                result.attack_roll,
                result.evade_base,
                result.evade_roll,
                result.evaded ? "Dodged" : "Hit",
                defender->name,
                defender->hp,
                defender->stagger
            );
        }
        else {
            snprintf(message, sizeof(message),
                "Attack roll: %d\n"
                "Attack total: %d\n"
                "Blocked damage: %d\n"
                "HP damage: %d\n"
                "%s HP remaining: %d\n"
                "%s stagger remaining: %d\n",
                attack_roll,
                result.attack_total,
                result.blocked,
                result.hp_lost,
                defender->name,
                defender->hp,
                defender->name,
                defender->stagger
            );

            snprintf(client_message, sizeof(client_message),
                "Attack: %d(+%d)\n"
                "Hit!\n"
                "%s HP: %d | Stagger: %d\n",
                result.attack_base,
                result.attack_roll,
                defender->name,
                defender->hp,
                defender->stagger
            );
        }

        broadcast_combat_message(
            client_sock1,
            client_sock2,
            message,
            client_message
        );

        // Announce when the defender becomes staggered.
        if (!defender_was_stunned && player_is_stunned(defender)) {
            snprintf(message, sizeof(message),
                "%s has reached 0 stagger and is now STAGGERED.\n"
                "Their remaining actions are cancelled for this round.\n",
                defender->name
            );

            snprintf(client_message, sizeof(client_message),
                "%s is STAGGERED!\n"
                "No more actions this round.\n",
                defender->name
            );

            broadcast_combat_message(
                client_sock1,
                client_sock2,
                message,
                client_message
            );
        }
    }
}


// Resolve both players' selected action sequences.
void resolve_combat(
    Player *player1,
    Player *player2,
    int client_sock1,
    int client_sock2
) {
    int p1_index = 0;
    int p2_index = 0;

    broadcast_message(client_sock1, client_sock2,
        "\n====================================\n"
        "           COMBAT BEGINS\n"
        "====================================\n");

    while ((p1_index < player1->combo_count ||
            p2_index < player2->combo_count) &&
        player1->hp > 0 &&
        player2->hp > 0) {

        broadcast_message(client_sock1, client_sock2,
            "\n---------- NEW EXCHANGE ----------\n");

        usleep(500000);

        // Check whether both players still have an action.
        int p1_has_action = p1_index < player1->combo_count;
        int p2_has_action = p2_index < player2->combo_count;

        // CASE 0: Handle active Evade.

        // If Player 1 has Evade but Player 2 has no actions left,
        // discard the queued Evade card and end the stance.
        if (player1->evade > 0 && !p2_has_action) {
            player1->evade = 0;
            player1->evade_dice_min = 0;
            player1->evade_dice_max = 0;

            if (p1_has_action) {
                p1_index++;
            }

            broadcast_combat_message(
                client_sock1,
                client_sock2,
                "Player 1's Evade stance has ended because Player 2 has no remaining actions.\n"
                "Player 1's queued Evade card is discarded.\n",
                "Player 1's Evade ends. Card discarded.\n"
            );
        }

        // Same rule for Player 2.
        if (player2->evade > 0 && !p1_has_action) {
            player2->evade = 0;
            player2->evade_dice_min = 0;
            player2->evade_dice_max = 0;

            if (p2_has_action) {
                p2_index++;
            }

            broadcast_combat_message(
                client_sock1,
                client_sock2,
                "Player 2's Evade stance has ended because Player 1 has no remaining actions.\n"
                "Player 2's queued Evade card is discarded.\n",
                "Player 2's Evade ends. Card discarded.\n"
            );
        }

        // Recheck action availability after possible discards.
        p1_has_action = p1_index < player1->combo_count;
        p2_has_action = p2_index < player2->combo_count;

        // Stop combat if both players have exhausted their actions.
        if (!p1_has_action && !p2_has_action) {
            break;
        }

        // Safeguard: both players should not normally have
        // active Evade at the same time.
        if (player1->evade > 0 && player2->evade > 0 &&
            p1_has_action && p2_has_action) {

            player1->evade = 0;
            player1->evade_dice_min = 0;
            player1->evade_dice_max = 0;

            player2->evade = 0;
            player2->evade_dice_min = 0;
            player2->evade_dice_max = 0;

            broadcast_combat_message(
                client_sock1,
                client_sock2,
                "Both players had active Evade stances while both still had queued actions.\n"
                "Both Evade stances are cancelled, and both queued cards are discarded.\n",
                "Both Evades cancelled. Cards discarded.\n"
            );

            p1_index++;
            p2_index++;

            player_end_turn(player1);
            player_end_turn(player2);

            continue;
        }

        // Player 1 is evading: pause their action sequence.
        if (player1->evade > 0 && p2_has_action) {
            const Card *p2_card =
                card_get(player2->combo[p2_index]);

            if (p2_card == NULL) {
                broadcast_combat_message(
                    client_sock1,
                    client_sock2,
                    "Player 2 has an invalid card while Player 1 is evading.\n",
                    "An invalid action was skipped.\n"
                );
            }
            else if (p2_card->type == CARD_ATTACK) {
                // Player 2 attacks while Player 1 maintains Evade.
                execute_action(
                    player2, player1, p2_index,
                    client_sock1, client_sock2);
            }
            else {
                // Both defensive cards are discarded.
                char message[256];

                snprintf(message, sizeof(message),
                    "%s played %s while %s had an active Evade stance.\n"
                    "Because the played card is not an attack, both defensive cards are discarded.\n",
                    player2->name,
                    p2_card->name,
                    player1->name
                );

                broadcast_combat_message(
                    client_sock1,
                    client_sock2,
                    message,
                    "Both defensive cards discarded.\n"
                );

                // End Player 1's Evade stance.
                player1->evade = 0;
                player1->evade_dice_min = 0;
                player1->evade_dice_max = 0;
            }

            // Player 2 consumes their action.
            p2_index++;

            // Consume Slip Dodge only if Evade ended.
            // Otherwise, keep it at the front of the queue.
            if (player1->evade == 0 && p1_has_action) {
                p1_index++;
            }

            player_end_turn(player1);
            player_end_turn(player2);

            continue;
        }

        // Player 2 is evading: pause their action sequence.
        if (player2->evade > 0 && p1_has_action) {
            const Card *p1_card =
                card_get(player1->combo[p1_index]);

            if (p1_card == NULL) {
                broadcast_combat_message(
                    client_sock1,
                    client_sock2,
                    "Player 1 has an invalid card while Player 2 is evading.\n",
                    "An invalid action was skipped.\n"
                );
            }
            else if (p1_card->type == CARD_ATTACK) {
                // Player 1 attacks while Player 2 maintains Evade.
                execute_action(
                    player1, player2, p1_index,
                    client_sock1, client_sock2);
            }
            else {
                // Both defensive cards are discarded.
                char message[256];

                snprintf(message, sizeof(message),
                    "%s played %s while %s had an active Evade stance.\n"
                    "Because the played card is not an attack, both defensive cards are discarded.\n",
                    player1->name,
                    p1_card->name,
                    player2->name
                );

                broadcast_combat_message(
                    client_sock1,
                    client_sock2,
                    message,
                    "Both defensive cards discarded.\n"
                );

                // End Player 2's Evade stance.
                player2->evade = 0;
                player2->evade_dice_min = 0;
                player2->evade_dice_max = 0;
            }

            // Player 1 consumes their action.
            p1_index++;

            // Consume Slip Dodge only if Evade ended.
            if (player2->evade == 0 && p2_has_action) {
                p2_index++;
            }

            player_end_turn(player1);
            player_end_turn(player2);

            continue;
        }

        // If only Player 1 has an action remaining.
        if (p1_has_action && !p2_has_action) {
            const Card *card =
                card_get(player1->combo[p1_index]);

            if (card != NULL && card->type == CARD_ATTACK) {
                // Execute attacks without an opponent action.
                execute_action(
                    player1, player2, p1_index,
                    client_sock1, client_sock2);
            }
            else {
                // Defensive cards are discarded.
                broadcast_combat_message(
                    client_sock1,
                    client_sock2,
                    "Player 1 has a remaining defensive card, but Player 2 has no actions left.\n"
                    "The defensive card is discarded because there is no incoming attack.\n",
                    "Player 1's defensive card discarded. No incoming attack.\n"
                );
            }

            player_end_turn(player1);
            player_end_turn(player2);

            p1_index++;
            continue;
        }

        // If only Player 2 has an action remaining.
        if (!p1_has_action && p2_has_action) {
            const Card *card =
                card_get(player2->combo[p2_index]);

            if (card != NULL && card->type == CARD_ATTACK) {
                // Execute attacks without an opponent action.
                execute_action(
                    player2, player1, p2_index,
                    client_sock1, client_sock2);
            }
            else {
                // Defensive cards are discarded.
                broadcast_combat_message(
                    client_sock1,
                    client_sock2,
                    "Player 2 has a remaining defensive card, but Player 1 has no actions left.\n"
                    "The defensive card is discarded because there is no incoming attack.\n",
                    "Player 2's defensive card discarded. No incoming attack.\n"
                );
            }

            player_end_turn(player1);
            player_end_turn(player2);

            p2_index++;
            continue;
        }

        // Retrieve both players' selected cards.
        const Card *p1_card =
            card_get(player1->combo[p1_index]);

        const Card *p2_card =
            card_get(player2->combo[p2_index]);

        // Check that both cards are valid.
        if (p1_card == NULL || p2_card == NULL) {
            broadcast_combat_message(
                client_sock1,
                client_sock2,
                "Invalid card detected in one or both action queues. Skipping exchange.\n",
                "Invalid action. Exchange skipped.\n"
            );

            p1_index++;
            p2_index++;
            continue;
        }

        // CASE 1: Attack vs. Attack
        if (p1_card->type == CARD_ATTACK &&
            p2_card->type == CARD_ATTACK) {

            int p1_roll;
            int p2_roll;

            int p1_raw_roll;
            int p2_raw_roll;

            char client_message[128];

            do {
                // Roll the raw d20 results.
                p1_raw_roll = roll(20);
                p2_raw_roll = roll(20);

                // Record each player's highest raw roll.
                record_highest_roll(player1, p1_raw_roll);
                record_highest_roll(player2, p2_raw_roll);

                // Add speed bonuses to determine initiative.
                p1_roll = p1_raw_roll + player1->speed;
                p2_roll = p2_raw_roll + player2->speed;

                char message[256];

                snprintf(message, sizeof(message),
                    "Initiative rolls:\n"
                    "%s: d20(%d) + speed(%d) = %d\n"
                    "%s: d20(%d) + speed(%d) = %d\n",
                    player1->name, p1_raw_roll, player1->speed, p1_roll,
                    player2->name, p2_raw_roll, player2->speed, p2_roll
                );

                snprintf(client_message, sizeof(client_message),
                    "Speed: %s %d | %s %d\n",
                    player1->name, p1_roll,
                    player2->name, p2_roll
                );

                broadcast_combat_message(
                    client_sock1,
                    client_sock2,
                    message,
                    client_message
                );

                if (p1_roll == p2_roll) {
                    broadcast_combat_message(
                        client_sock1,
                        client_sock2,
                        "Initiative totals are tied. Both players must reroll.\n",
                        "Tie! Rerolling...\n"
                    );
                }

            } while (p1_roll == p2_roll);

            // Higher initiative executes their attack.
            if (p1_roll > p2_roll) {
                char message[256];

                snprintf(message, sizeof(message),
                    "%s won initiative (%d vs %d) and attacks first.\n",
                    player1->name, p1_roll, p2_roll
                );

                snprintf(client_message, sizeof(client_message),
                    "%s attacks first!\n",
                    player1->name
                );

                broadcast_combat_message(
                    client_sock1,
                    client_sock2,
                    message,
                    client_message
                );

                snprintf(message, sizeof(message),
                    "%s's %s was cancelled because %s won initiative (%d vs %d).\n",
                    player2->name,
                    p2_card->name,
                    player1->name,
                    p1_roll,
                    p2_roll
                );

                snprintf(client_message, sizeof(client_message),
                    "%s's %s cancelled.\n",
                    player2->name,
                    p2_card->name
                );

                broadcast_combat_message(
                    client_sock1,
                    client_sock2,
                    message,
                    client_message
                );

                execute_action(
                    player1, player2, p1_index,
                    client_sock1, client_sock2);

            } else {
                char message[256];

                snprintf(message, sizeof(message),
                    "%s won initiative (%d vs %d) and attacks first.\n",
                    player2->name, p2_roll, p1_roll
                );

                snprintf(client_message, sizeof(client_message),
                    "%s attacks first!\n",
                    player2->name
                );

                broadcast_combat_message(
                    client_sock1,
                    client_sock2,
                    message,
                    client_message
                );

                snprintf(message, sizeof(message),
                    "%s's %s was cancelled because %s won initiative (%d vs %d).\n",
                    player1->name,
                    p1_card->name,
                    player2->name,
                    p2_roll,
                    p1_roll
                );

                snprintf(client_message, sizeof(client_message),
                    "%s's %s cancelled.\n",
                    player1->name,
                    p1_card->name
                );

                broadcast_combat_message(
                    client_sock1,
                    client_sock2,
                    message,
                    client_message
                );

                execute_action(
                    player2, player1, p2_index,
                    client_sock1, client_sock2);
            }
        }

        // CASE 2: Attack vs. Defense
        else if (p1_card->type == CARD_ATTACK ||
                 p2_card->type == CARD_ATTACK) {

            // Player 1 attacks, Player 2 defends.
            if (p1_card->type == CARD_ATTACK) {

                // Activate Player 2's defense first.
                execute_action(
                    player2, player1, p2_index,
                    client_sock1, client_sock2);

                // Resolve Player 1's attack afterward.
                execute_action(
                    player1, player2, p1_index,
                    client_sock1, client_sock2);

            } else {

                // Player 1 defends, Player 2 attacks.
                execute_action(
                    player1, player2, p1_index,
                    client_sock1, client_sock2);

                // Resolve Player 2's attack afterward.
                execute_action(
                    player2, player1, p2_index,
                    client_sock1, client_sock2);
            }
        }

        // CASE 3: Defense vs. Defense
        else {
            broadcast_combat_message(
                client_sock1,
                client_sock2,
                "Both players selected defensive cards.\n"
                "Neither card can resolve because there is no incoming attack.\n"
                "Both defensive cards are discarded.\n",
                "Both defenses cancelled. Cards discarded.\n"
            );
        }

        // Both players' paired actions are consumed,
        // except when an Evade stance remains active.
        if (!(p1_card->type == CARD_EVADE &&
              player1->evade > 0)) {
            p1_index++;
        }

        if (!(p2_card->type == CARD_EVADE &&
              player2->evade > 0)) {
            p2_index++;
        }

        // Clear temporary Block effects after the exchange.
        player_end_turn(player1);
        player_end_turn(player2);
    }

    char server_round_message[256];
    char client_round_message[256];

    snprintf(server_round_message, sizeof(server_round_message),
        "\n===== ROUND COMPLETE =====\n"
        "Player 1 HP remaining: %d | Stagger remaining: %d\n"
        "Player 2 HP remaining: %d | Stagger remaining: %d\n"
        "==========================\n",
        player1->hp,
        player1->stagger,
        player2->hp,
        player2->stagger
    );

    snprintf(client_round_message, sizeof(client_round_message),
        "\n===== ROUND COMPLETE =====\n"
        "Player 1 HP: %d\n"
        "Player 2 HP: %d\n"
        "==========================\n"
        "ROUND_COMPLETE\n",
        player1->hp,
        player2->hp
    );

    broadcast_combat_message(
        client_sock1,
        client_sock2,
        server_round_message,
        client_round_message
    );

    // Move all queued cards into the discard piles.
    player_clear_queue(player1);
    player_clear_queue(player2);
}

void send_selection_error(
    int client_sock,
    const char *message,
    Player *player
) {
    send_message(client_sock, message);
    send_message(client_sock, "HAND_UPDATE\n");
    send_player_hand(client_sock, player);
}

// Process a player's card-selection command.
void handle_selection_command(
    int client_sock,
    Player *player,
    char *command,
    int *ready
) {
    char response[256];

    // Check if the player is ready.
    if (strcmp(command, "READY") == 0) {
        *ready = 1;

        send_message(client_sock,
                     "You are READY. Waiting for the other player...\n");
        return;
    }

    // Check if the command is a card selection.
    int card_number;
    char extra;

    if (sscanf(command, "PICK %d %c", &card_number, &extra) != 1) {
        send_selection_error(
            client_sock,
            "Invalid command. Use PICK <number> or READY.\n",
            player
        );
        return;
    }

    // Convert the player's displayed number into a hand index.
    int hand_index = card_number - 1;

    if (hand_index < 0 || hand_index >= player->hand_count) {
        send_selection_error(client_sock, "ERROR: Invalid card number.\n", player);
        return;
    }

    // Retrieve the selected card.
    const Card *card = card_get(player->hand[hand_index]);

    if (card == NULL) {
        send_selection_error(client_sock, "ERROR: Invalid card.\n", player);
        return;
    }

    // Check whether the player has enough Energy.
    if (card->energy_cost > player->energy) {
        send_selection_error(client_sock, "ERROR: Not enough Energy.\n", player);
        return;
    }

    // Queue the card and remove it from the player's hand.
    if (!player_queue_combo(player, hand_index)) {
        send_selection_error(client_sock, "ERROR: Unable to select card. Your action queue may be full.\n", player);
        return;
    }

    // Log selected card on server terminal.
    printf("Player selected: %s\n", card->name);

    snprintf(response, sizeof(response),
             "Selected: %s | Energy remaining: %d\n",
             card->name, player->energy);

    send_message(client_sock, response);

    // Send the updated hand after removing the selected card.
    send_player_hand(client_sock, player);
}

// Handle the card-selection phase for both players.
int selection_phase(
    int client_sock1,
    int client_sock2,
    Player *player1,
    Player *player2
) {
    int player1_ready = 0;
    int player2_ready = 0;
    int n;

    char command[256];

    printf("\n===== CARD SELECTION PHASE =====\n");

    while (!player1_ready || !player2_ready) {

        // Receive Player 1's command if they are not READY.
        if (!player1_ready) {

            n = receive_line(client_sock1, command, sizeof(command));

            if (n < 0) {
                printf("Player 1 disconnected.\n");
                return 0;
            }

            handle_selection_command(
                client_sock1, player1, command, &player1_ready
            );
        }

        // Receive Player 2's command if they are not READY.
        if (!player2_ready) {

            n = receive_line(client_sock2, command, sizeof(command));

            if (n < 0) {
                printf("Player 2 disconnected.\n");
                return 0;
            }

            handle_selection_command(
                client_sock2, player2, command, &player2_ready
            );
        }
    }

    printf("\nBoth players are READY!\n");

    send_message(client_sock1, "BOTH_READY\n");
    send_message(client_sock2, "BOTH_READY\n");

    return 1;
}

int main(int argc, char *argv[]) {

    dice_seed(); // Initialize random number generator for deck shuffling

    int server_sock, client_sock1, client_sock2, port_no, n;
    socklen_t client_size;

    char buffer[256];

    struct sockaddr_in server_addr, client_addr;

    if (argc < 2) {
        printf("Usage: %s port_no\n", argv[0]);
        exit(1);
    }

    printf("Server starting ...\n");

    // Create TCP socket.
    server_sock = socket(AF_INET, SOCK_STREAM, 0);

    if (server_sock < 0)
        die_with_error("Error: socket() Failed.");

    // Allow the server to reuse its port after restarting.
    int reuse = 1;

    setsockopt(server_sock, SOL_SOCKET, SO_REUSEADDR,
               &reuse, sizeof(reuse));

    // Prepare the server's address information.
    memset(&server_addr, 0, sizeof(server_addr));

    port_no = atoi(argv[1]);

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port_no);

    // Bind socket to specified port.
    if (bind(server_sock, (struct sockaddr *) &server_addr,
             sizeof(server_addr)) < 0)
        die_with_error("Error: bind() Failed.");

    // Make socket listen for incoming connections.
    if (listen(server_sock, 5) < 0)
        die_with_error("Error: listen() Failed.");

    printf("Server listening to port %d ...\n", port_no);

    // Wait for Player 1 to connect.
    printf("Waiting for Player 1 ...\n");

    client_size = sizeof(client_addr);

    client_sock1 = accept(server_sock,
                          (struct sockaddr *) &client_addr,
                          &client_size);

    if (client_sock1 < 0)
        die_with_error("Error: accept() Failed.");

    printf("Player 1 successfully connected!\n");

    // Wait for Player 2 to connect.
    printf("Waiting for Player 2 ...\n");

    client_size = sizeof(client_addr);

    client_sock2 = accept(server_sock,
                          (struct sockaddr *) &client_addr,
                          &client_size);

    if (client_sock2 < 0)
        die_with_error("Error: accept() Failed.");

    printf("Player 2 successfully connected!\n");

    // Assign player numbers.
    send_message(client_sock1, "You are Player 1.\n");
    send_message(client_sock2, "You are Player 2.\n");

    printf("\nBoth players are connected!\n");

    broadcast_message(client_sock1, client_sock2, 
        "\nWelcome to BABA's Fight Club!\n"
        "The rules are simple: Knockout your opponent in 7 rounds or less.\n"
        "If you are unable to KO your opponent within 7 rounds, the fighter with the most remaining health wins!\n"
        "To register, what is your fighting style?\n\n"
    );

    // Send fighting style menu to both players.
    const char *style_menu =
        "===== SELECT YOUR FIGHTING STYLE =====\n"
        "1. Boxing\n"
        "2. Muay Thai\n"
        "3. Taekwondo\n"
        "4. Brazilian Jiu-Jitsu\n"
        "5. Karate\n"
        "Enter your choice (1-5): \n";

    send_message(client_sock1, style_menu);
    send_message(client_sock2, style_menu);

    int player1_choice = 0;
    int player2_choice = 0;

    // Receive Player 1's selection.
    printf("\nWaiting for Player 1's fighting style...\n");

    while (1) {
        memset(buffer, 0, sizeof(buffer));

        n = receive_line(client_sock1, buffer, sizeof(buffer));

        if (n < 0) {
            printf("Player 1 disconnected.\n");
            goto cleanup;
        }

        player1_choice = atoi(buffer);

        if (player1_choice >= 1 && player1_choice <= 5) {
            send_message(client_sock1, "STYLE_ACCEPTED\n");
            break;
        }

        send_message(client_sock1, "STYLE_INVALID\n");

        send_message(client_sock1,
                     "\nInvalid selection. Please enter a number from 1 to 5: \n");

        send_message(client_sock1, style_menu);
    }

    printf("Player 1 selected: %s\n",
           get_style_name(player1_choice));

    // Receive Player 2's selection.
    printf("Waiting for Player 2's fighting style...\n");

    while (1) {
        memset(buffer, 0, sizeof(buffer));

        n = receive_line(client_sock2, buffer, sizeof(buffer));

        if (n < 0) {
            printf("Player 2 disconnected.\n");
            goto cleanup;
        }

        player2_choice = atoi(buffer);

        if (player2_choice >= 1 && player2_choice <= 5) {
            send_message(client_sock2, "STYLE_ACCEPTED\n");
            break;
        }

        send_message(client_sock2, "STYLE_INVALID\n");

        send_message(client_sock2,
                     "\nInvalid selection. Please enter a number from 1 to 5: \n");

        send_message(client_sock2, style_menu);
    }

    printf("Player 2 selected: %s\n",
           get_style_name(player2_choice));

    // Convert player choices into FightingStyle enum values.
    FightingStyle player1_style = (FightingStyle)(player1_choice - 1);
    FightingStyle player2_style = (FightingStyle)(player2_choice - 1);

    // Create both players using their selected fighting styles.
    Player player1;
    Player player2;

    player_create(&player1, "Player 1", player1_style);
    player_create(&player2, "Player 2", player2_style);

    // Build and shuffle each player's starter deck.
    player_build_deck(&player1);
    player_build_deck(&player2);

    // Draw the initial hand for both players.
    player_draw_hand(&player1);
    player_draw_hand(&player2);

    // Notify both players that selections are complete.
    char result[256];

    snprintf(result, sizeof(result),
             "===== FIGHTING STYLES CONFIRMED =====\n"
             "Player 1: %s\n"
             "Player 2: %s\n"
             "Both players have selected their fighting styles!\n",
             get_style_name(player1_choice),
             get_style_name(player2_choice));

    send_message(client_sock1, result);
    send_message(client_sock2, result);

    // Send each player's hand to their respective client.
    send_player_hand(client_sock1, &player1);
    send_player_hand(client_sock2, &player2);

    printf("\nBoth players have selected their fighting styles!\n");

    printf("\n===== PLAYER DECK INITIALIZATION =====\n");
    printf("Player 1 deck size: %d\n", player1.deck_count);
    printf("Player 2 deck size: %d\n", player2.deck_count);

    printf("\n===== INITIAL HAND =====\n");
    printf("Player 1 hand: %d cards\n", player1.hand_count);
    printf("Player 2 hand: %d cards\n", player2.hand_count);

    // Begin the encounter's round system.
    int round_number = 1;
    int encounter_finished = 0;

    while (!encounter_finished) {

        printf("\n====================================\n");
        printf("             ROUND %d\n", round_number);
        printf("====================================\n");

        // Both players select their cards.
        if (!selection_phase(
                client_sock1, client_sock2,
                &player1, &player2)) {
            goto cleanup;
        }

        // Resolve the selected actions.
        resolve_combat(
            &player1,
            &player2,
            client_sock1,
            client_sock2
        );

        // Check whether the encounter has ended.
        if (player1.hp <= 0 || player2.hp <= 0 || round_number >= 7) {

            encounter_finished = 1;

            // Both players were defeated.
            if (player1.hp <= 0 && player2.hp <= 0) {
                broadcast_message(client_sock1, client_sock2,
                    "\n====================================\n"
                    "              DRAW!\n"
                    "====================================\n"
                    "Both players have been defeated!\n"
                    "The match ends in a draw!\n"
                    "====================================\n");
            }

            // Player 2 wins.
            else if (player1.hp <= 0) {

                send_message(client_sock1, 
                    "\n====================================\n"
                    "             DEFEAT!\n");

                send_message(client_sock2, 
                    "\n====================================\n"
                    "             VICTORY!\n");

                broadcast_message(client_sock1, client_sock2,
                    "====================================\n"
                    "Player 1 has been defeated!\n"
                    "PLAYER 2 WINS!\n"
                    "====================================\n");
            }

            // Player 1 wins.
            else if (player2.hp <= 0) {

                send_message(client_sock2, 
                    "\n====================================\n"
                    "             DEFEAT!\n");

                send_message(client_sock1, 
                    "\n====================================\n"
                    "             VICTORY!\n");

                broadcast_message(client_sock1, client_sock2,
                    "====================================\n"
                    "Player 2 has been defeated!\n"
                    "PLAYER 1 WINS!\n"
                    "====================================\n");
            }

            // Player 1 has more HP after 7 rounds.
            else if (player1.hp > player2.hp) {

                send_message(client_sock2, 
                    "\n====================================\n"
                    "             DEFEAT!\n");

                send_message(client_sock1, 
                    "\n====================================\n"
                    "             VICTORY!\n");

                broadcast_message(client_sock1, client_sock2,
                    "====================================\n"
                    "Player 1 has more remaining health after 7 rounds!\n"
                    "Player 1 WINS!\n"
                    "====================================\n");
            }

            // Player 2 has more HP after 7 rounds.
            else if (player2.hp > player1.hp) {

                send_message(client_sock1, 
                    "\n====================================\n"
                    "             DEFEAT!\n");

                send_message(client_sock2, 
                    "\n====================================\n"
                    "             VICTORY!\n");

                broadcast_message(client_sock1, client_sock2,
                    "====================================\n"
                    "Player 2 has more remaining health after 7 rounds!\n"
                    "Player 2 WINS!\n"
                    "====================================\n");
            }

            // Both players have equal HP after 7 rounds.
            else {
                broadcast_message(client_sock1, client_sock2,
                    "\n====================================\n"
                    "             DRAW!\n"
                    "====================================\n"
                    "After 7 rounds, both players have equal health!"
                    "The match ends in a draw!\n"
                    "====================================\n");
            }

            char stats_message[1200];

            snprintf(stats_message, sizeof(stats_message),
                "\n====================================\n"
                "          MATCH STATISTICS\n"
                "====================================\n"
                "        Rounds played: %d\n\n"

                "%s:\n"
                "         Remaining HP: %d\n"
                "        Highest damage: %d\n"
                "      Highest raw roll: %d\n"
                "     Successful attacks: %d\n"
                "      Successful blocks: %d\n"
                "      Successful dodges: %d\n\n"

                "%s:\n"
                "         Remaining HP: %d\n"
                "        Highest damage: %d\n"
                "      Highest raw roll: %d\n"
                "     Successful attacks: %d\n"
                "      Successful blocks: %d\n"
                "      Successful dodges: %d\n"
                "====================================\n",

                round_number,

                player1.name,
                player1.hp > 0 ? player1.hp : 0,
                player1.match_stats.highest_damage,
                player1.match_stats.highest_roll,
                player1.match_stats.successful_attacks,
                player1.match_stats.successful_blocks,
                player1.match_stats.successful_dodges,

                player2.name,
                player2.hp > 0 ? player2.hp : 0,
                player2.match_stats.highest_damage,
                player2.match_stats.highest_roll,
                player2.match_stats.successful_attacks,
                player2.match_stats.successful_blocks,
                player2.match_stats.successful_dodges
            );

            broadcast_message(client_sock1, client_sock2, stats_message);

            send_message(client_sock1, "MATCH_OVER\n");
            send_message(client_sock2, "MATCH_OVER\n");

            break;
        }

        // Let both players draft two new cards.
        if (!draft_phase(client_sock1, client_sock2, &player1, &player2)) {
            goto cleanup;
        }

        // Prepare both players for the next round.
        player_reset_round(&player1);
        player_reset_round(&player2);

        // Notify both clients that the next round is starting.
        send_message(client_sock1, "NEXT_ROUND\n");
        send_message(client_sock2, "NEXT_ROUND\n");

        // Display the round announcement.
        broadcast_message(client_sock1, client_sock2,
            "\n====================================\n"
            "              NEXT ROUND"
            "\n====================================\n");

        // Send the updated hands.
        send_player_hand(client_sock1, &player1);
        send_player_hand(client_sock2, &player2);

        round_number++;
    }

cleanup:

    // Close both client connections.
    close(client_sock1);
    close(client_sock2);

    // Close the server's listening socket.
    close(server_sock);

    printf("\nServer closed.\n");

    return 0;
}

