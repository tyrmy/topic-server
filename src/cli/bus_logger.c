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
#define CLIENT_ID "bus_logger"

static int sock_fd = -1;
static volatile int running = 1;

// Forward declaration
const char* get_timestamp();

void signal_handler(int sig) {
    (void)sig;
    printf("\n[%s] INFO: Shutting down bus logger...\n", get_timestamp());
    running = 0;
    if (sock_fd != -1) {
        close(sock_fd);
    }
}

const char* get_timestamp() {
    static char time_str[32];
    time_t now = time(NULL);
    struct tm *timeinfo = localtime(&now);
    strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", timeinfo);
    return time_str;
}

const char* get_message_type_string(message_type_t type) {
    switch (type) {
        case MSG_TYPE_REGISTER_TOPIC: return "REGISTER_TOPIC";
        case MSG_TYPE_SUBSCRIBE: return "SUBSCRIBE";
        case MSG_TYPE_UNSUBSCRIBE: return "UNSUBSCRIBE";
        case MSG_TYPE_PUBLISH: return "PUBLISH";
        case MSG_TYPE_QUERY_TOPICS: return "QUERY_TOPICS";
        case MSG_TYPE_BROADCAST: return "BROADCAST";
        default: return "UNKNOWN";
    }
}

int connect_to_server(const char *ip, int port) {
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
    server_addr.sin_port = htons(port);
    
    if (inet_pton(AF_INET, ip, &server_addr.sin_addr) <= 0) {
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
    
    printf("[%s] INFO: Connected to server at %s:%d\n", get_timestamp(), ip, port);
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
        printf("[%s] INFO: Server closed connection\n", get_timestamp());
        return NULL;
    } else {
        perror("read");
        return NULL;
    }
}

void parse_and_subscribe_to_topics(int fd, const char *topics_response) {
    printf("[%s] INFO: Subscribing to all available topics\n", get_timestamp());
    
    // Parse the response to extract topic names
    message_t response_msg;
    if (parse_message(topics_response, &response_msg) == 0) {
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
                    printf("[%s] INFO: Subscribing to topic '%s'\n", get_timestamp(), topic);
                    send_message(fd, MSG_TYPE_SUBSCRIBE, topic, CLIENT_ID, "");
                    
                    // Wait for subscription confirmation
                    char *sub_response = receive_response(fd);
                    if (sub_response) {
                        // Parse and log subscription response
                        message_t sub_msg;
                        if (parse_message(sub_response, &sub_msg) == 0) {
                            printf("[%s] INFO: Subscription confirmed for topic '%s'\n", get_timestamp(), topic);
                        }
                    }
                }
                
                topic = strtok(NULL, ",");
            }
            free(payload_copy);
        }
    }
}

void log_message(const char *raw_message) {
    message_t msg;
    if (parse_message(raw_message, &msg) == 0) {
        // Convert timestamp to readable format
        struct tm *timeinfo = localtime(&msg.timestamp);
        char msg_time_str[32];
        strftime(msg_time_str, sizeof(msg_time_str), "%Y-%m-%d %H:%M:%S", timeinfo);
        
        // Log in single line format: [timestamp] TYPE topic=TOPIC client=CLIENT payload="PAYLOAD"
        printf("[%s] %s topic=%s client=%s payload=\"%s\"\n", 
               msg_time_str,
               get_message_type_string(msg.type),
               msg.topic,
               msg.client_id,
               msg.payload);
    } else {
        // If parsing fails, log the raw message
        printf("[%s] RAW: %s", get_timestamp(), raw_message);
    }
    fflush(stdout); // Ensure immediate output for logging
}

int main(int argc, char *argv[]) {
    printf("[%s] INFO: Bus Logger - Logs all messages from all topics\n", get_timestamp());
    printf("[%s] INFO: Press Ctrl+C to exit\n", get_timestamp());
    
    // Parse command line arguments for optional server IP and port
    const char *server_ip = SERVER_IP;
    int server_port = SERVER_PORT;
    
    if (argc >= 2) {
        server_ip = argv[1];
    }
    if (argc >= 3) {
        server_port = atoi(argv[2]);
        if (server_port <= 0 || server_port > 65535) {
            printf("[%s] ERROR: Invalid port number: %s\n", get_timestamp(), argv[2]);
            return 1;
        }
    }
    
    // Set up signal handler for graceful shutdown
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Connect to server
    sock_fd = connect_to_server(server_ip, server_port);
    if (sock_fd == -1) {
        printf("[%s] ERROR: Failed to connect to server\n", get_timestamp());
        return 1;
    }
    
    // Register client
    printf("[%s] INFO: Registering client with ID: %s\n", get_timestamp(), CLIENT_ID);
    send_message(sock_fd, MSG_TYPE_PUBLISH, "", CLIENT_ID, "");
    
    char *reg_response = receive_response(sock_fd);
    if (reg_response) {
        printf("[%s] INFO: Registration successful\n", get_timestamp());
    }
    
    // Query available topics
    printf("[%s] INFO: Querying available topics...\n", get_timestamp());
    send_message(sock_fd, MSG_TYPE_QUERY_TOPICS, "", CLIENT_ID, "");
    
    char *topics_response = receive_response(sock_fd);
    if (topics_response) {
        parse_and_subscribe_to_topics(sock_fd, topics_response);
    }
    
    printf("[%s] INFO: Starting message logging (format: [timestamp] TYPE topic=TOPIC client=CLIENT payload=\"PAYLOAD\")\n", get_timestamp());
    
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
                log_message(message);
            } else {
                // Connection closed or error
                break;
            }
        }
        
        if (pfd.revents & (POLLHUP | POLLERR)) {
            printf("[%s] ERROR: Connection lost\n", get_timestamp());
            break;
        }
    }
    
    if (sock_fd != -1) {
        close(sock_fd);
    }
    
    printf("[%s] INFO: Bus logger stopped.\n", get_timestamp());
    return 0;
}
