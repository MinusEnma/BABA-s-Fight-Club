#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <unistd.h>

// Display error message and terminate program.
void die_with_error(char *error_msg) {
    printf("%s\n", error_msg);
    exit(-1);
}

// Clear the terminal screen.
void clear_screen(void) {
    printf("\033[2J\033[H");
    fflush(stdout);
}

// Receive one line of text from server.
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

// Display a combat roll with a 0.5-second delay.
void display_roll(const char *label, const char *value) {
    printf("%s", label);
    fflush(stdout);

    usleep(500000);

    printf("%s\n", value);
}

int main(int argc, char *argv[]) {

    int client_sock, port_no, n;

    struct sockaddr_in server_addr;
    struct hostent *server;

    char buffer[256];
    char choice[32];
    char request[64];

    // Check if client provided hostname and port number.
    if (argc < 3) {
        printf("Usage: %s hostname port_no\n", argv[0]);
        exit(1);
    }

    printf("Client starting ...\n");

    // Create a TCP socket.
    client_sock = socket(AF_INET, SOCK_STREAM, 0);

    if (client_sock < 0)
        die_with_error("Error: socket() Failed.");

    // Look for the server using its hostname.
    printf("Looking for host '%s'...\n", argv[1]);

    server = gethostbyname(argv[1]);

    if (server == NULL)
        die_with_error("Error: No such host.");

    printf("Host found!\n");

    // Prepare the server's address information.
    port_no = atoi(argv[2]);

    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;

    memcpy(&server_addr.sin_addr.s_addr,
           server->h_addr_list[0],
           server->h_length);

    server_addr.sin_port = htons(port_no);

    // Connect to the server.
    printf("Connecting to server at port %d...\n", port_no);

    if (connect(client_sock, (struct sockaddr *) &server_addr,
                sizeof(server_addr)) < 0)
        die_with_error("Error: connect() Failed.");

    printf("Connection successful!\n");

    // Receive the player assignment.
    memset(buffer, 0, sizeof(buffer));

    n = receive_line(client_sock, buffer, sizeof(buffer));

    if (n < 0) {
        printf("Server disconnected.\n");
        goto cleanup;
    }

    printf("\n[server] > %s\n", buffer);

    // Receive and display the fighting style menu.
    while (1) {
        memset(buffer, 0, sizeof(buffer));

        n = receive_line(client_sock, buffer, sizeof(buffer));

        if (n < 0) {
            printf("Server disconnected.\n");
            goto cleanup;
        }

        printf("%s\n", buffer);

        if (strcmp(buffer, "Enter your choice (1-5): ") == 0) {
            break;
        }
    }

    // Keep asking until the server accepts the selection.
    while (1) {

        // Ask the player for a fighting style.
        printf("[you] > ");

        if (fgets(choice, sizeof(choice), stdin) == NULL) {
            goto cleanup;
        }

        // Send the selection to the server.
        n = send(client_sock, choice, strlen(choice), 0);

        if (n < 0) {
            printf("Error sending selection.\n");
            goto cleanup;
        }

        // Receive the server's response.
        memset(buffer, 0, sizeof(buffer));

        n = receive_line(client_sock, buffer, sizeof(buffer));

        if (n < 0) {
            printf("Server disconnected.\n");
            goto cleanup;
        }

        // If the selection is invalid, display the menu again.
        if (strcmp(buffer, "STYLE_INVALID") == 0) {

            clear_screen();

            while (1) {
                memset(buffer, 0, sizeof(buffer));

                n = receive_line(client_sock, buffer, sizeof(buffer));

                if (n < 0) {
                    printf("Server disconnected.\n");
                    goto cleanup;
                }

                printf("%s\n", buffer);

                if (strcmp(buffer, "Enter your choice (1-5): ") == 0) {
                    break;
                }
            }

            continue;
        }

        // If the selection is accepted, proceed.
        if (strcmp(buffer, "STYLE_ACCEPTED") == 0) {
            break;
        }
    }

    // Clear the terminal after choosing a fighting style.
    clear_screen();

    printf("===== FIGHTING STYLE SELECTION =====\n");
    printf("Waiting for the other player to choose...\n");

    // Receive the selection confirmation.
    while (1) {
        memset(buffer, 0, sizeof(buffer));

        n = receive_line(client_sock, buffer, sizeof(buffer));

        if (n < 0) {
            printf("Server disconnected.\n");
            goto cleanup;
        }

        printf("%s\n", buffer);

        if (strcmp(buffer,
                   "Both players have selected their fighting styles!") == 0) {
            break;
        }
    }

    // Receive and display the player's hand.
    printf("\nReceiving your cards...\n");

    while (1) {
        memset(buffer, 0, sizeof(buffer));

        n = receive_line(client_sock, buffer, sizeof(buffer));

        if (n < 0) {
            printf("Server disconnected.\n");
            goto cleanup;
        }

        if (strcmp(buffer, "END OF HAND") == 0) {
            break;
        }

        printf("%s\n", buffer);
    }

    // Begin the card-selection phase.
    printf("\n===== CARD SELECTION =====\n");

    int match_over = 0;

    while (1) {

        printf("\nEnter a card number to select it, or READY to finish.\n");
        printf("[you] > ");

        if (fgets(choice, sizeof(choice), stdin) == NULL) {
            goto cleanup;
        }

        // Remove the newline from the user's input.
        choice[strcspn(choice, "\n")] = '\0';

        // Prepare the command to send to the server.
        if (strcmp(choice, "READY") == 0) {
            snprintf(request, sizeof(request), "READY\n");
        } else {
            snprintf(request, sizeof(request), "PICK %s\n", choice);
        }

        // Send the command to the server.
        n = send(client_sock, request, strlen(request), 0);

        if (n < 0) {
            printf("Error sending command.\n");
            goto cleanup;
        }

        // Receive the server's response.
        memset(buffer, 0, sizeof(buffer));

        n = receive_line(client_sock, buffer, sizeof(buffer));

        if (n < 0) {
            printf("Server disconnected.\n");
            goto cleanup;
        }

        // Clear the previous display after receiving the response.
        clear_screen();

        printf("===== CARD SELECTION =====\n");
        printf("\n[server] > %s\n", buffer);

        // Determine whether the hand needs to be refreshed.
        int update_hand = (strncmp(buffer, "Selected:", 9) == 0);

        // For errors, receive the HAND_UPDATE marker from the server.
        if (!update_hand && strcmp(choice, "READY") != 0) {
            memset(buffer, 0, sizeof(buffer));

            n = receive_line(client_sock, buffer, sizeof(buffer));

            if (n < 0) {
                printf("Server disconnected.\n");
                goto cleanup;
            }

            if (strcmp(buffer, "HAND_UPDATE") == 0) {
                update_hand = 1;
            }
        }

        // Display the updated hand.
        if (update_hand) {
            printf("\n===== UPDATED HAND =====\n");

            while (1) {
                memset(buffer, 0, sizeof(buffer));

                n = receive_line(client_sock, buffer, sizeof(buffer));

                if (n < 0) {
                    printf("Server disconnected.\n");
                    goto cleanup;
                }

                if (strcmp(buffer, "END OF HAND") == 0) {
                    break;
                }

                printf("%s\n", buffer);
            }
        }

        // If the player is READY, wait for the opponent.
        if (strcmp(choice, "READY") == 0) {

            printf("\nYou are READY!\n");
            printf("Waiting for the other player...\n");

            while (1) {
                memset(buffer, 0, sizeof(buffer));

                n = receive_line(client_sock, buffer, sizeof(buffer));

                if (n < 0) {
                    printf("Server disconnected.\n");
                    goto cleanup;
                }

                if (strcmp(buffer, "BOTH_READY") == 0) {
                    break;
                }

                printf("[server] > %s\n", buffer);
            }

            // Both players are ready. Wait for combat updates.
            clear_screen();

            printf("====================================\n");
            printf("              COMBAT\n");
            printf("====================================\n");

            while (1) {
                n = receive_line(client_sock, buffer, sizeof(buffer));

                if (n < 0) {
                    printf("Server disconnected.\n");
                    goto cleanup;
                }

                if (strcmp(buffer, "ROUND_COMPLETE") == 0) {
                    break;
                }

                // Delay the display of combat roll values.
                if (strncmp(buffer, "Block: ", 7) == 0) {
                    display_roll("Block: ", buffer + 7);
                }
                else if (strncmp(buffer, "Evade: ", 7) == 0) {
                    display_roll("Evade: ", buffer + 7);
                }
                else if (strncmp(buffer, "Attack: ", 8) == 0) {
                    char *evade_part = strstr(buffer, " | Evade: ");

                    if (evade_part != NULL) {
                        *evade_part = '\0';

                        display_roll("Attack: ", buffer + 8);
                        display_roll("Evade: ", evade_part + 10);
                    }
                    else {
                        display_roll("Attack: ", buffer + 8);
                    }
                }
                else {
                    printf("%s\n", buffer);
                }
            }

            // Wait for the draft phase or match result.
            int draft_skipped = 0;

            while (1) {
                memset(buffer, 0, sizeof(buffer));

                n = receive_line(client_sock, buffer, sizeof(buffer));

                if (n < 0) {
                    printf("Server disconnected.\n");
                    goto cleanup;
                }

                if (strcmp(buffer, "MATCH_OVER") == 0) {
                    match_over = 1;
                    break;
                }

                if (strcmp(buffer, "DRAFT_START") == 0) {
                    break;
                }

                printf("%s\n", buffer);
            }

            // Exit if the match has ended.
            if (match_over) {
                break;
            }

            // Receive and display the available draft cards.
            printf("\n===== CARD DRAFT =====\n");

            while (1) {
                memset(buffer, 0, sizeof(buffer));

                n = receive_line(client_sock, buffer, sizeof(buffer));

                if (n < 0) {
                    printf("Server disconnected.\n");
                    goto cleanup;
                }

                if (strcmp(buffer, "END OF DRAFT OPTIONS") == 0) {
                    break;
                }

                if (strncmp(buffer, "DRAFT_SKIPPED:", 14) == 0) {
                    draft_skipped = 1;
                }

                printf("%s\n", buffer);
            }

            // Ask the player to select two cards.
            if (!draft_skipped) {
                int drafted = 0;

                while (drafted < 2) {
                    printf("\nSelect a card to draft (%d/2).\n", drafted + 1);
                    printf("[you] > ");

                    if (fgets(choice, sizeof(choice), stdin) == NULL) {
                        goto cleanup;
                    }

                    choice[strcspn(choice, "\n")] = '\0';

                    snprintf(request, sizeof(request),
                             "DRAFT %s\n", choice);

                    n = send(client_sock, request, strlen(request), 0);

                    if (n < 0) {
                        printf("Error sending draft selection.\n");
                        goto cleanup;
                    }

                    // Receive the server's response.
                    memset(buffer, 0, sizeof(buffer));

                    n = receive_line(client_sock, buffer, sizeof(buffer));

                    if (n < 0) {
                        printf("Server disconnected.\n");
                        goto cleanup;
                    }

                    printf("[server] > %s\n", buffer);

                    if (strncmp(buffer, "DRAFT_SELECTED:", 15) == 0) {
                        drafted++;
                    }
                }
            }

            // Wait until both players have finished drafting.
            while (1) {
                memset(buffer, 0, sizeof(buffer));

                n = receive_line(client_sock, buffer, sizeof(buffer));

                if (n < 0) {
                    printf("Server disconnected.\n");
                    goto cleanup;
                }

                if (strcmp(buffer, "DRAFT_COMPLETE") == 0) {
                    printf("\nBoth players completed drafting!\n");
                    break;
                }

                printf("[server] > %s\n", buffer);
            }

            // Wait for the next round.
            while (1) {
                memset(buffer, 0, sizeof(buffer));

                n = receive_line(client_sock, buffer, sizeof(buffer));

                if (n < 0) {
                    printf("Server disconnected.\n");
                    goto cleanup;
                }

                if (strcmp(buffer, "NEXT_ROUND") == 0) {
                    break;
                }

                printf("%s\n", buffer);
            }

            // Exit the card-selection loop if the match has ended.
            if (match_over) {
                break;
            }


            while (1) {
                memset(buffer, 0, sizeof(buffer));

                n = receive_line(client_sock, buffer, sizeof(buffer));

                if (n < 0) {
                    printf("Server disconnected.\n");
                    goto cleanup;
                }

                if (strcmp(buffer, "END OF HAND") == 0) {
                    break;
                }

                printf("%s\n", buffer);
            }

            printf("\n===== CARD SELECTION =====\n");
        }
    }

cleanup:

    // Close the client socket.
    close(client_sock);

    printf("\nConnection closed.\n");

    return 0;
}

