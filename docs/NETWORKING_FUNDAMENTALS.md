# Networking Fundamentals - Learning Guide

This document explains the core networking concepts used in this echo server project.

---

## Table of Contents
1. [What is the Echo Protocol?](#what-is-the-echo-protocol)
2. [Sockets - The Network Endpoint](#sockets---the-network-endpoint)
3. [TCP vs UDP - When to Use Which](#tcp-vs-udp---when-to-use-which)
4. [TCP Packet Reordering - Deep Dive](#tcp-packet-reordering---deep-dive)
5. [Disadvantages of Each Protocol](#disadvantages-of-each-protocol)
6. [The TCP Server Lifecycle](#the-tcp-server-lifecycle)
7. [Network Byte Order](#network-byte-order)

---

## What is the Echo Protocol?

The Echo Protocol (RFC 862) is the simplest network protocol - the server echoes back any data it receives.

```
┌─────────────┐                    ┌─────────────┐
│   CLIENT    │  ─── "Hello" ───>  │   SERVER    │
│  (netcat)   │  <── "Hello" ───   │  (ccecho)   │
└─────────────┘                    └─────────────┘
```

**Why learn with Echo?**
- Simple enough to understand completely
- Covers all fundamental socket operations
- Used for network debugging and testing

---

## Sockets - The Network Endpoint

A socket is like a phone - it's your endpoint for network communication. The OS gives you a "file descriptor" (just an integer) to refer to it.

```cpp
int socket_fd = socket(AF_INET, SOCK_STREAM, 0);  // Create a "phone"
```

**Parameters:**
- `AF_INET` - Address family (IPv4)
- `SOCK_STREAM` - Socket type (TCP) or `SOCK_DGRAM` (UDP)
- `0` - Protocol (let OS choose)

---

## TCP vs UDP - When to Use Which

### The Key Differences

```
TCP (Transmission Control Protocol)     UDP (User Datagram Protocol)
─────────────────────────────────────   ─────────────────────────────────
📞 Like a phone call                    📬 Like sending postcards
   - Establish connection first            - Just send, no setup
   - Know if message delivered             - No delivery confirmation
   - Messages arrive in order              - May arrive out of order
```

### When to Use TCP

**Use TCP when you need reliability:**

| Use Case | Why TCP |
|----------|---------|
| **Web browsing (HTTP/HTTPS)** | Every byte of HTML/CSS/JS must arrive correctly |
| **File transfers (FTP, SCP)** | Missing bytes = corrupted file |
| **Email (SMTP, IMAP)** | Can't lose parts of an email |
| **Database connections** | Transactions must be complete |
| **SSH/Remote shells** | Commands must execute in order |

**TCP guarantees:**
- ✅ Data arrives
- ✅ Data arrives in order
- ✅ Data arrives without duplication
- ❌ But... more latency, more overhead

### When to Use UDP

**Use UDP when speed matters more than reliability:**

| Use Case | Why UDP |
|----------|---------|
| **Video streaming** | A dropped frame is better than pausing |
| **Online gaming** | Old position data is useless - need latest NOW |
| **VoIP/Voice calls** | Slight audio glitch better than delay |
| **DNS queries** | Simple request/response, can retry if lost |
| **IoT sensors** | Frequent updates, missing one doesn't matter |

**UDP provides:**
- ✅ Low latency (no handshake)
- ✅ Low overhead (smaller headers)
- ✅ Broadcast/multicast support
- ❌ But... packets may be lost, duplicated, or reordered

### Visual Comparison

```
TCP Connection:                       UDP "Connection":
                                      
Client         Server                 Client         Server
  │               │                     │               │
  │──── SYN ─────>│ }                   │               │
  │<── SYN-ACK ───│ } 3-way handshake   │── data ──────>│  Just send!
  │──── ACK ─────>│ }                   │<─ data ───────│  Just send back!
  │               │                     │               │
  │── "Hello" ───>│                     
  │<─── ACK ──────│  Every packet       No ACKs, no guarantees,
  │<── "Hello" ───│  acknowledged       but FAST!
  │──── ACK ─────>│                     
```

---

## TCP Packet Reordering - Deep Dive

A common question: "If packet 1 is dropped and packets 2,3,4 arrive, where do they wait?"

### The Architecture

```
┌───────────────────────────────────────────────────────────────────┐
│                       YOUR APPLICATION                            │
│                       recv(socket, buffer)                        │
│                              ↑                                    │
│                              │ Only ordered, complete data        │
├──────────────────────────────┼────────────────────────────────────┤
│                        KERNEL SPACE                               │
│  ┌────────────────────────────────────────────────────────────┐   │
│  │             TCP RECEIVE BUFFER (per socket)                │   │
│  │  ┌──────────────────────┬──────────────────────────────┐   │   │
│  │  │ IN-ORDER QUEUE       │ OUT-OF-ORDER QUEUE           │   │   │
│  │  │ (ready for app)      │ (waiting for missing pkts)   │   │   │
│  │  │                      │                              │   │   │
│  │  │ [empty - waiting     │ [Pkt2][Pkt3][Pkt4]           │   │   │
│  │  │  for Pkt1]           │  ↑                           │   │   │
│  │  │                      │  Stored until Pkt1 comes     │   │   │
│  │  └──────────────────────┴──────────────────────────────┘   │   │
│  │                          ↑                                 │   │
│  │               TCP Protocol Handler                         │   │
│  │          (reordering, ACKs, retransmit requests)           │   │
│  └────────────────────────────────────────────────────────────┘   │
│                              ↑                                    │
│                          IP Layer                                 │
│                              ↑                                    │
├──────────────────────────────┼────────────────────────────────────┤
│                        NIC HARDWARE                               │
│                   [Ring Buffer / DMA Queue]                       │
│                   Packets arrive here first                       │
└───────────────────────────────────────────────────────────────────┘
```

### Step-by-Step: What Happens

#### 1. Initial State
```
Sender sends: [Pkt1 seq=0] [Pkt2 seq=100] [Pkt3 seq=200] [Pkt4 seq=300]
                  ↓              ↓              ↓              ↓
Network:         LOST        arrives        arrives        arrives
```

#### 2. Packets 2,3,4 Arrive at NIC
```
NIC Ring Buffer: [Pkt2] [Pkt3] [Pkt4]
                    ↓
              Interrupt → Kernel wakes up
```

#### 3. Kernel TCP Stack Processes Each Packet
```cpp
// Pseudo-code of what kernel does:
for each packet from NIC:
    if (packet.seq == expected_seq) {
        // In order! Append to in-order queue
        in_order_queue.append(packet.data)
        expected_seq += packet.len
        // Also check if any out-of-order packets are now in order
        while (out_of_order.has(expected_seq)) {
            in_order_queue.append(out_of_order.remove(expected_seq))
            expected_seq += ...
        }
    } else if (packet.seq > expected_seq) {
        // Out of order! Store in out-of-order queue
        out_of_order_queue.insert(packet)  // ← Pkt2,3,4 go HERE
        // Send duplicate ACK to trigger fast retransmit
        send_ack(expected_seq)  // "I still need seq 0!"
    }
```

#### 4. Packets 2,3,4 Go to Out-of-Order Queue
```
TCP Receive Buffer State:
┌────────────────────┬────────────────────────────────┐
│ In-Order Queue     │ Out-of-Order Queue             │
│ (empty)            │ Pkt2(seq=100), Pkt3(200),      │
│ expected_seq = 0   │ Pkt4(300)                      │
└────────────────────┴────────────────────────────────┘

Your recv() call: BLOCKED (nothing in in-order queue)
```

#### 5. Kernel Sends Duplicate ACKs
```
Receiver → Sender: ACK seq=0  (I need byte 0!)
Receiver → Sender: ACK seq=0  (Still need byte 0!)
Receiver → Sender: ACK seq=0  (STILL need byte 0!)

After 3 duplicate ACKs, sender triggers FAST RETRANSMIT
```

#### 6. Packet 1 Retransmitted and Arrives
```
NIC receives: [Pkt1 seq=0]
                 ↓
Kernel processes:
  - seq 0 == expected_seq 0 ✓
  - Append Pkt1 to in-order queue
  - expected_seq = 100
  - Check out-of-order queue: has seq 100? YES!
    - Move Pkt2 to in-order queue
    - expected_seq = 200
  - Check: has seq 200? YES!
    - Move Pkt3 to in-order queue
    - expected_seq = 300
  - Check: has seq 300? YES!
    - Move Pkt4 to in-order queue
```

#### 7. Final State - Data Ready for Application
```
TCP Receive Buffer:
┌─────────────────────────────────┬────────────────────┐
│ In-Order Queue                  │ Out-of-Order Queue │
│ [Pkt1][Pkt2][Pkt3][Pkt4]        │ (empty)            │
│ Ready for recv()!               │                    │
└─────────────────────────────────┴────────────────────┘

Your recv() call: RETURNS with data in correct order!
```

### Key Points

1. **Where do packets 2,3,4 wait?**
   - In the **kernel's TCP out-of-order queue** (per-socket buffer in RAM)
   - NOT at the NIC (NIC just passes to kernel immediately)

2. **How does kernel know Pkt1 is missing?**
   - Each TCP packet has a **sequence number**
   - Kernel tracks `expected_seq` - the next byte it needs
   - Gap in sequence = missing packet

3. **How are they reordered?**
   - Out-of-order queue is indexed by sequence number
   - When missing packet arrives, kernel scans queue to move newly-in-order packets

4. **Buffer size limit?**
   - `sysctl net.ipv4.tcp_rmem` (Linux) controls buffer size
   - If out-of-order queue fills up → packets dropped → more retransmits
   - This is why TCP "window size" exists (flow control)

### Debugging Commands

```bash
# Watch TCP socket buffers on Linux:
ss -ti  # Shows per-socket stats including reordering

# Or netstat:
netstat -s | grep -i reorder

# On macOS:
netstat -s -p tcp | grep -i reorder
```

This reordering is entirely **invisible to your application** - `recv()` only ever sees correctly ordered data!

---

## Disadvantages of Each Protocol

### TCP Echo Server Disadvantages

#### 1. Resource Heavy - Thread Per Client
```cpp
// Our implementation spawns a thread for each client
client_threads.emplace_back(&TcpServer::handleClient, this, client_fd, client_addr);
```
**Problem:** 1000 clients = 1000 threads = high memory usage, context switching overhead

**Better alternatives:**
- Thread pool (fixed number of threads)
- Event-driven I/O (epoll/kqueue) - single thread handles thousands

#### 2. Connection Setup Overhead
```
Every client must complete 3-way handshake:
  Client → SYN → Server
  Client ← SYN-ACK ← Server  
  Client → ACK → Server
  
Only THEN can we echo data
```
**Problem:** For a simple "echo one message and disconnect" - this is wasteful.

#### 3. Head-of-Line Blocking
```
If packet 1 is lost, packets 2, 3, 4 must wait for retransmit
Even though they arrived fine!
```
**Problem:** One lost packet delays everything behind it.

#### 4. Socket Exhaustion
**Problem:** OS limits (default ~1024-65535 FDs). Many short connections = TIME_WAIT buildup.

#### 5. Slow Start & Congestion Control
TCP starts slow and ramps up speed. For short echo messages, you never reach full speed.

---

### UDP Echo Server Disadvantages

#### 1. No Delivery Guarantee
```cpp
sendto(socket_fd, buffer, bytes, 0, &client_addr, len);
// Did it arrive? 🤷 We have no idea
```
**Problem:** Client sends "Hello", packet lost, server never knows, client waits forever.

#### 2. No Ordering
```
Client sends: "Hello" then "World"
Server might receive: "World" then "Hello"
```
**Problem:** For protocols needing sequence - chaos.

#### 3. Datagram Size Limits
**Problem:** UDP max payload is ~65507 bytes (practical: ~1400 for MTU safety). Large messages must be fragmented manually.

#### 4. No Flow Control
**Problem:** Fast sender can overwhelm slow receiver. UDP doesn't slow down sender - packets just get dropped.

#### 5. Amplification Attack Vulnerability
```
Attacker spoofs source IP → sends to our UDP echo server
Our server echoes to victim's IP (the spoofed address)
```
**Problem:** Echo server could be used in DDoS attacks. TCP's handshake prevents this.

#### 6. NAT Traversal Issues
UDP "connections" are stateless. NAT routers may drop return packets if mapping times out.

### Summary Table

| Issue | TCP Echo | UDP Echo |
|-------|----------|----------|
| Memory per client | High (thread + socket) | Low (1 socket total) |
| Connection overhead | 3-way handshake | None |
| Packet loss handling | Automatic retransmit | Lost forever |
| Message ordering | Guaranteed | Not guaranteed |
| Max clients | Limited by threads/FDs | Unlimited* |
| DDoS amplification risk | Low | **High** |
| Latency | Higher | Lower |

---

## The TCP Server Lifecycle

```
socket() → bind() → listen() → accept() → recv/send → close()
   │          │         │          │
Create    Assign     Enable    Block until
socket    address    incoming  client connects
          to socket  connections
```

### Detailed Steps

```cpp
// 1. Create socket
int server_fd = socket(AF_INET, SOCK_STREAM, 0);

// 2. Bind to address
sockaddr_in addr;
addr.sin_family = AF_INET;
addr.sin_port = htons(7777);
addr.sin_addr.s_addr = INADDR_ANY;
bind(server_fd, (sockaddr*)&addr, sizeof(addr));

// 3. Listen for connections
listen(server_fd, 10);  // backlog of 10

// 4. Accept connections (blocks until client connects)
sockaddr_in client_addr;
socklen_t client_len = sizeof(client_addr);
int client_fd = accept(server_fd, (sockaddr*)&client_addr, &client_len);

// 5. Communicate
char buffer[1024];
ssize_t n = recv(client_fd, buffer, sizeof(buffer), 0);
send(client_fd, buffer, n, 0);

// 6. Cleanup
close(client_fd);
close(server_fd);
```

---

## Network Byte Order

Networks use **big-endian** byte order. Your CPU might use little-endian.

```cpp
uint16_t port = 7777;           // Host byte order
uint16_t net_port = htons(port); // Network byte order

// htons = Host TO Network Short (16-bit)
// htonl = Host TO Network Long (32-bit)
// ntohs = Network TO Host Short
// ntohl = Network TO Host Long
```

**Why does this matter?**
```
Host (little-endian):  0x6119  (7777 in hex, stored as 19 61)
Network (big-endian):  0x1961  (stored as 19 61, but read as 6425!)

Without conversion, port 7777 becomes 6425!
```

---

## Further Reading

- [RFC 862 - Echo Protocol](https://www.rfc-editor.org/rfc/rfc862)
- [Beej's Guide to Network Programming](https://beej.us/guide/bgnet/)
- [TCP/IP Illustrated, Volume 1](https://www.amazon.com/TCP-Illustrated-Protocols-Addison-Wesley-Professional/dp/0321336313)

