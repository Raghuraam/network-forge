/*
 * ============================================================================
 * TCP ECHO SERVER IMPLEMENTATION
 * ============================================================================
 * 
 * This file implements a TCP echo server following RFC 862.
 * 
 * THE TCP SERVER LIFECYCLE:
 * 
 *     SERVER                              CLIENT
 *        |                                   |
 *        |  1. socket() - create socket      |
 *        |  2. bind() - assign address       |
 *        |  3. listen() - mark as passive    |
 *        |                                   |
 *        |<----- 4. connect() ---------------|  (TCP handshake: SYN, SYN-ACK, ACK)
 *        |                                   |
 *        |  5. accept() - get client socket  |
 *        |                                   |
 *        |<----- 6. send() -----------------|  (client sends data)
 *        |                                   |
 *        |  7. recv() - receive data         |
 *        |  8. send() - echo back ---------->|
 *        |                                   |
 *        |<----- 9. close() ----------------|  (client closes)
 *        |                                   |
 *        |  10. close() - cleanup            |
 *        
 * ============================================================================
 */

#include "echo_server.hpp"
#include <iostream>
#include <cstring>      // memset, strerror
#include <cerrno>       // errno
#include <thread>       // std::thread
#include <vector>       // std::vector
#include <sys/select.h> // select()

namespace echo {

/*
 * Constructor: Initialize member variables
 * We set server_fd_ to -1 to indicate "no socket yet"
 */
TcpServer::TcpServer(uint16_t port)
    : port_(port)
    , server_fd_(-1)
    , running_(false)
{
}

/*
 * Destructor: Clean up resources
 * Always close the socket if it's open to prevent resource leaks
 */
TcpServer::~TcpServer() {
    stop();
    if (server_fd_ >= 0) {
        ::close(server_fd_);
        server_fd_ = -1;
    }
}

/*
 * Move constructor: Transfer ownership of socket
 */
TcpServer::TcpServer(TcpServer&& other) noexcept
    : port_(other.port_)
    , server_fd_(other.server_fd_)
    , running_(other.running_.load())
{
    other.server_fd_ = -1;
    other.running_ = false;
}

/*
 * Move assignment: Transfer ownership of socket
 */
TcpServer& TcpServer::operator=(TcpServer&& other) noexcept {
    if (this != &other) {
        // Clean up our current resources
        if (server_fd_ >= 0) {
            ::close(server_fd_);
        }
        
        // Take ownership of other's resources
        port_ = other.port_;
        server_fd_ = other.server_fd_;
        running_ = other.running_.load();
        
        // Invalidate other's resources
        other.server_fd_ = -1;
        other.running_ = false;
    }
    return *this;
}

/*
 * ============================================================================
 * setupSocket() - Create and configure the server socket
 * ============================================================================
 * 
 * This function performs the first three steps of the TCP server lifecycle:
 * 1. socket() - Create a socket
 * 2. bind()   - Assign an address to the socket
 * 3. listen() - Mark the socket as passive (ready to accept connections)
 */
bool TcpServer::setupSocket() {
    /*
     * STEP 1: socket() - Create a socket
     * 
     * socket(domain, type, protocol)
     *   - domain:   AF_INET = IPv4, AF_INET6 = IPv6
     *   - type:     SOCK_STREAM = TCP, SOCK_DGRAM = UDP
     *   - protocol: 0 = let the system choose the appropriate protocol
     * 
     * Returns: File descriptor (>= 0) on success, -1 on error
     * 
     * A file descriptor is just an integer that the OS uses to identify
     * an open file/socket/pipe. It's like a handle or reference.
     */
    server_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd_ < 0) {
        std::cerr << "ERROR: socket() failed: " << strerror(errno) << std::endl;
        return false;
    }

    std::cout << "[DEBUG] Socket created, fd=" << server_fd_ << std::endl;

    /*
     * SOCKET OPTION: SO_REUSEADDR
     * 
     * By default, after closing a socket, the OS keeps the port in a 
     * TIME_WAIT state for a few minutes. This prevents immediate reuse.
     * 
     * SO_REUSEADDR allows us to bind to a port that's in TIME_WAIT.
     * This is very useful during development when restarting the server.
     * 
     * setsockopt(socket, level, option_name, option_value, option_len)
     *   - level: SOL_SOCKET for socket-level options
     */
    int opt = 1;
    if (::setsockopt(server_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        std::cerr << "ERROR: setsockopt(SO_REUSEADDR) failed: " << strerror(errno) << std::endl;
        return false;
    }

    /*
     * STEP 2: bind() - Assign an address to the socket
     * 
     * We need to tell the OS which IP address and port this socket should
     * listen on. We create a sockaddr_in structure to hold this info.
     */
    sockaddr_in server_addr{};  // Zero-initialize all fields
    
    /*
     * Fill in the address structure:
     * 
     * sin_family: Address family (must match socket domain)
     *             AF_INET = IPv4
     * 
     * sin_addr.s_addr: IP address to bind to
     *             INADDR_ANY = bind to ALL available network interfaces
     *             This means clients can connect via localhost, LAN IP, etc.
     * 
     * sin_port: Port number in NETWORK BYTE ORDER
     *           htons() = "host to network short" - converts from host byte
     *           order to network byte order (big-endian)
     */
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;  // or inet_addr("127.0.0.1") for localhost only
    server_addr.sin_port = htons(port_);       // Convert port to network byte order

    /*
     * bind(socket, address, address_length)
     * 
     * Associates the socket with the specified address.
     * 
     * Note: We cast sockaddr_in* to sockaddr* because bind() was designed
     * before C++ templates existed, so it uses a generic sockaddr type.
     */
    if (::bind(server_fd_, 
               reinterpret_cast<sockaddr*>(&server_addr), 
               sizeof(server_addr)) < 0) {
        std::cerr << "ERROR: bind() failed on port " << port_ 
                  << ": " << strerror(errno) << std::endl;
        
        if (errno == EADDRINUSE) {
            std::cerr << "HINT: Port " << port_ << " is already in use. "
                      << "Try a different port or wait a moment." << std::endl;
        } else if (errno == EACCES && port_ < 1024) {
            std::cerr << "HINT: Ports below 1024 require root/admin privileges. "
                      << "Try using port " << DEFAULT_PORT << " instead." << std::endl;
        }
        return false;
    }

    std::cout << "[DEBUG] Socket bound to port " << port_ << std::endl;

    /*
     * STEP 3: listen() - Mark the socket as passive
     * 
     * listen(socket, backlog)
     *   - backlog: Maximum number of pending connections in the queue
     *              If the queue is full, new connections may be rejected
     * 
     * After listen(), the socket is ready to accept incoming connections.
     * The socket is now in "passive" mode - it doesn't initiate connections,
     * it waits for them.
     */
    if (::listen(server_fd_, MAX_PENDING_CONNECTIONS) < 0) {
        std::cerr << "ERROR: listen() failed: " << strerror(errno) << std::endl;
        return false;
    }

    std::cout << "[DEBUG] Socket is now listening (backlog=" 
              << MAX_PENDING_CONNECTIONS << ")" << std::endl;

    return true;
}

/*
 * ============================================================================
 * start() - Main server loop
 * ============================================================================
 * 
 * This function runs the accept loop, handling incoming connections.
 * For each connection, it spawns a new thread to handle the client.
 */
void TcpServer::start() {
    if (!setupSocket()) {
        std::cerr << "ERROR: Failed to set up server socket" << std::endl;
        return;
    }

    running_ = true;
    std::cout << "TCP Echo server listening on :" << port_ << std::endl;
    std::cout << "Press Ctrl+C to stop the server" << std::endl;
    std::cout << "Test with: nc localhost " << port_ << std::endl;
    std::cout << std::endl;

    // Keep track of client threads for clean shutdown
    std::vector<std::thread> client_threads;

    while (running_) {
        /*
         * Use select() with timeout to avoid blocking indefinitely on accept()
         * This allows us to check running_ flag periodically for graceful shutdown
         * 
         * select() monitors file descriptors for readability/writability
         * When a listening socket is "readable", it means a connection is pending
         */
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(server_fd_, &read_fds);
        
        // Timeout: check running_ every 500ms
        struct timeval timeout;
        timeout.tv_sec = 0;
        timeout.tv_usec = 500000;  // 500 milliseconds
        
        int select_result = ::select(server_fd_ + 1, &read_fds, nullptr, nullptr, &timeout);
        
        if (select_result < 0) {
            if (errno == EINTR) {
                continue;  // Interrupted by signal, check running_ and retry
            }
            std::cerr << "ERROR: select() failed: " << strerror(errno) << std::endl;
            break;
        }
        
        if (select_result == 0) {
            // Timeout - no connections pending, loop back to check running_
            continue;
        }
        
        // Connection is pending, now accept() will not block
        /*
         * STEP 4: accept() - Accept the incoming connection
         * 
         * accept(listening_socket, client_address, address_length)
         * 
         * Since select() told us a connection is ready:
         * 1. TCP three-way handshake already completed (SYN, SYN-ACK, ACK)
         * 2. accept() returns a NEW socket just for this client
         * 3. The original socket continues listening for more connections
         * 
         * The client_addr structure is filled with the client's IP and port.
         */
        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);
        
        int client_fd = ::accept(server_fd_,
                                 reinterpret_cast<sockaddr*>(&client_addr),
                                 &client_len);

        if (client_fd < 0) {
            if (errno == EINTR || errno == EWOULDBLOCK || errno == EAGAIN) {
                continue;
            }
            if (!running_) {
                break;
            }
            std::cerr << "ERROR: accept() failed: " << strerror(errno) << std::endl;
            continue;
        }

        /*
         * Log the connection
         * 
         * We convert the client's address to a readable string using
         * inet_ntop() (network to presentation) and ntohs() (network to host short)
         */
        std::cout << "Accepted connection from: " << addrToString(client_addr) << std::endl;

        /*
         * STEP 5: Spawn a thread to handle this client
         * 
         * Why threads? So we can handle multiple clients simultaneously.
         * While one thread is echoing data to client A, we can accept
         * a connection from client B.
         * 
         * Alternative approaches:
         * - fork() - create a child process (more isolation, more overhead)
         * - async I/O with select()/poll()/epoll() - single thread, event-driven
         * - Thread pool - pre-created threads, less overhead
         */
        client_threads.emplace_back(
            &TcpServer::handleClient, this, client_fd, client_addr
        );

        // Detach thread so it cleans up automatically when done
        // (In production, you might want to track and join these)
        client_threads.back().detach();
    }

    std::cout << "Server stopped accepting new connections" << std::endl;
}

/*
 * ============================================================================
 * handleClient() - Handle a single client connection
 * ============================================================================
 * 
 * This function runs in its own thread, handling one client.
 * It implements the core echo functionality: read data, write it back.
 */
void TcpServer::handleClient(int client_fd, sockaddr_in client_addr) {
    // Use RAII to ensure socket is closed when we exit this function
    SocketGuard socket_guard(client_fd);
    
    std::string client_str = addrToString(client_addr);
    char buffer[BUFFER_SIZE];

    /*
     * Echo loop: receive data and send it back
     * 
     * recv(socket, buffer, length, flags)
     *   - Returns number of bytes received
     *   - Returns 0 when client closes connection gracefully
     *   - Returns -1 on error
     * 
     * send(socket, buffer, length, flags)
     *   - Returns number of bytes sent
     *   - May return less than requested (need to handle partial sends)
     *   - Returns -1 on error
     */
    while (running_) {
        /*
         * STEP 6: recv() - Receive data from client
         * 
         * This BLOCKS until data arrives or the connection closes.
         */
        ssize_t bytes_received = ::recv(client_fd, buffer, BUFFER_SIZE - 1, 0);

        if (bytes_received < 0) {
            if (errno == EINTR) {
                continue;  // Interrupted by signal, try again
            }
            std::cerr << "ERROR: recv() failed for " << client_str 
                      << ": " << strerror(errno) << std::endl;
            break;
        }

        if (bytes_received == 0) {
            /*
             * Client closed the connection gracefully
             * 
             * When the client calls close() or shutdown(), we receive 0 bytes.
             * This is how TCP signals end-of-stream.
             */
            std::cout << "Client disconnected: " << client_str << std::endl;
            break;
        }

        /*
         * STEP 7: send() - Echo data back to client
         * 
         * Important: send() might not send all data at once (especially for
         * large buffers). In production code, you should loop until all
         * data is sent. For this simple echo server, we'll send in one call.
         */
        ssize_t bytes_sent = ::send(client_fd, buffer, 
                                    static_cast<size_t>(bytes_received), 0);
        
        if (bytes_sent < 0) {
            std::cerr << "ERROR: send() failed for " << client_str 
                      << ": " << strerror(errno) << std::endl;
            break;
        }

        if (bytes_sent != bytes_received) {
            std::cerr << "WARNING: Partial send to " << client_str 
                      << " (sent " << bytes_sent << "/" << bytes_received << " bytes)"
                      << std::endl;
        }
    }

    // SocketGuard destructor will close client_fd
}

/*
 * stop() - Signal the server to stop
 */
void TcpServer::stop() {
    running_ = false;
    
    // Close the server socket to unblock accept()
    if (server_fd_ >= 0) {
        ::shutdown(server_fd_, SHUT_RDWR);
    }
}

} // namespace echo