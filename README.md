# Topic-Based Messaging Server

A server that implements a topic-based messaging system similiar to pub-sub system. The topics are pre-defined in `topics.conf`.

## Message Protocol

Messages are serialized in the following format:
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

## Building

```bash
make
```

This will create:
- `bin/server` - The main server executable
- `bin/test_integration_client` - An integration test client for demonstration
- `bin/topic_monitor` - A monitoring client that subscribes to all topics
- `bin/bus_logger` - A logging client that logs all bus messages
- `bin/interactive_client` - An interactive client for manual testing

## Running

### Start the Server

```bash
./bin/server
```

The server will:
1. Load topics from `topics.conf` (if available)
2. Start listening on port 8080
3. Enable development mode for dynamic topic registration

### Monitor All Messages

To monitor all messages on the bus:
```bash
./bin/topic_monitor
```

### Log All Messages

To log all messages with timestamps:
```bash
./bin/bus_logger
```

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

Create a `topics.conf` file to pre-register topics:

```
# System topics
system
notifications
alerts

# Application topics
chat
status
events

# Custom topics
weather
news
updates
```

## Usage Examples

### Client Registration
```
3||client1|register|
```

### Subscribe to Topic
```
1|chat|client1||
```

### Publish Message
```
3|chat|client1|Hello, world!|
```

### Broadcast Message
```
3|broadcast|client1|Broadcast message|
```

### Query Topics
```
4||client1||
```

### Register Topic (DEV mode)
```
0|newtopic|client1||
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