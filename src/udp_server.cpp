/*
 * ============================================================================
 * UDP ECHO SERVER IMPLEMENTATION
 * ============================================================================
 * 
 * This file implements a UDP echo server following RFC 862.
 * 
 * UDP vs TCP - Key Differences:
 * 
 * TCP (Connection-oriented):
 *   socket() → bind() → listen() → accept() → recv/send → close()
 *                                      ↓
 *                        Creates NEW socket per client
 * 
 * UDP (Connectionless):
 *   socket() → bind() → recvfrom/sendto → close()
 *                          ↓
 *           SAME socket handles ALL clients
 *           Each datagram includes sender's address
 * 
 * UDP CHARACTERISTICS:
 * - No connection establishment (no handshake overhead)
 * - No guaranteed delivery (packets can be lost)
 * - No ordering (packets may arrive out of order)
 * - Message boundaries preserved (each send = one recv)
 * - Lower latency than TCP
 * - Less overhead than TCP
 * 
 * ============================================================================
 */

#include "echo_server.hpp"
#include <iostream>
#include <cstring>  // memset, strerror
#include <cerrno>   // errno

namespace echo {

/*
 * Constructor: Initialize member variables
 */
UdpServer::UdpServer(uint16_t port)
    : port_(port)
    , socket_fd_(-1)
    , running_(false)
{
}

/*
 * Destructor: Clean up the socket
 */
UdpServer::~UdpServer() {
    stop();
    if (socket_fd_ >= 0) {
        ::close(socket_fd_);
        socket_fd_ = -1;
    }
}

/*
 * Move constructor
 */
UdpServer::UdpServer(UdpServer&& other) noexcept
    : port_(other.port_)
    , socket_fd_(other.socket_fd_)
    , running_(other.running_.load())
{
    other.socket_fd_ = -1;
    other.running_ = false;
}

/*
 * Move assignment
 */
UdpServer& UdpServer::operator=(UdpServer&& other) noexcept {
    if (this != &other) {
        if (socket_fd_ >= 0) {
            ::close(socket_fd_);
        }
        
        port_ = other.port_;
        socket_fd_ = other.socket_fd_;
        running_ = other.running_.load();
        
        other.socket_fd_ = -1;
        other.running_ = false;
    }
    return *this;
}

/*
 * ============================================================================
 * setupSocket() - Create and configure the UDP socket
 * ============================================================================
 * 
 * UDP setup is simpler than TCP - no listen() needed!
 */
bool UdpServer::setupSocket() {
    /*
     * STEP 1: socket() - Create a UDP socket
     * 
     * Key difference from TCP: SOCK_DGRAM instead of SOCK_STREAM
     * 
     * SOCK_DGRAM = Datagram socket (UDP)
     *   - Preserves message boundaries
     *   - Best-effort delivery
     *   - Unordered
     * 
     * SOCK_STREAM = Stream socket (TCP)
     *   - Byte stream (no message boundaries)
     *   - Reliable delivery
     *   - Ordered
     */
    socket_fd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd_ < 0) {
        std::cerr << "ERROR: socket() failed: " << strerror(errno) << std::endl;
        return false;
    }

    std::cout << "[DEBUG] UDP Socket created, fd=" << socket_fd_ << std::endl;

    // SO_REUSEADDR - allow quick restart of server
    int opt = 1;
    if (::setsockopt(socket_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        std::cerr << "ERROR: setsockopt(SO_REUSEADDR) failed: " << strerror(errno) << std::endl;
        return false;
    }

    /*
     * STEP 2: bind() - Assign address to socket
     * 
     * Same as TCP - we tell the OS which IP and port to use.
     */
    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port_);

    if (::bind(socket_fd_,
               reinterpret_cast<sockaddr*>(&server_addr),
               sizeof(server_addr)) < 0) {
        std::cerr << "ERROR: bind() failed on port " << port_ 
                  << ": " << strerror(errno) << std::endl;
        
        if (errno == EADDRINUSE) {
            std::cerr << "HINT: Port " << port_ << " is already in use." << std::endl;
        } else if (errno == EACCES && port_ < 1024) {
            std::cerr << "HINT: Ports below 1024 require root/admin privileges." << std::endl;
        }
        return false;
    }

    std::cout << "[DEBUG] UDP Socket bound to port " << port_ << std::endl;

    /*
     * NOTE: No listen() call for UDP!
     * 
     * UDP is connectionless, so there's no concept of "listening" for
     * connections. We just start receiving datagrams immediately.
     */

    return true;
}

/*
 * ============================================================================
 * start() - Main server loop for UDP
 * ============================================================================
 * 
 * Much simpler than TCP because:
 * - No accept() - we just receive directly
 * - No threads needed for basic operation (could add for high performance)
 * - Each recvfrom() gives us the sender's address
 */
void UdpServer::start() {
    if (!setupSocket()) {
        std::cerr << "ERROR: Failed to set up UDP socket" << std::endl;
        return;
    }

    running_ = true;
    std::cout << "UDP Echo server listening on :" << port_ << std::endl;
    std::cout << "Press Ctrl+C to stop the server" << std::endl;
    std::cout << "Test with: nc -u localhost " << port_ << std::endl;
    std::cout << std::endl;

    char buffer[BUFFER_SIZE];

    while (running_) {
        /*
         * recvfrom() - Receive a datagram and get sender's address
         * 
         * recvfrom(socket, buffer, length, flags, src_addr, addrlen)
         * 
         * Unlike TCP recv(), recvfrom() also fills in the sender's address.
         * This is essential because UDP is connectionless - we need to know
         * where to send our reply.
         * 
         * Each call returns exactly ONE datagram (message boundaries preserved).
         * If the datagram is larger than our buffer, excess data is discarded!
         */
        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);

        ssize_t bytes_received = ::recvfrom(
            socket_fd_,
            buffer,
            BUFFER_SIZE - 1,
            0,
            reinterpret_cast<sockaddr*>(&client_addr),
            &client_len
        );

        if (bytes_received < 0) {
            if (errno == EINTR) {
                continue;  // Interrupted by signal
            }
            if (!running_) {
                break;  // Server was stopped
            }
            std::cerr << "ERROR: recvfrom() failed: " << strerror(errno) << std::endl;
            continue;
        }

        std::string client_str = addrToString(client_addr);
        std::cout << "Received " << bytes_received << " bytes from: " 
                  << client_str << std::endl;

        /*
         * sendto() - Send a datagram to a specific address
         * 
         * sendto(socket, buffer, length, flags, dest_addr, addrlen)
         * 
         * We use the client_addr we got from recvfrom() to send back.
         * 
         * Unlike TCP, there's no "connection" - each sendto() is independent.
         * We could send to a different address with each call if we wanted.
         */
        ssize_t bytes_sent = ::sendto(
            socket_fd_,
            buffer,
            static_cast<size_t>(bytes_received),
            0,
            reinterpret_cast<sockaddr*>(&client_addr),
            client_len
        );

        if (bytes_sent < 0) {
            std::cerr << "ERROR: sendto() failed for " << client_str 
                      << ": " << strerror(errno) << std::endl;
            continue;
        }

        if (bytes_sent != bytes_received) {
            std::cerr << "WARNING: Partial send to " << client_str 
                      << " (sent " << bytes_sent << "/" << bytes_received << " bytes)"
                      << std::endl;
        }
    }

    std::cout << "UDP Server stopped" << std::endl;
}

/*
 * stop() - Signal the server to stop
 */
void UdpServer::stop() {
    running_ = false;
    
    // For UDP, we can just close the socket to unblock recvfrom()
    // Or we could send a datagram to ourselves to wake up the recv
    if (socket_fd_ >= 0) {
        ::shutdown(socket_fd_, SHUT_RDWR);
    }
}

} // namespace echo