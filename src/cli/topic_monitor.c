#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <signal.h>
#include <time.h>
#include "../include/topic_system.h"

#define SERVER_IP "127.0.0.1"
#define SERVER_PORT 8080
#define BUFFER_SIZE 4096
#define CLIENT_ID "topic_monitor"

static int sock_fd = -1;
static volatile int running = 1;

void signal_handler(int sig) {
    (void)sig;
    printf("\nShutting down topic monitor...\n");
    running = 0;
    if (sock_fd != -1) {
        close(sock_fd);
    }
}

int connect_to_server() {
    int fd;
    struct sockaddr_in server_addr;
    
    // Create socket
    if ((fd = socket(AF_INET, SOCK_STREAM, 0)) == -1) {
        perror("socket");
        return -1;
    }
    
    // Set up server address
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);
    
    if (inet_pton(AF_INET, SERVER_IP, &server_addr.sin_addr) <= 0) {
        perror("inet_pton");
        close(fd);
        return -1;
    }
    
    // Connect to server
    if (connect(fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) == -1) {
        perror("connect");
        close(fd);
        return -1;
    }
    
    printf("Connected to server at %s:%d\n", SERVER_IP, SERVER_PORT);
    return fd;
}

void send_message(int fd, message_type_t type, const char *topic, const char *client_id, const char *payload) {
    message_t msg;
    msg.type = type;
    strncpy(msg.topic, topic ? topic : "", MAX_TOPIC_NAME - 1);
    msg.topic[MAX_TOPIC_NAME - 1] = '\0';
    strncpy(msg.client_id, client_id ? client_id : "", MAX_CLIENT_ID - 1);
    msg.client_id[MAX_CLIENT_ID - 1] = '\0';
    strncpy(msg.payload, payload ? payload : "", MAX_MESSAGE_PAYLOAD - 1);
    msg.payload[MAX_MESSAGE_PAYLOAD - 1] = '\0';
    msg.timestamp = time(NULL);
    
    char *serialized = serialize_message(&msg);
    if (serialized) {
        ssize_t bytes_sent = write(fd, serialized, strlen(serialized));
        if (bytes_sent == -1) {
            perror("write");
        } else {
            printf("Sent: %s", serialized);
        }
        free(serialized);
    }
}

char* receive_response(int fd) {
    static char buffer[BUFFER_SIZE];
    ssize_t bytes_read = read(fd, buffer, sizeof(buffer) - 1);
    if (bytes_read > 0) {
        buffer[bytes_read] = '\0';
        return buffer;
    } else if (bytes_read == 0) {
        printf("Server closed connection\n");
        return NULL;
    } else {
        perror("read");
        return NULL;
    }
}

void parse_and_subscribe_to_topics(int fd, const char *topics_response) {
    printf("\nAvailable topics from server response:\n");
    printf("Raw response: %s\n", topics_response);
    
    // Parse the response to extract topic names
    // The response format should be: type|topic|client_id|payload|timestamp
    message_t response_msg;
    if (parse_message(topics_response, &response_msg) == 0) {
        printf("Parsed payload: '%s'\n", response_msg.payload);
        
        // The payload should contain topic names separated by commas
        char *payload_copy = strdup(response_msg.payload);
        if (payload_copy) {
            char *topic = strtok(payload_copy, ",");
            while (topic != NULL) {
                // Trim whitespace
                while (*topic == ' ' || *topic == '\t') topic++;
                char *end = topic + strlen(topic) - 1;
                while (end > topic && (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r')) {
                    *end = '\0';
                    end--;
                }
                
                if (strlen(topic) > 0) {
                    printf("Subscribing to topic: '%s'\n", topic);
                    send_message(fd, MSG_TYPE_SUBSCRIBE, topic, CLIENT_ID, "");
                    
                    // Wait for subscription confirmation
                    char *sub_response = receive_response(fd);
                    if (sub_response) {
                        printf("Subscription response: %s", sub_response);
                    }
                }
                
                topic = strtok(NULL, ",");
            }
            free(payload_copy);
        }
    }
}

void print_formatted_message(const char *raw_message) {
    message_t msg;
    if (parse_message(raw_message, &msg) == 0) {
        // Convert timestamp to readable format
        struct tm *timeinfo = localtime(&msg.timestamp);
        char time_str[64];
        strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", timeinfo);
        
        printf("\n=== MESSAGE RECEIVED ===\n");
        printf("Time: %s\n", time_str);
        printf("Type: ");
        switch (msg.type) {
            case MSG_TYPE_REGISTER_TOPIC: printf("REGISTER_TOPIC"); break;
            case MSG_TYPE_SUBSCRIBE: printf("SUBSCRIBE"); break;
            case MSG_TYPE_UNSUBSCRIBE: printf("UNSUBSCRIBE"); break;
            case MSG_TYPE_PUBLISH: printf("PUBLISH"); break;
            case MSG_TYPE_QUERY_TOPICS: printf("QUERY_TOPICS"); break;
            case MSG_TYPE_BROADCAST: printf("BROADCAST"); break;
            default: printf("UNKNOWN(%d)", msg.type); break;
        }
        printf("\n");
        printf("Topic: %s\n", msg.topic);
        printf("Client: %s\n", msg.client_id);
        printf("Payload: %s\n", msg.payload);
        printf("========================\n");
    } else {
        printf("\n=== RAW MESSAGE ===\n");
        printf("%s", raw_message);
        printf("===================\n");
    }
}

int main() {
    printf("Topic Monitor - Subscribes to all topics and displays messages\n");
    printf("Press Ctrl+C to exit\n\n");
    
    // Set up signal handler for graceful shutdown
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Connect to server
    sock_fd = connect_to_server();
    if (sock_fd == -1) {
        return 1;
    }
    
    // Register client
    printf("Registering client with ID: %s\n", CLIENT_ID);
    send_message(sock_fd, MSG_TYPE_PUBLISH, "", CLIENT_ID, "");
    
    char *reg_response = receive_response(sock_fd);
    if (reg_response) {
        printf("Registration response: %s", reg_response);
    }
    
    // Query available topics
    printf("\nQuerying available topics...\n");
    send_message(sock_fd, MSG_TYPE_QUERY_TOPICS, "", CLIENT_ID, "");
    
    char *topics_response = receive_response(sock_fd);
    if (topics_response) {
        parse_and_subscribe_to_topics(sock_fd, topics_response);
    }
    
    printf("\n=== Starting message monitoring ===\n");
    printf("Listening for messages on all subscribed topics...\n");
    
    // Set up polling for incoming messages
    struct pollfd pfd;
    pfd.fd = sock_fd;
    pfd.events = POLLIN;
    
    while (running) {
        int poll_result = poll(&pfd, 1, 1000); // 1 second timeout
        
        if (poll_result == -1) {
            if (running) { // Only print error if we're not shutting down
                perror("poll");
            }
            break;
        } else if (poll_result == 0) {
            // Timeout - continue loop
            continue;
        }
        
        if (pfd.revents & POLLIN) {
            char *message = receive_response(sock_fd);
            if (message) {
                print_formatted_message(message);
            } else {
                // Connection closed or error
                break;
            }
        }
        
        if (pfd.revents & (POLLHUP | POLLERR)) {
            printf("Connection lost\n");
            break;
        }
    }
    
    if (sock_fd != -1) {
        close(sock_fd);
    }
    
    printf("Topic monitor stopped.\n");
    return 0;
}
