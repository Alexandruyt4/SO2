#include <ncurses.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <sys/select.h> 
#include <errno.h>


#define PORT 8080
#define SERVER_IP "127.0.0.1"
#define MAX_MSG_LEN 512
#define INPUT_HEIGHT 3
#define USERLIST_WIDTH 25 

WINDOW *chat_win;
WINDOW *input_win;
WINDOW *userlist_win;

int client_fd;
char username[32];
int input_index = 0; 
char input_buffer[MAX_MSG_LEN]; 

void draw_windows() {
    int max_y, max_x;
    getmaxyx(stdscr, max_y, max_x);

    userlist_win = newwin(max_y - INPUT_HEIGHT, USERLIST_WIDTH, 0, max_x - USERLIST_WIDTH);
    box(userlist_win, 0, 0);
    mvwprintw(userlist_win, 0, 1, " Utilizatori ");
    wrefresh(userlist_win);

    chat_win = newwin(max_y - INPUT_HEIGHT, max_x - USERLIST_WIDTH, 0, 0);
    box(chat_win, 0, 0);
    scrollok(chat_win, TRUE); 
    wrefresh(chat_win);

    input_win = newwin(INPUT_HEIGHT, max_x, max_y - INPUT_HEIGHT, 0);
    box(input_win, 0, 0);
    wrefresh(input_win);

    wmove(input_win, 1, 1);
}

void display_message(const char *msg) {
    wprintw(chat_win, "%s\n", msg);
    wrefresh(chat_win); 
    
    wmove(input_win, 1, 1 + input_index);
    wrefresh(input_win); 
}

void update_user_list(const char *raw_list) {
    char list_copy[MAX_MSG_LEN]; 
    strncpy(list_copy, raw_list, MAX_MSG_LEN);
    list_copy[MAX_MSG_LEN - 1] = '\0';

    wclear(userlist_win);
    box(userlist_win, 0, 0);
    mvwprintw(userlist_win, 0, 1, " Utilizatori ");

    char *token = strtok(list_copy, ",");
    int line = 1;

    while (token != NULL) {
        mvwprintw(userlist_win, line++, 1, "%s", token);
        token = strtok(NULL, ",");
    }

    wrefresh(userlist_win);
}

void clear_input_box() {
    wclear(input_win);
    box(input_win, 0, 0);
    wmove(input_win, 1, 1);
    wrefresh(input_win);
}

void get_username() {
    int max_y, max_x;
    getmaxyx(stdscr, max_y, max_x);
    
    clear();
    mvprintw(max_y / 2, max_x / 2 - 20, "Introdu numele de utilizator (max 31 caractere): ");
    refresh();

    echo(); 
    getnstr(username, 31);
    noecho(); 
    
    send(client_fd, username, strlen(username), 0);
    
    clear();
    refresh();
}

void process_initial_server_messages() {
    char recv_buffer[MAX_MSG_LEN];
    fd_set read_fds;
    
    for (int i = 0; i < 3; i++) {
        FD_ZERO(&read_fds);
        FD_SET(client_fd, &read_fds);
        
        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 100000; 

        int activity = select(client_fd + 1, &read_fds, NULL, NULL, &tv);

        if (activity < 0 && errno != EINTR) {
            break; 
        }

        if (activity == 0) {
            break; 
        }

        if (FD_ISSET(client_fd, &read_fds)) {
            ssize_t valread = recv(client_fd, recv_buffer, MAX_MSG_LEN - 1, 0);
            
            if (valread > 0) {
                recv_buffer[valread] = '\0';
                
                if (strncmp(recv_buffer, "USERLIST:", 9) == 0) {
                    draw_windows(); 
                    update_user_list(recv_buffer + 9);
                    return; 
                } 
            } else {
                break;
            }
        }
    }
    
    draw_windows();
}


void run_chat_loop() {
    char recv_buffer[MAX_MSG_LEN];
    fd_set read_fds;
    int max_fd;
    int ch;
    char self_message[MAX_MSG_LEN + 40]; 

    max_fd = client_fd > 0 ? client_fd : 0;
    
    while (1) {
        FD_ZERO(&read_fds);
        FD_SET(client_fd, &read_fds);
        FD_SET(0, &read_fds); 

        wmove(input_win, 1, 1 + input_index);
        wrefresh(input_win);
        wrefresh(userlist_win); 
        
        int activity = select(max_fd + 1, &read_fds, NULL, NULL, NULL);

        if (activity < 0 && errno != EINTR) {
            perror("Eroare select");
            break;
        }
        
        if (FD_ISSET(client_fd, &read_fds)) {
            ssize_t valread = recv(client_fd, recv_buffer, MAX_MSG_LEN - 1, 0);
            
            if (valread > 0) {
                recv_buffer[valread] = '\0';
                
                if (strncmp(recv_buffer, "USERLIST:", 9) == 0) {
                    update_user_list(recv_buffer + 9);
                } else {
                    display_message(recv_buffer); 
                }
            } else if (valread == 0) {
                display_message("Serverul s-a deconectat. Apăsați Enter pentru a ieși.");
                break;
            } else {
                perror("Eroare recv");
                break;
            }
        }

        if (FD_ISSET(0, &read_fds)) {
            ch = wgetch(stdscr); 
            
            if (ch == ERR) continue;

            if (ch == '\n') { 
                input_buffer[input_index] = '\0';
                
                if (input_index > 0) {
                    if (strcmp(input_buffer, "/quit") == 0) {
                        break; 
                    }
                    
                    int is_command = (input_buffer[0] == '/') && 
                                     (strncmp(input_buffer, "/update", 7) == 0 || 
                                      strncmp(input_buffer, "/list", 5) == 0 || 
                                      strncmp(input_buffer, "/pr", 3) == 0);

                    send(client_fd, input_buffer, strlen(input_buffer), 0);
                    
                    if (!is_command) {
                        snprintf(self_message, sizeof(self_message), "[Eu (%s)]: %s", username, input_buffer);
                        display_message(self_message);
                    }
                }
                
                input_index = 0;
                memset(input_buffer, 0, MAX_MSG_LEN);
                clear_input_box(); 
            }
            else if (ch == KEY_BACKSPACE || ch == 127) { 
                if (input_index > 0) {
                    input_index--;
                    mvwdelch(input_win, 1, 1 + input_index); 
                }
            }
            else if (input_index < MAX_MSG_LEN - 1 && ch >= 32 && ch <= 126) { 
                input_buffer[input_index] = ch;
                mvwaddch(input_win, 1, 1 + input_index, ch); 
                input_index++;
            }
        }
    }
}

int main(int argc, char const *argv[]) {
    struct sockaddr_in serv_addr;
    
    initscr();
    cbreak();    
    noecho();    
    keypad(stdscr, TRUE); 

    if ((client_fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        endwin();
        perror("Eroare la crearea socket-ului");
        return -1;
    }

    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(PORT);

    if (inet_pton(AF_INET, SERVER_IP, &serv_addr.sin_addr) <= 0) {
        endwin();
        perror("Adresă IP invalidă/netușită");
        return -1;
    }

    if (connect(client_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        endwin();
        perror("Eroare la conectare");
        return -1;
    }
    
    get_username();

    process_initial_server_messages();

    run_chat_loop();

    close(client_fd);
    delwin(chat_win);
    delwin(input_win);
    delwin(userlist_win);
    endwin();

    return 0;
}