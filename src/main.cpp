/*
 * ============================================================================
 * ECHO SERVER - MAIN ENTRY POINT
 * ============================================================================
 * 
 * This is the entry point for our RFC 862 Echo Server.
 * 
 * USAGE:
 *   ccecho              # Start TCP server on default port (7777)
 *   ccecho -p 8080      # Start TCP server on port 8080
 *   ccecho -udp         # Start UDP server on default port
 *   ccecho -udp -p 9999 # Start UDP server on port 9999
 *   ccecho -h           # Show help
 * 
 * SIGNAL HANDLING:
 *   The server handles SIGINT (Ctrl+C) and SIGTERM for graceful shutdown.
 *   This ensures all connections are properly closed.
 * 
 * ============================================================================
 */

#include "echo_server.hpp"
#include <iostream>
#include <string>
#include <csignal>    // signal handling
#include <cstdlib>    // exit codes, atoi
#include <cstring>    // strcmp

/*
 * ============================================================================
 * GLOBAL STATE FOR SIGNAL HANDLING
 * ============================================================================
 * 
 * Signal handlers can't easily access local variables, so we use globals.
 * In production, you might use sigaction() with signal-safe flag setting.
 * 
 * Note: We use pointers so we can set them after constructing the servers.
 */
static echo::TcpServer* g_tcp_server = nullptr;
static echo::UdpServer* g_udp_server = nullptr;

/*
 * Signal handler for SIGINT (Ctrl+C) and SIGTERM
 * 
 * IMPORTANT: Signal handlers should only call async-signal-safe functions.
 * Setting a flag and calling a simple function is generally safe.
 */
void signalHandler(int signum) {
    std::cout << "\n[SIGNAL] Received signal " << signum << ", shutting down..." << std::endl;
    
    if (g_tcp_server) {
        g_tcp_server->stop();
    }
    if (g_udp_server) {
        g_udp_server->stop();
    }
}

/*
 * Print usage information
 */
void printUsage(const char* program_name) {
    std::cout << "RFC 862 Echo Server\n"
              << "\n"
              << "USAGE:\n"
              << "  " << program_name << " [OPTIONS]\n"
              << "\n"
              << "OPTIONS:\n"
              << "  -h, --help     Show this help message\n"
              << "  -p, --port N   Port number to listen on (default: " 
              << echo::DEFAULT_PORT << ")\n"
              << "  -udp           Use UDP instead of TCP\n"
              << "  -tcp           Use TCP (default)\n"
              << "\n"
              << "EXAMPLES:\n"
              << "  " << program_name << "                    # TCP on port " 
              << echo::DEFAULT_PORT << "\n"
              << "  " << program_name << " -p 8080            # TCP on port 8080\n"
              << "  " << program_name << " -udp               # UDP on port " 
              << echo::DEFAULT_PORT << "\n"
              << "  " << program_name << " -udp -p 9999       # UDP on port 9999\n"
              << "\n"
              << "TESTING:\n"
              << "  TCP: nc localhost <port>\n"
              << "  UDP: nc -u localhost <port>\n"
              << "\n"
              << "ABOUT:\n"
              << "  The Echo Protocol (RFC 862) echoes back any data received.\n"
              << "  It's useful for network debugging and learning socket programming.\n"
              << std::endl;
}

/*
 * Parse command line arguments
 * 
 * Returns true if parsing succeeded, false if we should exit (help or error).
 */
struct Config {
    uint16_t port = echo::DEFAULT_PORT;
    bool use_udp = false;
};

bool parseArgs(int argc, char* argv[], Config& config) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        
        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return false;
        }
        else if (arg == "-udp") {
            config.use_udp = true;
        }
        else if (arg == "-tcp") {
            config.use_udp = false;
        }
        else if (arg == "-p" || arg == "--port") {
            if (i + 1 >= argc) {
                std::cerr << "ERROR: -p requires a port number" << std::endl;
                return false;
            }
            ++i;
            int port = std::atoi(argv[i]);
            if (port <= 0 || port > 65535) {
                std::cerr << "ERROR: Invalid port number: " << argv[i] << std::endl;
                std::cerr << "       Port must be between 1 and 65535" << std::endl;
                return false;
            }
            config.port = static_cast<uint16_t>(port);
        }
        else {
            std::cerr << "ERROR: Unknown option: " << arg << std::endl;
            std::cerr << "Use -h for help" << std::endl;
            return false;
        }
    }
    return true;
}

/*
 * ============================================================================
 * MAIN FUNCTION
 * ============================================================================
 */
int main(int argc, char* argv[]) {
    /*
     * STEP 1: Parse command line arguments
     */
    Config config;
    if (!parseArgs(argc, argv, config)) {
        return 1;
    }

    /*
     * STEP 2: Set up signal handlers
     * 
     * signal(signum, handler) installs a signal handler.
     * 
     * SIGINT  (2)  - Interrupt from keyboard (Ctrl+C)
     * SIGTERM (15) - Termination signal (kill command)
     * 
     * When these signals are received, our handler is called.
     */
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    std::cout << "============================================" << std::endl;
    std::cout << "  RFC 862 Echo Server" << std::endl;
    std::cout << "  Protocol: " << (config.use_udp ? "UDP" : "TCP") << std::endl;
    std::cout << "  Port: " << config.port << std::endl;
    std::cout << "============================================" << std::endl;
    std::cout << std::endl;

    /*
     * STEP 3: Create and start the appropriate server
     */
    if (config.use_udp) {
        echo::UdpServer server(config.port);
        g_udp_server = &server;
        server.start();
        g_udp_server = nullptr;
    } else {
        echo::TcpServer server(config.port);
        g_tcp_server = &server;
        server.start();
        g_tcp_server = nullptr;
    }

    std::cout << "Server shutdown complete" << std::endl;
    return 0;
}