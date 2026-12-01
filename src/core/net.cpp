#include "core/net.hpp"
#include "core/log.hpp"

#include <cstdio>
#include <cstring>

namespace uc::net {

bool startup()
{
#ifdef _WIN32
	WSADATA data;
	return WSAStartup(MAKEWORD(2, 2), &data) == 0;
#else
	return true;
#endif
}

void cleanup()
{
#ifdef _WIN32
	WSACleanup();
#endif
}

void close_socket(socket_t s)
{
	if (s == invalid_socket)
		return;
#ifdef _WIN32
	closesocket(s);
#else
	::close(s);
#endif
}

bool set_nonblocking(socket_t s, bool nonblocking)
{
#ifdef _WIN32
	u_long mode = nonblocking ? 1 : 0;
	return ioctlsocket(s, FIONBIO, &mode) == 0;
#else
	int flags = fcntl(s, F_GETFL, 0);
	if (flags < 0)
		return false;
	flags = nonblocking ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
	return fcntl(s, F_SETFL, flags) == 0;
#endif
}

int last_error()
{
#ifdef _WIN32
	return WSAGetLastError();
#else
	return errno;
#endif
}

bool would_block()
{
#ifdef _WIN32
	int e = WSAGetLastError();
	return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
#else
	return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS;
#endif
}

socket_t listen_loopback(uint16_t port)
{
	socket_t s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (s == invalid_socket)
		return invalid_socket;

#ifdef _WIN32
	/* Refuse to share the port with another process. */
	BOOL exclusive = TRUE;
	setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&exclusive, sizeof(exclusive));
#else
	int reuse = 1;
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif

	sockaddr_in addr{};
	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

	if (::bind(s, (sockaddr *)&addr, sizeof(addr)) != 0 || ::listen(s, 16) != 0) {
		uc::log(LogLevel::Error, "could not listen on 127.0.0.1:%u (error %d)", (unsigned)port, last_error());
		close_socket(s);
		return invalid_socket;
	}
	set_nonblocking(s, true);
	return s;
}

socket_t connect_tcp(const std::string &host, uint16_t port, int timeout_ms)
{
	addrinfo hints{};
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;

	char port_str[8];
	snprintf(port_str, sizeof(port_str), "%u", (unsigned)port);

	addrinfo *res = nullptr;
	if (getaddrinfo(host.c_str(), port_str, &hints, &res) != 0 || !res)
		return invalid_socket;

	socket_t result = invalid_socket;
	for (addrinfo *ai = res; ai && result == invalid_socket; ai = ai->ai_next) {
		socket_t s = ::socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
		if (s == invalid_socket)
			continue;

		set_nonblocking(s, true);
		int rc = ::connect(s, ai->ai_addr, (int)ai->ai_addrlen);
		if (rc != 0 && !would_block()) {
			close_socket(s);
			continue;
		}
		if (rc != 0) {
			fd_set wset, eset;
			FD_ZERO(&wset);
			FD_ZERO(&eset);
			FD_SET(s, &wset);
			FD_SET(s, &eset);
			timeval tv{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
			rc = ::select((int)s + 1, nullptr, &wset, &eset, &tv);
			int so_error = 0;
			socklen_t len = sizeof(so_error);
			if (rc <= 0 || FD_ISSET(s, &eset) ||
			    getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&so_error, &len) != 0 || so_error != 0) {
				close_socket(s);
				continue;
			}
		}
		set_nonblocking(s, false);
		int nodelay = 1;
		setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&nodelay, sizeof(nodelay));
		result = s;
	}
	freeaddrinfo(res);
	return result;
}

bool send_all(socket_t s, const char *data, size_t len)
{
	while (len > 0) {
		int n = (int)::send(s, data, (int)len, 0);
		if (n <= 0)
			return false;
		data += n;
		len -= (size_t)n;
	}
	return true;
}

int wait_readable(socket_t s, int timeout_ms)
{
	fd_set rset;
	FD_ZERO(&rset);
	FD_SET(s, &rset);
	timeval tv{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
	int rc = ::select((int)s + 1, &rset, nullptr, nullptr, &tv);
	if (rc < 0)
		return -1;
	return rc > 0 ? 1 : 0;
}

} // namespace uc::net
