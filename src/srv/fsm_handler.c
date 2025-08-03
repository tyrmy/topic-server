#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../include/fsm_handler.h"

void fsm_init_client(fsm_client_t *client, int fd) {
    client->state = FSM_STATE_NEW;
    client->fd = fd;
    client->buffer_pos = 0;
    memset(client->buffer, '\0', BUFF_SIZE);
    memset(client->client_id, '\0', MAX_CLIENT_ID);
}

int fsm_handle_message(fsm_client_t *client, topic_system_t *ts, const char *data, int data_len) {
    (void)data_len; // Suppress unused parameter warning
    message_t msg;
    message_t response;
    char *serialized_response;
    int result = 0;
    
    // Parse the incoming message
    int parse_result = parse_message(data, &msg);
    if (parse_result != 0) {
        printf("Failed to parse message from client fd %d: %s\n", client->fd, get_error_message(parse_result));
        // Send detailed error response to client
        create_error_response(&response, MSG_TYPE_PUBLISH, "", "", parse_result);
        serialized_response = serialize_message(&response);
        if (serialized_response) {
            write(client->fd, serialized_response, strlen(serialized_response));
            free(serialized_response);
        }
        return -1;
    }
    
    DEBUG_PRINT("Received message type %d from client fd %d, client_id='%s', topic='%s', payload='%s'\n", 
           msg.type, client->fd, msg.client_id, msg.topic, msg.payload);
    DEBUG_PRINT("Client state: %d, client_id: '%s'\n", client->state, client->client_id);
    
    // Enforce authentication for all operations except initial registration
    if (client->state != FSM_STATE_AUTHENTICATED && client->state != FSM_STATE_READY && client->state != FSM_STATE_CONNECTED) {
        // Only allow registration messages from new clients
        if (client->state != FSM_STATE_NEW || 
            (msg.type != MSG_TYPE_PUBLISH && msg.type != MSG_TYPE_SUBSCRIBE) ||
            strlen(msg.client_id) == 0) {
            
            DEBUG_PRINT("Rejecting message from unauthenticated client fd %d (state: %d)\n", client->fd, client->state);
            create_error_response(&response, msg.type, msg.topic, "", ERROR_AUTHENTICATION_REQUIRED);
            serialized_response = serialize_message(&response);
            if (serialized_response) {
                write(client->fd, serialized_response, strlen(serialized_response));
                free(serialized_response);
            }
            return -1;
        }
    }
    
    switch (client->state) {
        case FSM_STATE_NEW:
            // Client should send their ID first - accept both PUBLISH and SUBSCRIBE messages for registration
            if ((msg.type == MSG_TYPE_PUBLISH || msg.type == MSG_TYPE_SUBSCRIBE) && strlen(msg.client_id) > 0) {
                DEBUG_PRINT("Attempting to register client '%s' with fd %d\n", msg.client_id, client->fd);
                // Register the client
                int reg_result = topic_system_register_client(ts, msg.client_id, client->fd);
                if (reg_result == 0) {
                    strncpy(client->client_id, msg.client_id, MAX_CLIENT_ID - 1);
                    client->state = FSM_STATE_AUTHENTICATED;
                    printf("Client '%s' authenticated\n", msg.client_id);
                    
                    // If this was a subscribe message, process it now that client is registered
                    if (msg.type == MSG_TYPE_SUBSCRIBE) {
                        DEBUG_PRINT("Processing subscription request for newly registered client '%s' to topic '%s'\n", msg.client_id, msg.topic);
                        result = topic_system_subscribe(ts, msg.client_id, msg.topic);
                        DEBUG_PRINT("Subscribe result: %d\n", result);
                        if (result == 0) {
                            create_response_message(&response, MSG_TYPE_SUBSCRIBE, msg.topic, msg.client_id, "Subscribed successfully");
                        } else {
                            create_error_response(&response, MSG_TYPE_SUBSCRIBE, msg.topic, msg.client_id, result);
                        }
                    } else {
                        // Send confirmation for publish-based registration
                        create_response_message(&response, MSG_TYPE_PUBLISH, "", msg.client_id, "Client registered successfully");
                    }
                } else {
                    // Send detailed error
                    printf("Client registration failed with error code: %d - %s\n", reg_result, get_error_message(reg_result));
                    if (msg.type == MSG_TYPE_SUBSCRIBE) {
                        create_error_response(&response, MSG_TYPE_SUBSCRIBE, msg.topic, "", reg_result);
                    } else {
                        create_error_response(&response, MSG_TYPE_PUBLISH, "", "", reg_result);
                    }
                }
                
                // Send response
                serialized_response = serialize_message(&response);
                if (serialized_response) {
                    write(client->fd, serialized_response, strlen(serialized_response));
                    free(serialized_response);
                }
            } else {
                // Send error - need client ID first
                if (msg.type == MSG_TYPE_SUBSCRIBE) {
                    create_error_response(&response, MSG_TYPE_SUBSCRIBE, msg.topic, "", CLIENT_ERROR_EMPTY_ID);
                } else {
                    create_error_response(&response, MSG_TYPE_PUBLISH, "", "", CLIENT_ERROR_EMPTY_ID);
                }
                serialized_response = serialize_message(&response);
                if (serialized_response) {
                    write(client->fd, serialized_response, strlen(serialized_response));
                    free(serialized_response);
                }
            }
            break;
            
        case FSM_STATE_CONNECTED:
            // Same as authenticated state
        case FSM_STATE_AUTHENTICATED:
            // Client is authenticated, can now send commands
            switch (msg.type) {
                case MSG_TYPE_REGISTER_TOPIC:
                    if (ts->dev_mode) {
                        result = topic_system_register_topic(ts, msg.topic);
                        if (result == 0) {
                            create_response_message(&response, MSG_TYPE_REGISTER_TOPIC, msg.topic, msg.client_id, "Topic registered successfully");
                        } else {
                            create_error_response(&response, MSG_TYPE_REGISTER_TOPIC, msg.topic, msg.client_id, result);
                        }
                    } else {
                        create_response_message(&response, MSG_TYPE_REGISTER_TOPIC, msg.topic, msg.client_id, "Topic registration not allowed in production mode");
                    }
                    break;
                    
                case MSG_TYPE_SUBSCRIBE:
                    DEBUG_PRINT("Attempting to subscribe client '%s' to topic '%s'\n", msg.client_id, msg.topic);
                    result = topic_system_subscribe(ts, msg.client_id, msg.topic);
                    DEBUG_PRINT("Subscribe result: %d\n", result);
                    if (result == 0) {
                        create_response_message(&response, MSG_TYPE_SUBSCRIBE, msg.topic, msg.client_id, "Subscribed successfully");
                    } else {
                        create_error_response(&response, MSG_TYPE_SUBSCRIBE, msg.topic, msg.client_id, result);
                    }
                    break;
                    
                case MSG_TYPE_UNSUBSCRIBE:
                    result = topic_system_unsubscribe(ts, msg.client_id, msg.topic);
                    if (result == 0) {
                        create_response_message(&response, MSG_TYPE_UNSUBSCRIBE, msg.topic, msg.client_id, "Unsubscribed successfully");
                    } else {
                        create_response_message(&response, MSG_TYPE_UNSUBSCRIBE, msg.topic, msg.client_id, "Failed to unsubscribe - topic or subscription may not exist");
                    }
                    break;
                    
                case MSG_TYPE_PUBLISH:
                    if (strcmp(msg.topic, "broadcast") == 0) {
                        result = topic_system_broadcast(ts, msg.client_id, msg.payload);
                        if (result >= 0) {
                            create_response_message(&response, MSG_TYPE_BROADCAST, msg.topic, msg.client_id, "Broadcast sent successfully");
                        } else {
                            create_error_response(&response, MSG_TYPE_BROADCAST, msg.topic, msg.client_id, result);
                        }
                    } else {
                        result = topic_system_publish(ts, msg.client_id, msg.topic, msg.payload);
                        if (result >= 0) {
                            create_response_message(&response, MSG_TYPE_PUBLISH, msg.topic, msg.client_id, "Message published successfully");
                        } else {
                            create_error_response(&response, MSG_TYPE_PUBLISH, msg.topic, msg.client_id, result);
                        }
                    }
                    break;
                    
                case MSG_TYPE_QUERY_TOPICS:
                    {
                        char *topics_list = topic_system_query_topics(ts);
                        if (topics_list) {
                            create_response_message(&response, MSG_TYPE_QUERY_TOPICS, "", msg.client_id, topics_list);
                            free(topics_list);
                        } else {
                            create_response_message(&response, MSG_TYPE_QUERY_TOPICS, "", msg.client_id, "Failed to query topics");
                        }
                    }
                    break;
                    
                default:
                    create_error_response(&response, MSG_TYPE_PUBLISH, "", msg.client_id, ERROR_UNKNOWN_MESSAGE_TYPE);
                    break;
            }
            
            // Send response
            serialized_response = serialize_message(&response);
            if (serialized_response) {
                write(client->fd, serialized_response, strlen(serialized_response));
                free(serialized_response);
            }
            break;
            
        case FSM_STATE_READY:
            // Client is ready for full communication
            // Same handling as authenticated state
            switch (msg.type) {
                case MSG_TYPE_REGISTER_TOPIC:
                    if (ts->dev_mode) {
                        result = topic_system_register_topic(ts, msg.topic);
                        if (result == 0) {
                            create_response_message(&response, MSG_TYPE_REGISTER_TOPIC, msg.topic, msg.client_id, "Topic registered successfully");
                        } else {
                            create_response_message(&response, MSG_TYPE_REGISTER_TOPIC, msg.topic, msg.client_id, "Failed to register topic");
                        }
                    } else {
                        create_response_message(&response, MSG_TYPE_REGISTER_TOPIC, msg.topic, msg.client_id, "Topic registration not allowed in production mode");
                    }
                    break;
                    
                case MSG_TYPE_SUBSCRIBE:
                    result = topic_system_subscribe(ts, msg.client_id, msg.topic);
                    if (result == 0) {
                        create_response_message(&response, MSG_TYPE_SUBSCRIBE, msg.topic, msg.client_id, "Subscribed successfully");
                    } else {
                        create_response_message(&response, MSG_TYPE_SUBSCRIBE, msg.topic, msg.client_id, "Failed to subscribe");
                    }
                    break;
                    
                case MSG_TYPE_UNSUBSCRIBE:
                    result = topic_system_unsubscribe(ts, msg.client_id, msg.topic);
                    if (result == 0) {
                        create_response_message(&response, MSG_TYPE_UNSUBSCRIBE, msg.topic, msg.client_id, "Unsubscribed successfully");
                    } else {
                        create_response_message(&response, MSG_TYPE_UNSUBSCRIBE, msg.topic, msg.client_id, "Failed to unsubscribe");
                    }
                    break;
                    
                case MSG_TYPE_PUBLISH:
                    if (strcmp(msg.topic, "broadcast") == 0) {
                        result = topic_system_broadcast(ts, msg.client_id, msg.payload);
                        if (result >= 0) {
                            create_response_message(&response, MSG_TYPE_BROADCAST, msg.topic, msg.client_id, "Broadcast sent successfully");
                        } else {
                            create_error_response(&response, MSG_TYPE_BROADCAST, msg.topic, msg.client_id, result);
                        }
                    } else {
                        result = topic_system_publish(ts, msg.client_id, msg.topic, msg.payload);
                        if (result >= 0) {
                            create_response_message(&response, MSG_TYPE_PUBLISH, msg.topic, msg.client_id, "Message published successfully");
                        } else {
                            create_error_response(&response, MSG_TYPE_PUBLISH, msg.topic, msg.client_id, result);
                        }
                    }
                    break;
                    
                case MSG_TYPE_QUERY_TOPICS:
                    {
                        char *topics_list = topic_system_query_topics(ts);
                        if (topics_list) {
                            create_response_message(&response, MSG_TYPE_QUERY_TOPICS, "", msg.client_id, topics_list);
                            free(topics_list);
                        } else {
                            create_response_message(&response, MSG_TYPE_QUERY_TOPICS, "", msg.client_id, "Failed to query topics");
                        }
                    }
                    break;
                    
                default:
                    create_error_response(&response, MSG_TYPE_PUBLISH, "", msg.client_id, ERROR_UNKNOWN_MESSAGE_TYPE);
                    break;
            }
            
            // Send response
            serialized_response = serialize_message(&response);
            if (serialized_response) {
                write(client->fd, serialized_response, strlen(serialized_response));
                free(serialized_response);
            }
            break;
            
        case FSM_STATE_DISCONNECTED:
            // Client is disconnected, shouldn't receive messages
            return -1;
            break;
    }
    
    return result;
}

int fsm_process_buffer(fsm_client_t *client, topic_system_t *ts) {
    char *newline_pos;
    char *line_start = client->buffer;
    int processed = 0;
    
    while ((newline_pos = strchr(line_start, '\n')) != NULL) {
        *newline_pos = '\0'; // Null-terminate the line
        
        if (strlen(line_start) > 0) {
            fsm_handle_message(client, ts, line_start, strlen(line_start));
            processed++;
        }
        
        line_start = newline_pos + 1;
    }
    
    // Move remaining data to beginning of buffer
    if (line_start > client->buffer) {
        int remaining = strlen(line_start);
        if (remaining > 0) {
            memmove(client->buffer, line_start, remaining);
            client->buffer_pos = remaining;
        } else {
            client->buffer_pos = 0;
        }
        client->buffer[client->buffer_pos] = '\0';
    }
    
    return processed;
}

void fsm_cleanup_client(fsm_client_t *client, topic_system_t *ts) {
    if (strlen(client->client_id) > 0) {
        topic_system_unregister_client(ts, client->fd);
    }
    client->state = FSM_STATE_DISCONNECTED;
    close(client->fd);
}

// Static arrays to track FSM clients
static fsm_client_t fsm_clients[MAX_CLIENTS];
static int fsm_client_count = 0;

int handle_comm(int client_fd, const char *data, int data_len, topic_system_t *ts) {
    DEBUG_PRINT("handle_comm called with fd=%d, data_len=%d, data='%.*s'\n", client_fd, data_len, data_len, data);
    
    // Find existing client or create new one
    int client_idx = -1;
    for (int i = 0; i < fsm_client_count; i++) {
        if (fsm_clients[i].fd == client_fd && fsm_clients[i].state != FSM_STATE_DISCONNECTED) {
            client_idx = i;
            break;
        }
    }
    
    if (client_idx == -1) {
        // New client - find a free slot (including previously disconnected ones)
        for (int i = 0; i < fsm_client_count; i++) {
            if (fsm_clients[i].state == FSM_STATE_DISCONNECTED) {
                client_idx = i;
                fsm_init_client(&fsm_clients[client_idx], client_fd);
                DEBUG_PRINT("Reusing FSM client slot %d for new fd %d\n", client_idx, client_fd);
                break;
            }
        }
        
        if (client_idx == -1) {
            // No free slot found, create new one
            if (fsm_client_count >= MAX_CLIENTS) {
                return -1; // Too many clients
            }
            client_idx = fsm_client_count++;
            fsm_init_client(&fsm_clients[client_idx], client_fd);
            DEBUG_PRINT("Created new FSM client slot %d for fd %d\n", client_idx, client_fd);
        }
    }
    
    // Add data to client's buffer
    fsm_client_t *client = &fsm_clients[client_idx];
    if (client->buffer_pos + data_len < BUFF_SIZE) {
        memcpy(client->buffer + client->buffer_pos, data, data_len);
        client->buffer_pos += data_len;
        client->buffer[client->buffer_pos] = '\0';
        
        // Process complete messages
        return fsm_process_buffer(client, ts);
    } else {
        // Buffer overflow
        printf("Buffer overflow for client fd %d\n", client_fd);
        return -1;
    }
}

void fsm_cleanup_client_by_fd(int client_fd, topic_system_t *ts) {
    DEBUG_PRINT("fsm_cleanup_client_by_fd called for fd %d\n", client_fd);
    
    // Find and cleanup the FSM client
    for (int i = 0; i < fsm_client_count; i++) {
        if (fsm_clients[i].fd == client_fd && fsm_clients[i].state != FSM_STATE_DISCONNECTED) {
            DEBUG_PRINT("Cleaning up FSM client slot %d for fd %d\n", i, client_fd);
            fsm_cleanup_client(&fsm_clients[i], ts);
            break;
        }
    }
}
