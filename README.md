# Topic-Based Messaging Server

A server that implements a topic-based messaging system similiar to pub-sub system. The topics are pre-defined in `topics.conf`.

## Message Protocol

The messaging has the following protocol format:
```
<message_type>|<topic>|<client_id>|<payload>|<timestamp>
```

### Message Types

- `0` - Register Topic (DEV mode only)
- `1` - Subscribe to Topic
- `2` - Unsubscribe from Topic
- `3` - Publish Message
- `4` - Query Available Topics
- `5` - Broadcast Message

## Client States

1. **NEW**: Initial state, waiting for client ID
2. **CONNECTED**: Client connected but not authenticated
3. **AUTHENTICATED**: Client authenticated and can send commands
4. **READY**: Client ready for full communication
5. **DISCONNECTED**: Client disconnected

## Running

To build run `make`.

### Start the Server

```bash
./bin/server
```

The server will:
1. Load topics from `topics.conf` (if available)
2. Start listening on port 8080
3. Enable development mode for dynamic topic registration

To monitor all messages on the bus:
```bash
./bin/topic_monitor
```

To log all messages with timestamps:
```bash
./bin/bus_logger
```

Now the logging feature could be used to create something that resembles ros bags in ROS/ROS2.

## Project Structure

```
src/
├── include/
│   ├── topic_system.h      # Topic system definitions
│   └── fsm_handler.h       # FSM handler definitions
├── srv/
│   ├── server.c           # Main server implementation
│   ├── topic_system.c     # Topic system implementation
│   └── fsm_handler.c      # FSM handler implementation
└── cli/
    ├── interactive_client.c # Interactive client for manual testing
    ├── topic_monitor.c     # Topic monitoring client
    └── bus_logger.c        # Message logging client
test/
├── test_integration_client.c # Integration test client
├── test_*.c               # Unit tests (Unity framework)
└── support/               # Test support files
```

## Configuration

### Topics Configuration File (`topics.conf`)

Create a `topics.conf` file to pre-register topics.

## Example messages

```
3||client1|register| # client egistration
1|chat|client1|| # subscribe to topic
3|chat|client1|Hello, world!| # publish a message
3|broadcast|client1|Broadcast message| # send a broadvast message
4||client1|| # query available topics
0|newtopic|client1|| # register a new topic (DEV mode)
```

## Testing

The project uses `ceedling` for tests.

### Test with Integration Client

```bash
./bin/test_integration_client <client_id>
```

Example:
```bash
./bin/test_integration_client client1
```

### Interactive Testing

For interactive testing, use the interactive client:
```bash
./bin/interactive_client [client_id]
```