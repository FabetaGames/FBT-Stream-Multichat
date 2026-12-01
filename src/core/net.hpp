#pragma once

#include <cstdint>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef FD_SETSIZE
#define FD_SETSIZE 128
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#endif

namespace uc::net {

#ifdef _WIN32
using socket_t = SOCKET;
constexpr socket_t invalid_socket = INVALID_SOCKET;
#else
using socket_t = int;
constexpr socket_t invalid_socket = -1;
#endif

bool startup();
void cleanup();

void close_socket(socket_t s);
bool set_nonblocking(socket_t s, bool nonblocking);
bool would_block();
int last_error();

/* Listens on 127.0.0.1 only. Returns invalid_socket on failure. */
socket_t listen_loopback(uint16_t port);

/* Blocking connect with a timeout. Returns invalid_socket on failure. */
socket_t connect_tcp(const std::string &host, uint16_t port, int timeout_ms);

/* Sends everything (blocking socket). */
bool send_all(socket_t s, const char *data, size_t len);

/* Waits until readable. Returns 1 readable, 0 timeout, -1 error. */
int wait_readable(socket_t s, int timeout_ms);

} // namespace uc::net
