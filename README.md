# RFC 862 Echo Server

A C++ implementation of the Echo Protocol (RFC 862) for learning network programming fundamentals.

## What is the Echo Protocol?

The Echo Protocol is one of the simplest network protocols. As defined in [RFC 862](https://www.rfc-editor.org/rfc/rfc862):
- The server listens on port 7 (we use 7777 by default to avoid root privileges)
- When a client connects and sends data, the server echoes it back verbatim
- This continues until the client closes the connection

## Features

- **TCP and UDP support** - Switch between protocols with a command line flag
- **Multi-threaded TCP** - Handles multiple concurrent client connections
- **Clean shutdown** - Graceful handling of SIGINT (Ctrl+C) and SIGTERM
- **Educational comments** - Extensive documentation explaining networking concepts

## Building

```bash
# Create build directory
mkdir build && cd build

# Generate build files
cmake ..

# Build the project
make

# Or build in one line from project root:
cmake -B build && cmake --build build
```

## Usage

```bash
# Start TCP server on default port (7777)
./build/ccecho

# Start TCP server on custom port
./build/ccecho -p 8080

# Start UDP server
./build/ccecho -udp

# Start UDP server on custom port
./build/ccecho -udp -p 9999

# Show help
./build/ccecho -h
```

## Testing

### TCP Testing (with netcat)

Terminal 1 - Start the server:
```bash
./build/ccecho
```

Terminal 2 - Connect as client:
```bash
nc localhost 7777
Hello, World!    # You type this
Hello, World!    # Server echoes back
```

### UDP Testing

Terminal 1 - Start UDP server:
```bash
./build/ccecho -udp
```

Terminal 2 - Send UDP packets:
```bash
nc -u localhost 7777
Hello UDP!       # You type this
Hello UDP!       # Server echoes back
```

### Multiple Clients (TCP)

The TCP server supports multiple simultaneous connections. Open several terminals and connect to the same server - each connection is handled independently.

## Project Structure

```
echo-server/
├── CMakeLists.txt           # Build configuration
├── README.md                # This file
├── include/
│   └── echo_server.hpp      # Header with class definitions and concepts
└── src/
    ├── main.cpp             # Entry point and CLI parsing
    ├── tcp_server.cpp       # TCP server implementation
    └── udp_server.cpp       # UDP server implementation
```

## Key Concepts Covered

### Socket Programming
- `socket()` - Creating sockets
- `bind()` - Associating sockets with addresses
- `listen()` / `accept()` - TCP connection handling
- `recv()` / `send()` - TCP data transfer
- `recvfrom()` / `sendto()` - UDP data transfer
- `close()` / `shutdown()` - Proper cleanup

### Network Fundamentals
- TCP vs UDP characteristics
- Network byte order (endianness)
- Address structures (`sockaddr_in`)
- Port numbers and privileged ports

### C++ Best Practices
- RAII for resource management
- Move semantics for non-copyable resources
- Thread safety with `std::atomic`
- Signal handling for graceful shutdown

## Challenge Steps Implemented

From [Coding Challenges - Echo Server](https://codingchallenges.fyi/challenges/challenge-echo):

- [x] **Step 0** - Set up development environment
- [x] **Step 1** - Basic TCP server that accepts connections
- [x] **Step 2** - Handle multiple concurrent connections (threading)
- [x] **Step 3** - Echo data back until client disconnects
- [x] **Step 4** - Add UDP support with command line flag
- [x] **Step 5** - Clean shutdown handling

## Going Further

After completing this challenge, consider:
- [Build Your Own Web Server](https://codingchallenges.fyi/challenges/challenge-webserver)
- [Build Your Own Redis](https://codingchallenges.fyi/challenges/challenge-redis)
- [Build Your Own Load Balancer](https://codingchallenges.fyi/challenges/challenge-load-balancer)

## Documentation

📚 **[NETWORKING_FUNDAMENTALS.md](docs/NETWORKING_FUNDAMENTALS.md)** - Comprehensive guide covering:
- TCP vs UDP: When to use which
- TCP packet reordering deep dive (where do out-of-order packets wait?)
- Disadvantages of each protocol
- Network byte order explained
- Socket programming lifecycle

## License

MIT License - Feel free to use this code for learning!
