#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "../src/include/topic_system.h"

#define SERVER_IP "127.0.0.1"
#define SERVER_PORT 8080
#define BUFFER_SIZE 4096

int connect_to_server() {
    int sock_fd;
    struct sockaddr_in server_addr;
    
    // Create socket
    if ((sock_fd = socket(AF_INET, SOCK_STREAM, 0)) == -1) {
        perror("socket");
        return -1;
    }
    
    // Set up server address
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);
    
    if (inet_pton(AF_INET, SERVER_IP, &server_addr.sin_addr) <= 0) {
        perror("inet_pton");
        close(sock_fd);
        return -1;
    }
    
    // Connect to server
    if (connect(sock_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) == -1) {
        perror("connect");
        close(sock_fd);
        return -1;
    }
    
    printf("Connected to server at %s:%d\n", SERVER_IP, SERVER_PORT);
    return sock_fd;
}

void send_message(int sock_fd, message_type_t type, const char *topic, const char *client_id, const char *payload) {
    message_t msg;
    msg.type = type;
    strncpy(msg.topic, topic ? topic : "", MAX_TOPIC_NAME - 1);
    strncpy(msg.client_id, client_id ? client_id : "", MAX_CLIENT_ID - 1);
    strncpy(msg.payload, payload ? payload : "", MAX_MESSAGE_PAYLOAD - 1);
    msg.timestamp = time(NULL);
    
    char *serialized = serialize_message(&msg);
    if (serialized) {
        write(sock_fd, serialized, strlen(serialized));
        free(serialized);
    }
}

void receive_response(int sock_fd) {
    char buffer[BUFFER_SIZE];
    ssize_t bytes_read = read(sock_fd, buffer, sizeof(buffer) - 1);
    if (bytes_read > 0) {
        buffer[bytes_read] = '\0';
        printf("Server response: %s", buffer);
    }
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        printf("Usage: %s <client_id>\n", argv[0]);
        return 1;
    }
    
    const char *client_id = argv[1];
    int sock_fd = connect_to_server();
    
    if (sock_fd == -1) {
        return 1;
    }
    
    // Register client
    printf("Registering client with ID: %s\n", client_id);
    send_message(sock_fd, MSG_TYPE_PUBLISH, "", client_id, "");
    receive_response(sock_fd);
    
    // Query available topics
    printf("\nQuerying available topics...\n");
    send_message(sock_fd, MSG_TYPE_QUERY_TOPICS, "", client_id, "");
    receive_response(sock_fd);
    
    // Subscribe to a topic
    printf("\nSubscribing to 'chat' topic...\n");
    send_message(sock_fd, MSG_TYPE_SUBSCRIBE, "chat", client_id, "");
    receive_response(sock_fd);
    
    // Publish a message to the subscribed topic
    printf("\nPublishing message to 'chat' topic...\n");
    send_message(sock_fd, MSG_TYPE_PUBLISH, "chat", client_id, "Hello from integration test client!");
    receive_response(sock_fd);
    
    // Send a broadcast message
    printf("\nSending broadcast message...\n");
    send_message(sock_fd, MSG_TYPE_PUBLISH, "broadcast", client_id, "Broadcast message from integration test client!");
    receive_response(sock_fd);
    
    // Unsubscribe from topic
    printf("\nUnsubscribing from 'chat' topic...\n");
    send_message(sock_fd, MSG_TYPE_UNSUBSCRIBE, "chat", client_id, "");
    receive_response(sock_fd);
    
    close(sock_fd);
    printf("\nIntegration test completed.\n");
    return 0;
}
