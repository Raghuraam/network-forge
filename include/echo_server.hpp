#ifndef ECHO_SERVER_HPP
#define ECHO_SERVER_HPP

/*
 * ============================================================================
 * NETWORKING FUNDAMENTALS - Quick Reference
 * ============================================================================
 * 
 * SOCKET: A socket is an endpoint for communication. Think of it like a 
 *         telephone - you need one on each end to have a conversation.
 * 
 * TCP (Transmission Control Protocol):
 *   - Connection-oriented (like a phone call - establish connection first)
 *   - Reliable delivery (guarantees data arrives in order, retransmits if lost)
 *   - Stream-based (continuous flow of bytes)
 *   - Used when data integrity is critical (web, email, file transfer)
 * 
 * UDP (User Datagram Protocol):
 *   - Connectionless (like sending postcards - no prior setup needed)
 *   - Unreliable (packets may be lost, duplicated, or arrive out of order)
 *   - Datagram-based (discrete messages)
 *   - Used when speed matters more than reliability (games, video streaming)
 * 
 * PORT: A 16-bit number (0-65535) that identifies a specific process/service.
 *       Port 7 is the standard Echo Protocol port (defined in RFC 862).
 *       Ports below 1024 require root/admin privileges.
 * 
 * IP ADDRESS: Identifies a machine on the network.
 *   - IPv4: 32-bit (e.g., 192.168.1.1)
 *   - IPv6: 128-bit (e.g., ::1 for localhost)
 *   - 0.0.0.0 means "all available interfaces" (INADDR_ANY)
 * 
 * ============================================================================
 */

#include <cstdint>
#include <string>
#include <functional>
#include <atomic>

/*
 * System headers for socket programming (POSIX)
 * 
 * <sys/socket.h> - Core socket functions: socket(), bind(), listen(), accept()
 * <netinet/in.h> - Internet address structures: sockaddr_in, in_addr
 * <arpa/inet.h>  - Address conversion: inet_ntoa(), inet_pton(), htons()
 * <unistd.h>     - POSIX functions: close(), read(), write()
 */
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

namespace echo {

/*
 * Default configuration values
 * 
 * RFC 862 specifies port 7 for the Echo Protocol.
 * We use a higher port (7777) by default to avoid needing root privileges.
 */
constexpr uint16_t DEFAULT_PORT = 7777;
constexpr int BUFFER_SIZE = 1024;
constexpr int MAX_PENDING_CONNECTIONS = 10;  // backlog for listen()

/*
 * ============================================================================
 * SOCKET ADDRESS STRUCTURES
 * ============================================================================
 * 
 * struct sockaddr_in {
 *     sa_family_t    sin_family;   // Address family (AF_INET for IPv4)
 *     in_port_t      sin_port;     // Port number (in network byte order!)
 *     struct in_addr sin_addr;     // IPv4 address
 *     char           sin_zero[8];  // Padding (not used)
 * };
 * 
 * BYTE ORDER (Endianness):
 *   - Network byte order: Big-endian (most significant byte first)
 *   - Host byte order: Depends on CPU (x86/ARM are little-endian)
 *   - Use htons() (host-to-network-short) for ports
 *   - Use htonl() (host-to-network-long) for IP addresses
 * 
 * ============================================================================
 */

/**
 * @brief TCP Echo Server implementing RFC 862
 * 
 * TCP Server Flow:
 * 1. socket()  - Create a socket file descriptor
 * 2. bind()    - Associate socket with IP address and port
 * 3. listen()  - Mark socket as passive (ready to accept connections)
 * 4. accept()  - Wait for and accept incoming connections
 * 5. recv()/send() - Read and write data
 * 6. close()   - Clean up
 */
class TcpServer {
public:
    /**
     * @brief Construct a new TCP Server
     * @param port Port number to listen on (default: 7777)
     */
    explicit TcpServer(uint16_t port = DEFAULT_PORT);
    
    /**
     * @brief Destructor - ensures clean shutdown
     */
    ~TcpServer();

    // Disable copy (socket resources shouldn't be copied)
    TcpServer(const TcpServer&) = delete;
    TcpServer& operator=(const TcpServer&) = delete;

    // Enable move (transfer ownership of socket)
    TcpServer(TcpServer&& other) noexcept;
    TcpServer& operator=(TcpServer&& other) noexcept;

    /**
     * @brief Start the server and begin accepting connections
     * 
     * This function blocks and runs the main server loop.
     * It spawns a new thread for each client connection.
     */
    void start();

    /**
     * @brief Signal the server to stop accepting new connections
     */
    void stop();

private:
    /**
     * @brief Handle a single client connection (runs in its own thread)
     * @param client_fd Client socket file descriptor
     * @param client_addr Client address information
     */
    void handleClient(int client_fd, sockaddr_in client_addr);

    /**
     * @brief Create and configure the server socket
     * @return true if successful, false otherwise
     */
    bool setupSocket();

    uint16_t port_;                  // Port to listen on
    int server_fd_;                  // Server socket file descriptor
    std::atomic<bool> running_;      // Flag to control server loop
};

/**
 * @brief UDP Echo Server implementing RFC 862
 * 
 * UDP Server Flow (simpler than TCP!):
 * 1. socket()   - Create a UDP socket
 * 2. bind()     - Associate with IP and port
 * 3. recvfrom() - Receive datagram (includes sender's address)
 * 4. sendto()   - Send response back to sender
 * 5. close()    - Clean up
 * 
 * Note: No listen() or accept() - UDP is connectionless!
 */
class UdpServer {
public:
    explicit UdpServer(uint16_t port = DEFAULT_PORT);
    ~UdpServer();

    UdpServer(const UdpServer&) = delete;
    UdpServer& operator=(const UdpServer&) = delete;
    UdpServer(UdpServer&& other) noexcept;
    UdpServer& operator=(UdpServer&& other) noexcept;

    void start();
    void stop();

private:
    bool setupSocket();

    uint16_t port_;
    int socket_fd_;
    std::atomic<bool> running_;
};

/**
 * @brief RAII wrapper for socket file descriptors
 * 
 * RAII (Resource Acquisition Is Initialization):
 * - Acquire resource in constructor
 * - Release resource in destructor
 * - Ensures cleanup even if exceptions occur
 * 
 * This prevents resource leaks (forgetting to close sockets).
 */
class SocketGuard {
public:
    explicit SocketGuard(int fd) : fd_(fd) {}
    
    ~SocketGuard() {
        if (fd_ >= 0) {
            ::close(fd_);
        }
    }

    // Disable copy
    SocketGuard(const SocketGuard&) = delete;
    SocketGuard& operator=(const SocketGuard&) = delete;

    // Enable move
    SocketGuard(SocketGuard&& other) noexcept : fd_(other.fd_) {
        other.fd_ = -1;
    }

    SocketGuard& operator=(SocketGuard&& other) noexcept {
        if (this != &other) {
            if (fd_ >= 0) ::close(fd_);
            fd_ = other.fd_;
            other.fd_ = -1;
        }
        return *this;
    }

    int get() const { return fd_; }
    int release() { int fd = fd_; fd_ = -1; return fd; }

private:
    int fd_;
};

/**
 * @brief Convert sockaddr_in to human-readable string
 * @param addr The address structure
 * @return String in format "IP:PORT" (e.g., "127.0.0.1:7777")
 */
inline std::string addrToString(const sockaddr_in& addr) {
    char ip_str[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &addr.sin_addr, ip_str, INET_ADDRSTRLEN);
    return std::string(ip_str) + ":" + std::to_string(ntohs(addr.sin_port));
}

} // namespace echo

#endif // ECHO_SERVER_HPP