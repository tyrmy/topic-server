#ifndef TOPIC_SYSTEM_H
#define TOPIC_SYSTEM_H

#include <time.h>
#include <stdbool.h>
#include <stdio.h>

// Forward declarations for constants that will be defined in server.c
#ifndef MAX_CLIENTS
#define MAX_CLIENTS 256
#endif

#ifndef BUFF_SIZE
#define BUFF_SIZE 4096
#endif

// Debug macro
#ifndef DEBUG
#define DEBUG 0
#endif

#if DEBUG
#define DEBUG_PRINT(fmt, ...) printf("[DEBUG] " fmt, ##__VA_ARGS__)
#else
#define DEBUG_PRINT(fmt, ...) do {} while(0)
#endif

#define MAX_TOPIC_NAME 64
#define MAX_CLIENT_ID 64
#define MAX_MESSAGE_PAYLOAD 1024
#define MAX_TOPICS 100
#define MAX_SUBSCRIBERS_PER_TOPIC 256

typedef enum {
    MSG_TYPE_REGISTER_TOPIC,
    MSG_TYPE_SUBSCRIBE,
    MSG_TYPE_UNSUBSCRIBE,
    MSG_TYPE_PUBLISH,
    MSG_TYPE_QUERY_TOPICS,
    MSG_TYPE_BROADCAST
} message_type_t;

// Error codes for detailed error reporting
typedef enum {
    // Parse errors
    PARSE_ERROR_INVALID_FORMAT = -1,
    PARSE_ERROR_INSUFFICIENT_FIELDS = -2,
    PARSE_ERROR_INVALID_MESSAGE_TYPE = -3,
    PARSE_ERROR_FIELD_TOO_LONG = -4,
    PARSE_ERROR_EMPTY_MESSAGE = -5,
    
    // Topic system errors
    TOPIC_ERROR_MAX_TOPICS_REACHED = -10,
    TOPIC_ERROR_ALREADY_EXISTS = -11,
    TOPIC_ERROR_NOT_FOUND = -12,
    TOPIC_ERROR_NOT_REGISTERED = -13,
    
    // Client errors
    CLIENT_ERROR_MAX_CLIENTS_REACHED = -20,
    CLIENT_ERROR_ID_ALREADY_EXISTS = -21,
    CLIENT_ERROR_FD_ALREADY_IN_USE = -22,
    CLIENT_ERROR_NOT_FOUND = -23,
    CLIENT_ERROR_NOT_AUTHENTICATED = -24,
    CLIENT_ERROR_EMPTY_ID = -25,
    
    // Subscription errors
    SUBSCRIBE_ERROR_TOPIC_NOT_FOUND = -30,
    SUBSCRIBE_ERROR_CLIENT_NOT_FOUND = -31,
    SUBSCRIBE_ERROR_ALREADY_SUBSCRIBED = -32,
    SUBSCRIBE_ERROR_MAX_SUBSCRIBERS = -33,
    SUBSCRIBE_ERROR_MAX_CLIENT_SUBSCRIPTIONS = -34,
    
    // Publish errors
    PUBLISH_ERROR_TOPIC_NOT_FOUND = -40,
    PUBLISH_ERROR_CLIENT_NOT_AUTHENTICATED = -41,
    PUBLISH_ERROR_SERIALIZATION_FAILED = -42,
    
    // General errors
    ERROR_BUFFER_OVERFLOW = -50,
    ERROR_MEMORY_ALLOCATION = -51,
    ERROR_UNKNOWN_MESSAGE_TYPE = -52,
    ERROR_AUTHENTICATION_REQUIRED = -53
} error_code_t;

typedef struct {
    char topic_name[MAX_TOPIC_NAME];
    char subscribers[MAX_SUBSCRIBERS_PER_TOPIC][MAX_CLIENT_ID];
    int subscriber_count;
    bool is_registered;
} topic_t;

typedef struct {
    char client_id[MAX_CLIENT_ID];
    char subscribed_topics[MAX_TOPICS][MAX_TOPIC_NAME];
    int topic_count;
    int fd;
} client_info_t;

typedef struct {
    message_type_t type;
    char topic[MAX_TOPIC_NAME];
    char client_id[MAX_CLIENT_ID];
    char payload[MAX_MESSAGE_PAYLOAD];
    time_t timestamp;
} message_t;

typedef struct {
    topic_t topics[MAX_TOPICS];
    int topic_count;
    client_info_t clients[MAX_CLIENTS];
    int client_count;
    bool dev_mode;
} topic_system_t;

// Topic system functions
void topic_system_init(topic_system_t *ts, bool dev_mode);
int topic_system_register_topic(topic_system_t *ts, const char *topic_name);
int topic_system_register_client(topic_system_t *ts, const char *client_id, int fd);
int topic_system_unregister_client(topic_system_t *ts, int fd);
int topic_system_subscribe(topic_system_t *ts, const char *client_id, const char *topic_name);
int topic_system_unsubscribe(topic_system_t *ts, const char *client_id, const char *topic_name);
int topic_system_publish(topic_system_t *ts, const char *client_id, const char *topic_name, const char *payload);
int topic_system_broadcast(topic_system_t *ts, const char *client_id, const char *payload);
char* topic_system_query_topics(topic_system_t *ts);

// Message parsing and serialization
int parse_message(const char *data, message_t *msg);
char* serialize_message(const message_t *msg);
void create_response_message(message_t *response, message_type_t type, const char *topic, const char *client_id, const char *payload);

// Error handling functions
const char* get_error_message(int error_code);
void create_error_response(message_t *response, message_type_t type, const char *topic, const char *client_id, int error_code);

// Configuration
int load_topic_config(topic_system_t *ts, const char *config_file);

#endif // TOPIC_SYSTEM_H
