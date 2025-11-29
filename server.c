#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/select.h> 
#include <errno.h>

#define PORT 8080
#define MAX_CLIENTS 30
#define BUFFER_SIZE 1024
#define LIST_BUFFER_SIZE 4096 

typedef struct {
    int socket;
    char name[32]; 
    int is_active;
} client_t;

client_t clients[MAX_CLIENTS];

void send_message(int socket, const char *message) {
    send(socket, message, strlen(message), 0);
}

void remove_client(int i) {
    if (clients[i].socket > 0) {
        printf("Deconectare client pe socket %d (%s)\n", clients[i].socket, strlen(clients[i].name) > 0 ? clients[i].name : "Anonim");
        close(clients[i].socket);
    }
    clients[i].socket = 0;
    clients[i].is_active = 0;
    memset(clients[i].name, 0, sizeof(clients[i].name));
}

int is_name_unique(const char *name) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket != 0 && clients[i].is_active && strcmp(clients[i].name, name) == 0) {
            return 0; 
        }
    }
    return 1; 
}

int find_client_socket_by_name(const char *name) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket != 0 && strcmp(clients[i].name, name) == 0) {
            return clients[i].socket;
        }
    }
    return 0;
}

void send_user_list_to_client(int destination_socket) {
    char list_buffer[LIST_BUFFER_SIZE] = "USERLIST:"; 
    char temp_name[40];

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket != 0 && strlen(clients[i].name) > 0) {
            
            if (clients[i].socket == destination_socket) {
                snprintf(temp_name, sizeof(temp_name), "%s(Eu),", clients[i].name);
            } else {
                snprintf(temp_name, sizeof(temp_name), "%s,", clients[i].name);
            }
            strcat(list_buffer, temp_name);
        }
    }
    if (list_buffer[strlen(list_buffer) - 1] == ',') {
        list_buffer[strlen(list_buffer) - 1] = '\0';
    }

    send_message(destination_socket, list_buffer);
}

void send_user_list_to_all() {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket != 0) {
            send_user_list_to_client(clients[i].socket); 
        }
    }
}

void handle_message(int sender_index, char *buffer) {
    char full_message[BUFFER_SIZE + 40]; 
    
    snprintf(full_message, sizeof(full_message), "[%s]: %s", clients[sender_index].name, buffer);

    printf("Rutare mesaj public de la %s\n", clients[sender_index].name);

    int sender_socket = clients[sender_index].socket;

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket != 0 && clients[i].socket != sender_socket) {
            send_message(clients[i].socket, full_message);
        }
    }
}

int main() {
    int master_socket, addrlen, new_socket, activity;
    int max_sd, sd;
    struct sockaddr_in address;
    char buffer[BUFFER_SIZE];
    fd_set readfds; 

    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].socket = 0;
    }

    if ((master_socket = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        perror("Eroare: socket master");
        exit(EXIT_FAILURE);
    }
    
    int opt = 1;
    setsockopt(master_socket, SOL_SOCKET, SO_REUSEADDR, (char *)&opt, sizeof(opt));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    if (bind(master_socket, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("Eroare: bind");
        exit(EXIT_FAILURE);
    }
    printf("Serverul ascultă pe portul %d\n", PORT);

    if (listen(master_socket, 5) < 0) {
        perror("Eroare: listen");
        exit(EXIT_FAILURE);
    }

    addrlen = sizeof(address);
    puts("Aștept conexiuni...");

    while(1) {
        FD_ZERO(&readfds); 
        FD_SET(master_socket, &readfds); 
        max_sd = master_socket;

        for (int i = 0 ; i < MAX_CLIENTS ; i++) {
            sd = clients[i].socket;
            if (sd > 0)
                FD_SET(sd, &readfds);
            if (sd > max_sd)
                max_sd = sd;
        }

        activity = select(max_sd + 1, &readfds, NULL, NULL, NULL);

        if (activity < 0 && errno != EINTR) {
            printf("Eroare select\n");
        }

        if (FD_ISSET(master_socket, &readfds)) {
            if ((new_socket = accept(master_socket, (struct sockaddr *)&address, (socklen_t*)&addrlen)) < 0) {
                perror("Eroare: accept");
                exit(EXIT_FAILURE);
            }
            int i;
            for(i = 0; i < MAX_CLIENTS; i++) {
                if(clients[i].socket == 0) {
                    clients[i].socket = new_socket;
                    clients[i].is_active = 1;
                    send_message(new_socket, "Introdu numele de utilizator:"); 
                    break;
                }
            }
            if (i == MAX_CLIENTS) { 
                send_message(new_socket, "Serverul este plin. Te rog revino mai tarziu.");
                close(new_socket);
            }
        }

        for (int i = 0; i < MAX_CLIENTS; i++) {
            sd = clients[i].socket;

            if (FD_ISSET(sd, &readfds)) {
                memset(buffer, 0, BUFFER_SIZE);
                ssize_t valread = recv(sd, buffer, BUFFER_SIZE, 0);

                if (valread == 0) {
                    remove_client(i);
                    send_user_list_to_all();
                } else if (valread > 0) {
                    buffer[valread] = '\0'; 
                    if (strlen(clients[i].name) == 0) {
                        
                        if (is_name_unique(buffer)) {
                            strncpy(clients[i].name, buffer, 31);
                            printf("Clientul de pe socket %d s-a identificat ca: %s\n", sd, clients[i].name);
                            send_message(sd, "Bine ai venit! Conexiune reusita.");
                            send_user_list_to_all();
                        } else {
                            send_message(sd, "Numele este deja utilizat. Incearca altul:");
                        }
                    } else {
                        char temp_buffer[BUFFER_SIZE];
                        strncpy(temp_buffer, buffer, BUFFER_SIZE);
                        char *command = strtok(temp_buffer, " ");

                        if (command == NULL) {
                            
                        } else if (strcmp(command, "/update") == 0 || strcmp(command, "/list") == 0) {
                            printf("Comanda de update primita de la %s. Trimit lista de utilizatori.\n", clients[i].name);
                            send_user_list_to_all();
                        } else if (strcmp(command, "/pr") == 0) {
                            char *target_name = strtok(NULL, " ");
                            char *message_content_start = buffer + (target_name - temp_buffer) + strlen(target_name) + 1;
                            int sender_socket = clients[i].socket;

                            if (target_name != NULL && message_content_start[0] != '\0') {
                                int target_socket = find_client_socket_by_name(target_name);

                                if (target_socket != 0) {
                                    char private_message_to_target[BUFFER_SIZE + 50];
                                    char confirmation_to_sender[BUFFER_SIZE + 50];
                                    
                                    snprintf(private_message_to_target, sizeof(private_message_to_target), 
                                             "[PRIVAT de la %s]: %s", clients[i].name, message_content_start);
                                    send_message(target_socket, private_message_to_target);
                                    
                                    snprintf(confirmation_to_sender, sizeof(confirmation_to_sender), 
                                             "[PRIVAT catre %s]: %s", target_name, message_content_start);
                                    send_message(sender_socket, confirmation_to_sender); 

                                    printf("Mesaj privat de la %s catre %s rutat.\n", clients[i].name, target_name);
                                } else {
                                    send_message(clients[i].socket, "EROARE: Utilizatorul nu a fost gasit sau este deconectat.");
                                }
                            } else {
                                send_message(clients[i].socket, "EROARE: Utilizare: /pr <nume> <mesaj>");
                            }
                        } else {
                            if (buffer[0] != '/') {
                                handle_message(i, buffer);
                            } else {
                                send_message(clients[i].socket, "EROARE: Comanda necunoscuta sau format invalid.");
                            }
                        }
                    }
                }
            }
        }
    }

    return 0;
}