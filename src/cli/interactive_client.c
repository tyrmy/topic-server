#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <errno.h>
#include <time.h>
#include "../include/topic_system.h"

#define SERVER_IP "127.0.0.1"
#define SERVER_PORT 8080
#define BUFFER_SIZE 4096
#define MAX_INPUT_SIZE 1024

typedef struct {
    int socket_fd;
    char client_id[MAX_CLIENT_ID];
    bool connected;
    bool authenticated;
    pthread_t receiver_thread;
    bool receiver_running;
    pthread_mutex_t output_mutex;
} client_context_t;

static client_context_t g_client = {0};
static volatile bool g_running = true;

// Function declarations
int connect_to_server();
void* receiver_thread_func(void* arg);
void send_message(message_type_t type, const char* topic, const char* payload);
void handle_user_input();
void print_help();
void print_prompt();
void cleanup_and_exit(int sig);
void list_subscriptions();
void show_status();

// Color codes for better output
#define COLOR_RESET   "\033[0m"
#define COLOR_RED     "\033[31m"
#define COLOR_GREEN   "\033[32m"
#define COLOR_YELLOW  "\033[33m"
#define COLOR_BLUE    "\033[34m"
#define COLOR_MAGENTA "\033[35m"
#define COLOR_CYAN    "\033[36m"
#define COLOR_BOLD    "\033[1m"

int connect_to_server() {
    int sock_fd;
    struct sockaddr_in server_addr;
    
    if ((sock_fd = socket(AF_INET, SOCK_STREAM, 0)) == -1) {
        perror("socket");
        return -1;
    }
    
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);
    
    if (inet_pton(AF_INET, SERVER_IP, &server_addr.sin_addr) <= 0) {
        perror("inet_pton");
        close(sock_fd);
        return -1;
    }
    
    if (connect(sock_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) == -1) {
        perror("connect");
        close(sock_fd);
        return -1;
    }
    
    return sock_fd;
}

void send_message(message_type_t type, const char* topic, const char* payload) {
    if (!g_client.connected) {
        printf(COLOR_RED "Error: Not connected to server\n" COLOR_RESET);
        return;
    }
    
    message_t msg;
    msg.type = type;
    strncpy(msg.topic, topic ? topic : "", MAX_TOPIC_NAME - 1);
    msg.topic[MAX_TOPIC_NAME - 1] = '\0';
    strncpy(msg.client_id, g_client.client_id, MAX_CLIENT_ID - 1);
    msg.client_id[MAX_CLIENT_ID - 1] = '\0';
    strncpy(msg.payload, payload ? payload : "", MAX_MESSAGE_PAYLOAD - 1);
    msg.payload[MAX_MESSAGE_PAYLOAD - 1] = '\0';
    msg.timestamp = time(NULL);
    
    char *serialized = serialize_message(&msg);
    if (serialized) {
        ssize_t bytes_sent = write(g_client.socket_fd, serialized, strlen(serialized));
        if (bytes_sent == -1) {
            perror("write");
        }
        free(serialized);
    }
}

void* receiver_thread_func(void* arg) {
    (void)arg;
    char buffer[BUFFER_SIZE];
    char line_buffer[BUFFER_SIZE] = {0};
    int line_pos = 0;
    
    struct pollfd pfd;
    pfd.fd = g_client.socket_fd;
    pfd.events = POLLIN;
    
    while (g_client.receiver_running && g_running) {
        int poll_result = poll(&pfd, 1, 100); // 100ms timeout
        
        if (poll_result > 0 && (pfd.revents & POLLIN)) {
            ssize_t bytes_read = read(g_client.socket_fd, buffer, sizeof(buffer) - 1);
            
            if (bytes_read > 0) {
                buffer[bytes_read] = '\0';
                
                // Process incoming data character by character to handle line buffering
                for (int i = 0; i < bytes_read; i++) {
                    if (buffer[i] == '\n') {
                        // Complete line received
                        line_buffer[line_pos] = '\0';
                        
                        if (strlen(line_buffer) > 0) {
                            message_t received_msg;
                            if (parse_message(line_buffer, &received_msg) == 0) {
                                pthread_mutex_lock(&g_client.output_mutex);
                                
                                // Clear current line and move cursor up
                                printf("\r\033[K");
                                
                                // Print the received message with formatting
                                time_t timestamp = received_msg.timestamp;
                                struct tm *tm_info = localtime(&timestamp);
                                char time_str[64];
                                strftime(time_str, sizeof(time_str), "%H:%M:%S", tm_info);
                                
                                switch (received_msg.type) {
                                    case MSG_TYPE_PUBLISH:
                                        if (strcmp(received_msg.topic, "broadcast") == 0) {
                                            printf(COLOR_MAGENTA "[%s] BROADCAST from %s: %s\n" COLOR_RESET,
                                                   time_str, received_msg.client_id, received_msg.payload);
                                        } else {
                                            printf(COLOR_CYAN "[%s] %s/%s: %s\n" COLOR_RESET,
                                                   time_str, received_msg.topic, received_msg.client_id, received_msg.payload);
                                        }
                                        break;
                                    case MSG_TYPE_SUBSCRIBE:
                                        printf(COLOR_GREEN "[%s] SUBSCRIBE: %s\n" COLOR_RESET,
                                               time_str, received_msg.payload);
                                        break;
                                    case MSG_TYPE_UNSUBSCRIBE:
                                        printf(COLOR_YELLOW "[%s] UNSUBSCRIBE: %s\n" COLOR_RESET,
                                               time_str, received_msg.payload);
                                        break;
                                    case MSG_TYPE_QUERY_TOPICS:
                                        printf(COLOR_BLUE "[%s] TOPICS: %s\n" COLOR_RESET,
                                               time_str, received_msg.payload);
                                        break;
                                    case MSG_TYPE_REGISTER_TOPIC:
                                        printf(COLOR_GREEN "[%s] REGISTER_TOPIC: %s\n" COLOR_RESET,
                                               time_str, received_msg.payload);
                                        break;
                                    case MSG_TYPE_BROADCAST:
                                        printf(COLOR_MAGENTA "[%s] BROADCAST RESPONSE: %s\n" COLOR_RESET,
                                               time_str, received_msg.payload);
                                        break;
                                    default:
                                        printf(COLOR_RED "[%s] UNKNOWN MESSAGE TYPE %d: %s\n" COLOR_RESET,
                                               time_str, received_msg.type, received_msg.payload);
                                        break;
                                }
                                
                                // Restore the prompt
                                print_prompt();
                                fflush(stdout);
                                
                                pthread_mutex_unlock(&g_client.output_mutex);
                            } else {
                                pthread_mutex_lock(&g_client.output_mutex);
                                printf("\r\033[K");
                                printf(COLOR_RED "[ERROR] Failed to parse server message: %s\n" COLOR_RESET, line_buffer);
                                print_prompt();
                                fflush(stdout);
                                pthread_mutex_unlock(&g_client.output_mutex);
                            }
                        }
                        
                        line_pos = 0;
                    } else if (line_pos < BUFFER_SIZE - 1) {
                        line_buffer[line_pos++] = buffer[i];
                    }
                }
            } else if (bytes_read == 0) {
                // Connection closed
                pthread_mutex_lock(&g_client.output_mutex);
                printf(COLOR_RED "\nConnection to server lost\n" COLOR_RESET);
                pthread_mutex_unlock(&g_client.output_mutex);
                g_client.connected = false;
                break;
            } else if (errno != EAGAIN && errno != EWOULDBLOCK) {
                perror("read");
                g_client.connected = false;
                break;
            }
        } else if (poll_result == -1 && errno != EINTR) {
            perror("poll");
            break;
        }
    }
    
    return NULL;
}

void print_help() {
    printf(COLOR_BOLD "\n=== Interactive Bus Client Help ===\n" COLOR_RESET);
    printf(COLOR_CYAN "Connection Commands:\n" COLOR_RESET);
    printf("  connect <client_id>     - Connect and authenticate with server\n");
    printf("  disconnect              - Disconnect from server\n");
    printf("  status                  - Show connection status\n");
    printf("\n");
    printf(COLOR_CYAN "Topic Commands:\n" COLOR_RESET);
    printf("  topics                  - List all available topics\n");
    printf("  register <topic>        - Register a new topic (dev mode only)\n");
    printf("  subscribe <topic>       - Subscribe to a topic\n");
    printf("  unsubscribe <topic>     - Unsubscribe from a topic\n");
    printf("  subscriptions           - List your current subscriptions\n");
    printf("\n");
    printf(COLOR_CYAN "Messaging Commands:\n" COLOR_RESET);
    printf("  publish <topic> <msg>   - Publish message to a topic\n");
    printf("  broadcast <msg>         - Send broadcast message to all clients\n");
    printf("\n");
    printf(COLOR_CYAN "Other Commands:\n" COLOR_RESET);
    printf("  help                    - Show this help message\n");
    printf("  clear                   - Clear the screen\n");
    printf("  quit, exit              - Exit the client\n");
    printf("\n");
    printf(COLOR_YELLOW "Examples:\n" COLOR_RESET);
    printf("  connect myclient\n");
    printf("  subscribe chat\n");
    printf("  publish chat Hello everyone!\n");
    printf("  broadcast System maintenance in 5 minutes\n");
    printf("\n");
}

void print_prompt() {
    if (g_client.connected && g_client.authenticated) {
        printf(COLOR_GREEN "%s@bus> " COLOR_RESET, g_client.client_id);
    } else if (g_client.connected) {
        printf(COLOR_YELLOW "bus> " COLOR_RESET);
    } else {
        printf(COLOR_RED "bus(disconnected)> " COLOR_RESET);
    }
}

void show_status() {
    printf(COLOR_BOLD "\n=== Client Status ===\n" COLOR_RESET);
    printf("Connection: %s\n", g_client.connected ? COLOR_GREEN "Connected" COLOR_RESET : COLOR_RED "Disconnected" COLOR_RESET);
    printf("Authentication: %s\n", g_client.authenticated ? COLOR_GREEN "Authenticated" COLOR_RESET : COLOR_RED "Not authenticated" COLOR_RESET);
    if (g_client.authenticated) {
        printf("Client ID: %s%s%s\n", COLOR_CYAN, g_client.client_id, COLOR_RESET);
    }
    printf("Server: %s:%d\n", SERVER_IP, SERVER_PORT);
    printf("\n");
}

void cleanup_and_exit(int sig) {
    (void)sig;
    g_running = false;
    
    if (g_client.receiver_running) {
        g_client.receiver_running = false;
        if (g_client.connected) {
            close(g_client.socket_fd);
            g_client.connected = false;
        }
        pthread_join(g_client.receiver_thread, NULL);
    }
    
    pthread_mutex_destroy(&g_client.output_mutex);
    
    printf(COLOR_YELLOW "\nGoodbye!\n" COLOR_RESET);
    exit(0);
}

void handle_user_input() {
    char input[MAX_INPUT_SIZE];
    char *token;
    char *saveptr;
    
    while (g_running) {
        print_prompt();
        
        if (fgets(input, sizeof(input), stdin) == NULL) {
            if (feof(stdin)) {
                cleanup_and_exit(0);
            }
            continue;
        }
        
        // Remove newline
        input[strcspn(input, "\n")] = 0;
        
        // Skip empty input
        if (strlen(input) == 0) {
            continue;
        }
        
        // Parse command
        token = strtok_r(input, " ", &saveptr);
        if (!token) {
            continue;
        }
        
        pthread_mutex_lock(&g_client.output_mutex);
        
        if (strcmp(token, "help") == 0) {
            print_help();
        }
        else if (strcmp(token, "connect") == 0) {
            char *client_id = strtok_r(NULL, " ", &saveptr);
            if (!client_id) {
                printf(COLOR_RED "Usage: connect <client_id>\n" COLOR_RESET);
            } else if (g_client.connected) {
                printf(COLOR_YELLOW "Already connected. Disconnect first.\n" COLOR_RESET);
            } else {
                printf("Connecting to server...\n");
                g_client.socket_fd = connect_to_server();
                if (g_client.socket_fd != -1) {
                    g_client.connected = true;
                    strncpy(g_client.client_id, client_id, MAX_CLIENT_ID - 1);
                    g_client.client_id[MAX_CLIENT_ID - 1] = '\0';
                    
                    // Start receiver thread
                    g_client.receiver_running = true;
                    if (pthread_create(&g_client.receiver_thread, NULL, receiver_thread_func, NULL) == 0) {
                        printf(COLOR_GREEN "Connected to server at %s:%d\n" COLOR_RESET, SERVER_IP, SERVER_PORT);
                        
                        // Register with server
                        printf("Authenticating as '%s'...\n", client_id);
                        send_message(MSG_TYPE_PUBLISH, "", "");
                        
                        // Give server time to process registration
                        usleep(100000); // 100ms
                        g_client.authenticated = true;
                    } else {
                        perror("pthread_create");
                        close(g_client.socket_fd);
                        g_client.connected = false;
                    }
                } else {
                    printf(COLOR_RED "Failed to connect to server\n" COLOR_RESET);
                }
            }
        }
        else if (strcmp(token, "disconnect") == 0) {
            if (g_client.connected) {
                g_client.receiver_running = false;
                close(g_client.socket_fd);
                g_client.connected = false;
                g_client.authenticated = false;
                pthread_join(g_client.receiver_thread, NULL);
                printf(COLOR_YELLOW "Disconnected from server\n" COLOR_RESET);
            } else {
                printf(COLOR_RED "Not connected\n" COLOR_RESET);
            }
        }
        else if (strcmp(token, "status") == 0) {
            show_status();
        }
        else if (strcmp(token, "topics") == 0) {
            if (!g_client.authenticated) {
                printf(COLOR_RED "Must be connected and authenticated first\n" COLOR_RESET);
            } else {
                printf("Querying available topics...\n");
                send_message(MSG_TYPE_QUERY_TOPICS, "", "");
            }
        }
        else if (strcmp(token, "register") == 0) {
            char *topic = strtok_r(NULL, " ", &saveptr);
            if (!topic) {
                printf(COLOR_RED "Usage: register <topic>\n" COLOR_RESET);
            } else if (!g_client.authenticated) {
                printf(COLOR_RED "Must be connected and authenticated first\n" COLOR_RESET);
            } else {
                printf("Registering topic '%s'...\n", topic);
                send_message(MSG_TYPE_REGISTER_TOPIC, topic, "");
            }
        }
        else if (strcmp(token, "subscribe") == 0) {
            char *topic = strtok_r(NULL, " ", &saveptr);
            if (!topic) {
                printf(COLOR_RED "Usage: subscribe <topic>\n" COLOR_RESET);
            } else if (!g_client.authenticated) {
                printf(COLOR_RED "Must be connected and authenticated first\n" COLOR_RESET);
            } else {
                printf("Subscribing to topic '%s'...\n", topic);
                send_message(MSG_TYPE_SUBSCRIBE, topic, "");
            }
        }
        else if (strcmp(token, "unsubscribe") == 0) {
            char *topic = strtok_r(NULL, " ", &saveptr);
            if (!topic) {
                printf(COLOR_RED "Usage: unsubscribe <topic>\n" COLOR_RESET);
            } else if (!g_client.authenticated) {
                printf(COLOR_RED "Must be connected and authenticated first\n" COLOR_RESET);
            } else {
                printf("Unsubscribing from topic '%s'...\n", topic);
                send_message(MSG_TYPE_UNSUBSCRIBE, topic, "");
            }
        }
        else if (strcmp(token, "publish") == 0) {
            char *topic = strtok_r(NULL, " ", &saveptr);
            if (!topic) {
                printf(COLOR_RED "Usage: publish <topic> <message>\n" COLOR_RESET);
            } else if (!g_client.authenticated) {
                printf(COLOR_RED "Must be connected and authenticated first\n" COLOR_RESET);
            } else {
                char *message = saveptr; // Rest of the input is the message
                if (!message || strlen(message) == 0) {
                    printf(COLOR_RED "Usage: publish <topic> <message>\n" COLOR_RESET);
                } else {
                    printf("Publishing to topic '%s': %s\n", topic, message);
                    send_message(MSG_TYPE_PUBLISH, topic, message);
                }
            }
        }
        else if (strcmp(token, "broadcast") == 0) {
            char *message = saveptr; // Rest of the input is the message
            if (!message || strlen(message) == 0) {
                printf(COLOR_RED "Usage: broadcast <message>\n" COLOR_RESET);
            } else if (!g_client.authenticated) {
                printf(COLOR_RED "Must be connected and authenticated first\n" COLOR_RESET);
            } else {
                printf("Broadcasting: %s\n", message);
                send_message(MSG_TYPE_PUBLISH, "broadcast", message);
            }
        }
        else if (strcmp(token, "clear") == 0) {
            printf("\033[2J\033[H"); // Clear screen and move cursor to top
        }
        else if (strcmp(token, "quit") == 0 || strcmp(token, "exit") == 0) {
            pthread_mutex_unlock(&g_client.output_mutex);
            cleanup_and_exit(0);
        }
        else {
            printf(COLOR_RED "Unknown command: %s\n" COLOR_RESET, token);
            printf("Type 'help' for available commands.\n");
        }
        
        pthread_mutex_unlock(&g_client.output_mutex);
    }
}

int main(int argc, char *argv[]) {
    // Initialize mutex
    if (pthread_mutex_init(&g_client.output_mutex, NULL) != 0) {
        perror("pthread_mutex_init");
        return 1;
    }
    
    // Set up signal handlers
    signal(SIGINT, cleanup_and_exit);
    signal(SIGTERM, cleanup_and_exit);
    
    // Print welcome message
    printf(COLOR_BOLD COLOR_CYAN "=== Interactive Bus Client ===\n" COLOR_RESET);
    printf("Welcome to the interactive bus communication client!\n");
    printf("Type 'help' for available commands or 'connect <client_id>' to start.\n\n");
    
    // Handle command line argument for auto-connect
    if (argc >= 2) {
        strncpy(g_client.client_id, argv[1], MAX_CLIENT_ID - 1);
        g_client.client_id[MAX_CLIENT_ID - 1] = '\0';
        
        printf("Auto-connecting with client ID: %s\n", g_client.client_id);
        g_client.socket_fd = connect_to_server();
        if (g_client.socket_fd != -1) {
            g_client.connected = true;
            
            // Start receiver thread
            g_client.receiver_running = true;
            if (pthread_create(&g_client.receiver_thread, NULL, receiver_thread_func, NULL) == 0) {
                printf(COLOR_GREEN "Connected to server at %s:%d\n" COLOR_RESET, SERVER_IP, SERVER_PORT);
                
                // Register with server
                printf("Authenticating as '%s'...\n", g_client.client_id);
                send_message(MSG_TYPE_PUBLISH, "", "");
                
                // Give server time to process registration
                usleep(100000); // 100ms
                g_client.authenticated = true;
                printf(COLOR_GREEN "Authentication successful!\n" COLOR_RESET);
            } else {
                perror("pthread_create");
                close(g_client.socket_fd);
                g_client.connected = false;
            }
        } else {
            printf(COLOR_RED "Failed to connect to server\n" COLOR_RESET);
        }
    }
    
    // Main input loop
    handle_user_input();
    
    return 0;
}
