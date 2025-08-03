#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../include/topic_system.h"

void topic_system_init(topic_system_t *ts, bool dev_mode) {
    ts->topic_count = 0;
    ts->client_count = 0;
    ts->dev_mode = dev_mode;
    
    // Initialize topics array
    for (int i = 0; i < MAX_TOPICS; i++) {
        memset(&ts->topics[i], 0, sizeof(topic_t));
        ts->topics[i].subscriber_count = 0;
        ts->topics[i].is_registered = false;
    }
    
    // Initialize clients array
    for (int i = 0; i < MAX_CLIENTS; i++) {
        memset(&ts->clients[i], 0, sizeof(client_info_t));
        ts->clients[i].fd = -1;
        ts->clients[i].topic_count = 0;
    }
    
    // Register broadcast topic by default
    topic_system_register_topic(ts, "broadcast");
}

int topic_system_register_topic(topic_system_t *ts, const char *topic_name) {
    if (ts->topic_count >= MAX_TOPICS) {
        return TOPIC_ERROR_MAX_TOPICS_REACHED;
    }
    
    // Check if topic already exists
    for (int i = 0; i < ts->topic_count; i++) {
        if (strcmp(ts->topics[i].topic_name, topic_name) == 0) {
            if (!ts->topics[i].is_registered) {
                ts->topics[i].is_registered = true;
                return 0; // Successfully registered existing topic
            }
            return TOPIC_ERROR_ALREADY_EXISTS;
        }
    }
    
    // Add new topic
    strncpy(ts->topics[ts->topic_count].topic_name, topic_name, MAX_TOPIC_NAME - 1);
    ts->topics[ts->topic_count].is_registered = true;
    ts->topics[ts->topic_count].subscriber_count = 0;
    ts->topic_count++;
    
    DEBUG_PRINT("Topic '%s' registered\n", topic_name);
    return 0;
}


int topic_system_register_client(topic_system_t *ts, const char *client_id, int fd) {
    DEBUG_PRINT("topic_system_register_client: registering client '%s' with fd %d\n", client_id, fd);
    
    // Check for empty client ID
    if (!client_id || strlen(client_id) == 0) {
        DEBUG_PRINT("topic_system_register_client: empty client ID\n");
        return CLIENT_ERROR_EMPTY_ID;
    }
    
    if (ts->client_count >= MAX_CLIENTS) {
        DEBUG_PRINT("topic_system_register_client: too many clients\n");
        return CLIENT_ERROR_MAX_CLIENTS_REACHED;
    }
    
    // Check if client ID already exists
    for (int i = 0; i < ts->client_count; i++) {
        if (strcmp(ts->clients[i].client_id, client_id) == 0) {
            DEBUG_PRINT("topic_system_register_client: client ID '%s' already exists\n", client_id);
            return CLIENT_ERROR_ID_ALREADY_EXISTS;
        }
    }
    
    // Check if fd is already in use by another client
    for (int i = 0; i < ts->client_count; i++) {
        if (ts->clients[i].fd == fd) {
            DEBUG_PRINT("topic_system_register_client: fd %d already in use by client '%s'\n", fd, ts->clients[i].client_id);
            return CLIENT_ERROR_FD_ALREADY_IN_USE;
        }
    }
    
    // Add new client
    strncpy(ts->clients[ts->client_count].client_id, client_id, MAX_CLIENT_ID - 1);
    ts->clients[ts->client_count].fd = fd;
    ts->clients[ts->client_count].topic_count = 0;
    ts->client_count++;
    
    DEBUG_PRINT("Client '%s' registered with fd %d, total clients: %d\n", client_id, fd, ts->client_count);
    return 0;
}

int topic_system_unregister_client(topic_system_t *ts, int fd) {
    for (int i = 0; i < ts->client_count; i++) {
        if (ts->clients[i].fd == fd) {
            // Remove client from all subscribed topics
            for (int j = 0; j < ts->clients[i].topic_count; j++) {
                topic_system_unsubscribe(ts, ts->clients[i].client_id, ts->clients[i].subscribed_topics[j]);
            }
            
            // Remove client from array
            for (int k = i; k < ts->client_count - 1; k++) {
                ts->clients[k] = ts->clients[k + 1];
            }
            ts->client_count--;
            
            DEBUG_PRINT("Client with fd %d unregistered\n", fd);
            return 0;
        }
    }
    return -1; // Client not found
}

int topic_system_subscribe(topic_system_t *ts, const char *client_id, const char *topic_name) {
    DEBUG_PRINT("topic_system_subscribe: client '%s' wants to subscribe to topic '%s'\n", client_id, topic_name);
    
    // Find the topic
    int topic_idx = -1;
    for (int i = 0; i < ts->topic_count; i++) {
        if (strcmp(ts->topics[i].topic_name, topic_name) == 0) {
            topic_idx = i;
            break;
        }
    }
    
    if (topic_idx == -1 || !ts->topics[topic_idx].is_registered) {
        DEBUG_PRINT("topic_system_subscribe: topic '%s' not found or not registered (topic_idx=%d)\n", topic_name, topic_idx);
        return SUBSCRIBE_ERROR_TOPIC_NOT_FOUND;
    }
    
    // Find the client and validate authentication
    int client_idx = -1;
    for (int i = 0; i < ts->client_count; i++) {
        if (strcmp(ts->clients[i].client_id, client_id) == 0) {
            client_idx = i;
            break;
        }
    }
    
    if (client_idx == -1) {
        DEBUG_PRINT("topic_system_subscribe: client '%s' not found in topic system (total clients: %d)\n", client_id, ts->client_count);
        for (int i = 0; i < ts->client_count; i++) {
            DEBUG_PRINT("  client[%d]: id='%s', fd=%d\n", i, ts->clients[i].client_id, ts->clients[i].fd);
        }
        return SUBSCRIBE_ERROR_CLIENT_NOT_FOUND;
    }
    
    // Check if already subscribed
    for (int i = 0; i < ts->topics[topic_idx].subscriber_count; i++) {
        if (strcmp(ts->topics[topic_idx].subscribers[i], client_id) == 0) {
            return SUBSCRIBE_ERROR_ALREADY_SUBSCRIBED;
        }
    }
    
    // Add to topic subscribers
    if (ts->topics[topic_idx].subscriber_count >= MAX_SUBSCRIBERS_PER_TOPIC) {
        return SUBSCRIBE_ERROR_MAX_SUBSCRIBERS;
    }
    
    strncpy(ts->topics[topic_idx].subscribers[ts->topics[topic_idx].subscriber_count], 
            client_id, MAX_CLIENT_ID - 1);
    ts->topics[topic_idx].subscriber_count++;
    
    // Add topic to client's subscribed topics
    if (ts->clients[client_idx].topic_count >= MAX_TOPICS) {
        return SUBSCRIBE_ERROR_MAX_CLIENT_SUBSCRIPTIONS;
    }
    
    strncpy(ts->clients[client_idx].subscribed_topics[ts->clients[client_idx].topic_count], 
            topic_name, MAX_TOPIC_NAME - 1);
    ts->clients[client_idx].topic_count++;
    
    DEBUG_PRINT("Client '%s' subscribed to topic '%s'\n", client_id, topic_name);
    return 0;
}

int topic_system_unsubscribe(topic_system_t *ts, const char *client_id, const char *topic_name) {
    // Find the topic
    int topic_idx = -1;
    for (int i = 0; i < ts->topic_count; i++) {
        if (strcmp(ts->topics[i].topic_name, topic_name) == 0) {
            topic_idx = i;
            break;
        }
    }
    
    if (topic_idx == -1) {
        return -1; // Topic not found
    }
    
    // Remove from topic subscribers
    for (int i = 0; i < ts->topics[topic_idx].subscriber_count; i++) {
        if (strcmp(ts->topics[topic_idx].subscribers[i], client_id) == 0) {
            // Remove subscriber
            for (int j = i; j < ts->topics[topic_idx].subscriber_count - 1; j++) {
                strcpy(ts->topics[topic_idx].subscribers[j], ts->topics[topic_idx].subscribers[j + 1]);
            }
            ts->topics[topic_idx].subscriber_count--;
            break;
        }
    }
    
    // Find and remove from client's subscribed topics
    for (int i = 0; i < ts->client_count; i++) {
        if (strcmp(ts->clients[i].client_id, client_id) == 0) {
            for (int j = 0; j < ts->clients[i].topic_count; j++) {
                if (strcmp(ts->clients[i].subscribed_topics[j], topic_name) == 0) {
                    // Remove topic
                    for (int k = j; k < ts->clients[i].topic_count - 1; k++) {
                        strcpy(ts->clients[i].subscribed_topics[k], ts->clients[i].subscribed_topics[k + 1]);
                    }
                    ts->clients[i].topic_count--;
                    break;
                }
            }
            break;
        }
    }
    
    DEBUG_PRINT("Client '%s' unsubscribed from topic '%s'\n", client_id, topic_name);
    return 0;
}

int topic_system_publish(topic_system_t *ts, const char *client_id, const char *topic_name, const char *payload) {
    // Validate client authentication first
    int client_fd = -1;
    for (int i = 0; i < ts->client_count; i++) {
        if (strcmp(ts->clients[i].client_id, client_id) == 0) {
            client_fd = ts->clients[i].fd;
            break;
        }
    }
    
    if (client_fd == -1) {
        DEBUG_PRINT("topic_system_publish: client '%s' not authenticated\n", client_id);
        return PUBLISH_ERROR_CLIENT_NOT_AUTHENTICATED;
    }
    
    // Find the topic
    int topic_idx = -1;
    for (int i = 0; i < ts->topic_count; i++) {
        if (strcmp(ts->topics[i].topic_name, topic_name) == 0) {
            topic_idx = i;
            break;
        }
    }
    
    if (topic_idx == -1 || !ts->topics[topic_idx].is_registered) {
        return PUBLISH_ERROR_TOPIC_NOT_FOUND;
    }
    
    // Create message with timestamp and sender ID
    message_t msg;
    msg.type = MSG_TYPE_PUBLISH;
    strncpy(msg.topic, topic_name, MAX_TOPIC_NAME - 1);
    strncpy(msg.client_id, client_id, MAX_CLIENT_ID - 1);
    strncpy(msg.payload, payload, MAX_MESSAGE_PAYLOAD - 1);
    msg.timestamp = time(NULL);
    
    // Serialize message
    char *serialized_msg = serialize_message(&msg);
    if (!serialized_msg) {
        return PUBLISH_ERROR_SERIALIZATION_FAILED;
    }
    
    // Send to all subscribers
    int sent_count = 0;
    for (int i = 0; i < ts->topics[topic_idx].subscriber_count; i++) {
        const char *subscriber_id = ts->topics[topic_idx].subscribers[i];
        
        // Find subscriber's fd
        for (int j = 0; j < ts->client_count; j++) {
            if (strcmp(ts->clients[j].client_id, subscriber_id) == 0) {
                int bytes_sent = write(ts->clients[j].fd, serialized_msg, strlen(serialized_msg));
                if (bytes_sent > 0) {
                    sent_count++;
                }
                break;
            }
        }
    }
    
    free(serialized_msg);
    printf("Published message to topic '%s' from client '%s', sent to %d subscribers\n", 
           topic_name, client_id, sent_count);
    return sent_count;
}

int topic_system_broadcast(topic_system_t *ts, const char *client_id, const char *payload) {
    // Validate client authentication first
    int client_fd = -1;
    for (int i = 0; i < ts->client_count; i++) {
        if (strcmp(ts->clients[i].client_id, client_id) == 0) {
            client_fd = ts->clients[i].fd;
            break;
        }
    }
    
    if (client_fd == -1) {
        DEBUG_PRINT("topic_system_broadcast: client '%s' not authenticated\n", client_id);
        return -2; // Client not authenticated
    }
    
    // Create broadcast message
    message_t msg;
    msg.type = MSG_TYPE_BROADCAST;
    strncpy(msg.topic, "broadcast", MAX_TOPIC_NAME - 1);
    strncpy(msg.client_id, client_id, MAX_CLIENT_ID - 1);
    strncpy(msg.payload, payload, MAX_MESSAGE_PAYLOAD - 1);
    msg.timestamp = time(NULL);
    
    // Serialize message
    char *serialized_msg = serialize_message(&msg);
    if (!serialized_msg) {
        return -1; // Serialization failed
    }
    
    // Send to all clients except sender
    int sent_count = 0;
    for (int i = 0; i < ts->client_count; i++) {
        if (strcmp(ts->clients[i].client_id, client_id) != 0) {
            int bytes_sent = write(ts->clients[i].fd, serialized_msg, strlen(serialized_msg));
            if (bytes_sent > 0) {
                sent_count++;
            }
        }
    }
    
    free(serialized_msg);
    printf("Broadcast message from client '%s', sent to %d clients\n", client_id, sent_count);
    return sent_count;
}

char* topic_system_query_topics(topic_system_t *ts) {
    char *result = malloc(MAX_TOPICS * MAX_TOPIC_NAME + 100);
    if (!result) {
        return NULL;
    }
    
    strcpy(result, "");
    bool first = true;
    for (int i = 0; i < ts->topic_count; i++) {
        if (ts->topics[i].is_registered) {
            if (!first) {
                strcat(result, ",");
            }
            strcat(result, ts->topics[i].topic_name);
            first = false;
        }
    }
    
    return result;
}

int parse_message(const char *data, message_t *msg) {
    DEBUG_PRINT("parse_message: parsing data '%s'\n", data);
    
    // Check for empty or null input
    if (!data || strlen(data) == 0) {
        return PARSE_ERROR_EMPTY_MESSAGE;
    }
    
    // Initialize message fields
    memset(msg->topic, 0, MAX_TOPIC_NAME);
    memset(msg->client_id, 0, MAX_CLIENT_ID);
    memset(msg->payload, 0, MAX_MESSAGE_PAYLOAD);
    
    // Use a more robust parsing approach with fixed field positions
    // Expected format: type|topic|client_id|payload|timestamp
    
    const char *start = data;
    const char *end;
    char temp_buffer[512];
    int field_count = 0;
    
    // Count pipes to validate format
    const char *temp = data;
    while ((temp = strchr(temp, '|')) != NULL) {
        field_count++;
        temp++;
    }
    
    // Need at least 3 pipes for minimum valid message (type|topic|client|payload)
    if (field_count < 3) {
        return PARSE_ERROR_INSUFFICIENT_FIELDS;
    }
    
    // Parse type (field 0)
    end = strchr(start, '|');
    if (!end) {
        return PARSE_ERROR_INVALID_FORMAT;
    }
    int len = end - start;
    if (len >= (int)sizeof(temp_buffer)) {
        return PARSE_ERROR_FIELD_TOO_LONG;
    }
    strncpy(temp_buffer, start, len);
    temp_buffer[len] = '\0';
    
    // Validate message type is numeric
    char *endptr;
    long type_val = strtol(temp_buffer, &endptr, 10);
    if (*endptr != '\0' && len > 0) {
        // Non-numeric message type, but allow it for compatibility
        msg->type = 0; // Default to 0 for non-numeric
    } else {
        msg->type = (int)type_val;
    }
    
    // Validate message type range (optional - for stricter validation)
    if (msg->type < 0 || msg->type > 10) {
        DEBUG_PRINT("Warning: message type %d is outside normal range\n", msg->type);
    }
    
    start = end + 1;
    
    // Parse topic (field 1)
    end = strchr(start, '|');
    if (!end) {
        return PARSE_ERROR_INVALID_FORMAT;
    }
    len = end - start;
    if (len >= MAX_TOPIC_NAME) {
        DEBUG_PRINT("Warning: topic name truncated from %d to %d characters\n", len, MAX_TOPIC_NAME - 1);
        len = MAX_TOPIC_NAME - 1;
    }
    strncpy(msg->topic, start, len);
    msg->topic[len] = '\0';
    start = end + 1;
    
    // Parse client_id (field 2)
    end = strchr(start, '|');
    if (!end) {
        return PARSE_ERROR_INVALID_FORMAT;
    }
    len = end - start;
    if (len >= MAX_CLIENT_ID) {
        DEBUG_PRINT("Warning: client ID truncated from %d to %d characters\n", len, MAX_CLIENT_ID - 1);
        len = MAX_CLIENT_ID - 1;
    }
    strncpy(msg->client_id, start, len);
    msg->client_id[len] = '\0';
    start = end + 1;
    
    // Parse payload (field 3) and timestamp (field 4)
    end = strchr(start, '|');
    if (end) {
        // There's a timestamp field
        len = end - start;
        if (len >= MAX_MESSAGE_PAYLOAD) {
            DEBUG_PRINT("Warning: payload truncated from %d to %d characters\n", len, MAX_MESSAGE_PAYLOAD - 1);
            len = MAX_MESSAGE_PAYLOAD - 1;
        }
        strncpy(msg->payload, start, len);
        msg->payload[len] = '\0';
        
        // Parse timestamp
        char *ts_start = (char *)(end + 1);
        char *ts_end;
        long timestamp_val = strtol(ts_start, &ts_end, 10);
        if (*ts_end != '\0' && *ts_end != '\n' && strlen(ts_start) > 0) {
            // Invalid timestamp, use current time
            DEBUG_PRINT("Warning: invalid timestamp '%s', using current time\n", ts_start);
            msg->timestamp = time(NULL);
        } else {
            msg->timestamp = timestamp_val;
        }
    } else {
        // No timestamp, treat everything as payload
        len = strlen(start);
        // Remove trailing newline if present
        if (len > 0 && start[len-1] == '\n') {
            len--;
        }
        if (len >= MAX_MESSAGE_PAYLOAD) {
            DEBUG_PRINT("Warning: payload truncated from %d to %d characters\n", len, MAX_MESSAGE_PAYLOAD - 1);
            len = MAX_MESSAGE_PAYLOAD - 1;
        }
        strncpy(msg->payload, start, len);
        msg->payload[len] = '\0';
        msg->timestamp = time(NULL);
    }
    
    DEBUG_PRINT("parse_message: parsed message type=%d, topic='%s', client_id='%s', payload='%s'\n", 
                msg->type, msg->topic, msg->client_id, msg->payload);
    return 0;
}

char* serialize_message(const message_t *msg) {
    char *result = malloc(MAX_TOPIC_NAME + MAX_CLIENT_ID + MAX_MESSAGE_PAYLOAD + 100);
    if (!result) {
        return NULL;
    }
    
    snprintf(result, MAX_TOPIC_NAME + MAX_CLIENT_ID + MAX_MESSAGE_PAYLOAD + 100,
             "%d|%s|%s|%s|%ld\n",
             msg->type, msg->topic, msg->client_id, msg->payload, msg->timestamp);
    
    return result;
}

void create_response_message(message_t *response, message_type_t type, const char *topic, const char *client_id, const char *payload) {
    response->type = type;
    strncpy(response->topic, topic ? topic : "", MAX_TOPIC_NAME - 1);
    strncpy(response->client_id, client_id ? client_id : "", MAX_CLIENT_ID - 1);
    strncpy(response->payload, payload ? payload : "", MAX_MESSAGE_PAYLOAD - 1);
    response->timestamp = time(NULL);
}

int load_topic_config(topic_system_t *ts, const char *config_file) {
    FILE *file = fopen(config_file, "r");
    if (!file) {
        printf("Warning: Could not open config file '%s'\n", config_file);
        return -1;
    }
    
    char line[256];
    int topics_loaded = 0;
    
    while (fgets(line, sizeof(line), file) && topics_loaded < MAX_TOPICS) {
        // Remove newline
        line[strcspn(line, "\n")] = 0;
        
        // Skip empty lines and comments
        if (strlen(line) == 0 || line[0] == '#') {
            continue;
        }
        
        // Register topic
        if (topic_system_register_topic(ts, line) == 0) {
            topics_loaded++;
        }
    }
    
    fclose(file);
    DEBUG_PRINT("Loaded %d topics from config file\n", topics_loaded);
    return topics_loaded;
}

// Error handling functions
const char* get_error_message(int error_code) {
    switch (error_code) {
        // Parse errors
        case PARSE_ERROR_INVALID_FORMAT:
            return "Invalid message format - expected 'type|topic|client|payload|timestamp'";
        case PARSE_ERROR_INSUFFICIENT_FIELDS:
            return "Insufficient fields in message - need at least 4 pipe-separated fields";
        case PARSE_ERROR_INVALID_MESSAGE_TYPE:
            return "Invalid message type - must be a number between 0-5";
        case PARSE_ERROR_FIELD_TOO_LONG:
            return "Message field exceeds maximum allowed length";
        case PARSE_ERROR_EMPTY_MESSAGE:
            return "Empty or null message received";
            
        // Topic system errors
        case TOPIC_ERROR_MAX_TOPICS_REACHED:
            return "Maximum number of topics reached - cannot register new topic";
        case TOPIC_ERROR_ALREADY_EXISTS:
            return "Topic already exists and is registered";
        case TOPIC_ERROR_NOT_FOUND:
            return "Topic does not exist";
        case TOPIC_ERROR_NOT_REGISTERED:
            return "Topic exists but is not registered";
            
        // Client errors
        case CLIENT_ERROR_MAX_CLIENTS_REACHED:
            return "Maximum number of clients reached - cannot register new client";
        case CLIENT_ERROR_ID_ALREADY_EXISTS:
            return "Client ID already exists - please choose a different ID";
        case CLIENT_ERROR_FD_ALREADY_IN_USE:
            return "File descriptor already in use by another client";
        case CLIENT_ERROR_NOT_FOUND:
            return "Client not found - please register first";
        case CLIENT_ERROR_NOT_AUTHENTICATED:
            return "Client not authenticated - please provide valid client ID";
        case CLIENT_ERROR_EMPTY_ID:
            return "Client ID cannot be empty";
            
        // Subscription errors
        case SUBSCRIBE_ERROR_TOPIC_NOT_FOUND:
            return "Cannot subscribe - topic does not exist";
        case SUBSCRIBE_ERROR_CLIENT_NOT_FOUND:
            return "Cannot subscribe - client not found or not registered";
        case SUBSCRIBE_ERROR_ALREADY_SUBSCRIBED:
            return "Already subscribed to this topic";
        case SUBSCRIBE_ERROR_MAX_SUBSCRIBERS:
            return "Topic has reached maximum number of subscribers";
        case SUBSCRIBE_ERROR_MAX_CLIENT_SUBSCRIPTIONS:
            return "Client has reached maximum number of subscriptions";
            
        // Publish errors
        case PUBLISH_ERROR_TOPIC_NOT_FOUND:
            return "Cannot publish - topic does not exist";
        case PUBLISH_ERROR_CLIENT_NOT_AUTHENTICATED:
            return "Cannot publish - client not authenticated";
        case PUBLISH_ERROR_SERIALIZATION_FAILED:
            return "Failed to serialize message for publishing";
            
        // General errors
        case ERROR_BUFFER_OVERFLOW:
            return "Buffer overflow - message too large";
        case ERROR_MEMORY_ALLOCATION:
            return "Memory allocation failed";
        case ERROR_UNKNOWN_MESSAGE_TYPE:
            return "Unknown message type - supported types are 0-5";
        case ERROR_AUTHENTICATION_REQUIRED:
            return "Authentication required - please register with a client ID first";
            
        default:
            return "Unknown error occurred";
    }
}

void create_error_response(message_t *response, message_type_t type, const char *topic, const char *client_id, int error_code) {
    const char *error_msg = get_error_message(error_code);
    create_response_message(response, type, topic ? topic : "", client_id ? client_id : "", error_msg);
}
