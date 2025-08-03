#ifndef FSM_HANDLER_H
#define FSM_HANDLER_H

#include "topic_system.h"

// Forward declarations for constants
#ifndef BUFF_SIZE
#define BUFF_SIZE 4096
#endif

typedef enum {
    FSM_STATE_NEW,
    FSM_STATE_CONNECTED,
    FSM_STATE_AUTHENTICATED,
    FSM_STATE_READY,
    FSM_STATE_DISCONNECTED
} fsm_state_t;

typedef struct {
    fsm_state_t state;
    char client_id[MAX_CLIENT_ID];
    char buffer[BUFF_SIZE];
    int buffer_pos;
    int fd;
} fsm_client_t;

// FSM handler functions
void fsm_init_client(fsm_client_t *client, int fd);
int fsm_handle_message(fsm_client_t *client, topic_system_t *ts, const char *data, int data_len);
int fsm_process_buffer(fsm_client_t *client, topic_system_t *ts);
void fsm_cleanup_client(fsm_client_t *client, topic_system_t *ts);

// Main communication handler
int handle_comm(int client_fd, const char *data, int data_len, topic_system_t *ts);

// Client cleanup function for server to call on disconnect
void fsm_cleanup_client_by_fd(int client_fd, topic_system_t *ts);

#endif // FSM_HANDLER_H
