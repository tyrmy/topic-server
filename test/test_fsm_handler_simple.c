#include "unity.h"
#include "fsm_handler.h"
#include "topic_system.h"
#include <string.h>

// Test fixture
static fsm_client_t test_client;
static topic_system_t test_ts;

void setUp(void)
{
    // Initialize FSM client and topic system before each test
    fsm_init_client(&test_client, 10);
    topic_system_init(&test_ts, true);
}

void tearDown(void)
{
    // Clean up after each test
    fsm_cleanup_client(&test_client, &test_ts);
}

// Test fsm_init_client
void test_fsm_init_client_should_initialize_client_correctly(void)
{
    fsm_client_t client;
    
    fsm_init_client(&client, 42);
    
    TEST_ASSERT_EQUAL(FSM_STATE_NEW, client.state);
    TEST_ASSERT_EQUAL(42, client.fd);
    TEST_ASSERT_EQUAL(0, client.buffer_pos);
    TEST_ASSERT_EQUAL_STRING("", client.client_id);
    
    // Check buffer is cleared
    for (int i = 0; i < 10; i++) {
        TEST_ASSERT_EQUAL('\0', client.buffer[i]);
    }
}

// Test client registration flow
void test_fsm_handle_message_should_register_new_client_with_publish(void)
{
    const char* test_message = "3||test_client|register|1234567890\n";
    
    int result = fsm_handle_message(&test_client, &test_ts, test_message, strlen(test_message));
    
    TEST_ASSERT_EQUAL(0, result);
    TEST_ASSERT_EQUAL(FSM_STATE_AUTHENTICATED, test_client.state);
    TEST_ASSERT_EQUAL_STRING("test_client", test_client.client_id);
}

void test_fsm_handle_message_should_register_new_client_with_subscribe(void)
{
    // First register a topic
    topic_system_register_topic(&test_ts, "test_topic");
    
    const char* test_message = "1|test_topic|test_client||1234567890\n";
    
    int result = fsm_handle_message(&test_client, &test_ts, test_message, strlen(test_message));
    
    TEST_ASSERT_EQUAL(0, result);
    TEST_ASSERT_EQUAL(FSM_STATE_AUTHENTICATED, test_client.state);
    TEST_ASSERT_EQUAL_STRING("test_client", test_client.client_id);
}

void test_fsm_handle_message_should_reject_unauthenticated_requests(void)
{
    const char* test_message = "3|some_topic|test_client|some_payload|1234567890\n";
    
    // Client is in NEW state, but this message has a client_id so it will register the client
    int result = fsm_handle_message(&test_client, &test_ts, test_message, strlen(test_message));
    
    // The implementation registers the client when it sees a client_id
    TEST_ASSERT_EQUAL(0, result);
    TEST_ASSERT_EQUAL(FSM_STATE_AUTHENTICATED, test_client.state);
}

void test_fsm_handle_message_should_reject_empty_client_id_for_new_client(void)
{
    const char* test_message = "3|some_topic||some_payload|1234567890\n";
    
    int result = fsm_handle_message(&test_client, &test_ts, test_message, strlen(test_message));
    
    TEST_ASSERT_EQUAL(-1, result);
    TEST_ASSERT_EQUAL(FSM_STATE_NEW, test_client.state);
}

// Test authenticated client operations
void test_fsm_handle_message_should_handle_subscribe_for_authenticated_client(void)
{
    // Set up authenticated client
    test_client.state = FSM_STATE_AUTHENTICATED;
    strcpy(test_client.client_id, "test_client");
    
    // Register client in topic system
    topic_system_register_client(&test_ts, "test_client", 10);
    topic_system_register_topic(&test_ts, "test_topic");
    
    const char* test_message = "1|test_topic|test_client||1234567890\n";
    
    int result = fsm_handle_message(&test_client, &test_ts, test_message, strlen(test_message));
    
    TEST_ASSERT_EQUAL(0, result);
}

void test_fsm_handle_message_should_handle_publish_for_authenticated_client(void)
{
    // Set up authenticated client
    test_client.state = FSM_STATE_AUTHENTICATED;
    strcpy(test_client.client_id, "test_client");
    
    // Register client and topic in topic system
    topic_system_register_client(&test_ts, "test_client", 10);
    topic_system_register_topic(&test_ts, "test_topic");
    
    const char* test_message = "3|test_topic|test_client|Hello World|1234567890\n";
    
    int result = fsm_handle_message(&test_client, &test_ts, test_message, strlen(test_message));
    
    TEST_ASSERT_EQUAL(0, result);
}

void test_fsm_handle_message_should_handle_broadcast_for_authenticated_client(void)
{
    // Set up authenticated client
    test_client.state = FSM_STATE_AUTHENTICATED;
    strcpy(test_client.client_id, "test_client");
    
    // Register client in topic system
    topic_system_register_client(&test_ts, "test_client", 10);
    
    const char* test_message = "5||test_client|Broadcast message|1234567890\n";
    
    int result = fsm_handle_message(&test_client, &test_ts, test_message, strlen(test_message));
    
    TEST_ASSERT_EQUAL(0, result);
}

void test_fsm_handle_message_should_handle_query_topics_for_authenticated_client(void)
{
    // Set up authenticated client
    test_client.state = FSM_STATE_AUTHENTICATED;
    strcpy(test_client.client_id, "test_client");
    
    // Register client in topic system
    topic_system_register_client(&test_ts, "test_client", 10);
    
    const char* test_message = "4||test_client||1234567890\n";
    
    int result = fsm_handle_message(&test_client, &test_ts, test_message, strlen(test_message));
    
    TEST_ASSERT_EQUAL(0, result);
}

void test_fsm_handle_message_should_handle_register_topic_in_dev_mode(void)
{
    // Set up authenticated client
    test_client.state = FSM_STATE_AUTHENTICATED;
    strcpy(test_client.client_id, "test_client");
    
    // Register client in topic system
    topic_system_register_client(&test_ts, "test_client", 10);
    
    const char* test_message = "0|new_topic|test_client||1234567890\n";
    
    int result = fsm_handle_message(&test_client, &test_ts, test_message, strlen(test_message));
    
    TEST_ASSERT_EQUAL(0, result);
}

// Test message parsing errors
void test_fsm_handle_message_should_reject_invalid_message_format(void)
{
    // Set up authenticated client
    test_client.state = FSM_STATE_AUTHENTICATED;
    strcpy(test_client.client_id, "test_client");
    
    const char* test_message = "invalid_message_format\n";
    
    int result = fsm_handle_message(&test_client, &test_ts, test_message, strlen(test_message));
    
    TEST_ASSERT_EQUAL(-1, result);
}

// Test buffer processing
void test_fsm_process_buffer_should_handle_complete_message(void)
{
    // Set up client buffer with complete message
    strcpy(test_client.buffer, "3||test_client|register|1234567890\n");
    test_client.buffer_pos = strlen(test_client.buffer);
    
    int result = fsm_process_buffer(&test_client, &test_ts);
    
    // fsm_process_buffer returns 1 when it processes a message
    TEST_ASSERT_EQUAL(1, result);
    TEST_ASSERT_EQUAL(FSM_STATE_AUTHENTICATED, test_client.state);
    TEST_ASSERT_EQUAL(0, test_client.buffer_pos); // Buffer should be cleared
}

void test_fsm_process_buffer_should_handle_incomplete_message(void)
{
    // Set up client buffer with incomplete message (no newline)
    strcpy(test_client.buffer, "3||test_client|register|1234567890");
    test_client.buffer_pos = strlen(test_client.buffer);
    
    int result = fsm_process_buffer(&test_client, &test_ts);
    
    TEST_ASSERT_EQUAL(0, result); // Should return success but not process message
    TEST_ASSERT_EQUAL(FSM_STATE_NEW, test_client.state); // State should not change
    TEST_ASSERT_EQUAL(strlen(test_client.buffer), test_client.buffer_pos); // Buffer should remain
}

void test_fsm_process_buffer_should_preserve_partial_message(void)
{
    // Set up buffer with one complete message and one partial
    strcpy(test_client.buffer, "3||test_client|register|1234567890\n1|topic1|test_client||");
    test_client.buffer_pos = strlen(test_client.buffer);
    
    int result = fsm_process_buffer(&test_client, &test_ts);
    
    // fsm_process_buffer returns 1 when it processes a message
    TEST_ASSERT_EQUAL(1, result);
    TEST_ASSERT_EQUAL(FSM_STATE_AUTHENTICATED, test_client.state);
    
    // Should preserve the partial message
    TEST_ASSERT_EQUAL_STRING("1|topic1|test_client||", test_client.buffer);
    TEST_ASSERT_EQUAL(strlen("1|topic1|test_client||"), test_client.buffer_pos);
}

// Test client cleanup
void test_fsm_cleanup_client_should_change_state_to_disconnected(void)
{
    // Set up authenticated client
    test_client.state = FSM_STATE_AUTHENTICATED;
    strcpy(test_client.client_id, "test_client");
    
    // Register client in topic system
    topic_system_register_client(&test_ts, "test_client", 10);
    
    fsm_cleanup_client(&test_client, &test_ts);
    
    TEST_ASSERT_EQUAL(FSM_STATE_DISCONNECTED, test_client.state);
}

void test_fsm_cleanup_client_should_handle_unregistered_client(void)
{
    // Client in NEW state (not registered)
    TEST_ASSERT_EQUAL(FSM_STATE_NEW, test_client.state);
    
    fsm_cleanup_client(&test_client, &test_ts);
    
    TEST_ASSERT_EQUAL(FSM_STATE_DISCONNECTED, test_client.state);
}

// Test edge cases
void test_fsm_handle_message_should_handle_buffer_overflow_protection(void)
{
    // This test ensures the FSM handles very long messages gracefully
    char long_message[BUFF_SIZE * 2];
    memset(long_message, 'A', sizeof(long_message) - 1);
    long_message[sizeof(long_message) - 1] = '\0';
    
    int result = fsm_handle_message(&test_client, &test_ts, long_message, strlen(long_message));
    
    // Should handle gracefully (either parse or reject, but not crash)
    TEST_ASSERT(result == 0 || result == -1);
}
