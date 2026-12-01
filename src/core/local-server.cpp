#include "core/local-server.hpp"
#include "core/log.hpp"
#include "core/sha1.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace uc {

namespace {

constexpr size_t kMaxClients = 48;
constexpr size_t kMaxRequest = 16 * 1024;
constexpr size_t kMaxMessage = 1024 * 1024;
constexpr size_t kMaxOutbuf = 8 * 1024 * 1024;
constexpr const char *kWsGuid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

std::string lower(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
	return s;
}

std::string trim(const std::string &s)
{
	size_t a = s.find_first_not_of(" \t\r\n");
	size_t b = s.find_last_not_of(" \t\r\n");
	return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::string url_decode(const std::string &s)
{
	std::string out;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) &&
		    isxdigit((unsigned char)s[i + 2])) {
			out.push_back((char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16));
			i += 2;
		} else {
			out.push_back(s[i]);
		}
	}
	return out;
}

const char *mime_for(const std::string &path)
{
	auto ends = [&](const char *ext) {
		size_t n = strlen(ext);
		return path.size() >= n && lower(path.substr(path.size() - n)) == ext;
	};
	if (ends(".html"))
		return "text/html; charset=utf-8";
	if (ends(".js"))
		return "text/javascript; charset=utf-8";
	if (ends(".css"))
		return "text/css; charset=utf-8";
	if (ends(".json"))
		return "application/json; charset=utf-8";
	if (ends(".svg"))
		return "image/svg+xml";
	if (ends(".png"))
		return "image/png";
	if (ends(".woff2"))
		return "font/woff2";
	return "application/octet-stream";
}

std::string simple_response(int code, const char *status, const std::string &body)
{
	std::ostringstream os;
	os << "HTTP/1.1 " << code << " " << status << "\r\n"
	   << "Content-Type: text/plain; charset=utf-8\r\n"
	   << "Content-Length: " << body.size() << "\r\n"
	   << "Connection: close\r\n\r\n"
	   << body;
	return os.str();
}

} // namespace

LocalServer::~LocalServer()
{
	stop();
}

bool LocalServer::start(uint16_t port, const std::string &web_root)
{
	stop();
	web_root_ = web_root;
	listener_ = net::listen_loopback(port);
	if (listener_ == net::invalid_socket)
		return false;
	port_ = port;
	running_ = true;
	thread_ = std::thread(&LocalServer::run, this);
	uc::log(LogLevel::Info, "local server listening on http://127.0.0.1:%u", (unsigned)port);
	return true;
}

void LocalServer::stop()
{
	if (!running_.exchange(false)) {
		if (thread_.joinable())
			thread_.join();
		return;
	}
	if (thread_.joinable())
		thread_.join();
	for (auto &kv : clients_)
		net::close_socket(kv.second.sock);
	clients_.clear();
	net::close_socket(listener_);
	listener_ = net::invalid_socket;
	std::lock_guard<std::mutex> lock(outbox_mutex_);
	outbox_.clear();
}

void LocalServer::send(ClientId id, const std::string &text)
{
	if (id == 0)
		return;
	std::lock_guard<std::mutex> lock(outbox_mutex_);
	outbox_.emplace_back(id, text);
}

void LocalServer::broadcast(const std::string &text)
{
	std::lock_guard<std::mutex> lock(outbox_mutex_);
	outbox_.emplace_back(0, text);
}

std::string LocalServer::make_frame(uint8_t opcode, const std::string &payload)
{
	std::string f;
	f.push_back((char)(0x80 | opcode));
	size_t n = payload.size();
	if (n < 126) {
		f.push_back((char)n);
	} else if (n <= 0xFFFF) {
		f.push_back((char)126);
		f.push_back((char)((n >> 8) & 0xFF));
		f.push_back((char)(n & 0xFF));
	} else {
		f.push_back((char)127);
		for (int i = 7; i >= 0; i--)
			f.push_back((char)(((uint64_t)n >> (i * 8)) & 0xFF));
	}
	f += payload;
	return f;
}

void LocalServer::drain_outbox()
{
	std::vector<std::pair<ClientId, std::string>> items;
	{
		std::lock_guard<std::mutex> lock(outbox_mutex_);
		items.swap(outbox_);
	}
	for (auto &item : items) {
		std::string frame = make_frame(0x1, item.second);
		if (item.first == 0) {
			for (auto &kv : clients_)
				if (kv.second.websocket && !kv.second.close_after_write)
					kv.second.out += frame;
		} else {
			auto it = clients_.find(item.first);
			if (it != clients_.end() && it->second.websocket)
				it->second.out += frame;
		}
	}
}

void LocalServer::run()
{
	char buf[16384];
	while (running_) {
		drain_outbox();

		fd_set rset, wset;
		FD_ZERO(&rset);
		FD_ZERO(&wset);
		FD_SET(listener_, &rset);
		net::socket_t maxfd = listener_;
		for (auto &kv : clients_) {
			FD_SET(kv.second.sock, &rset);
			if (!kv.second.out.empty())
				FD_SET(kv.second.sock, &wset);
			maxfd = std::max(maxfd, kv.second.sock);
		}

		/* Short timeout so queued broadcasts go out promptly without a wake-up pipe. */
		timeval tv{0, 25000};
		int rc = ::select((int)maxfd + 1, &rset, &wset, nullptr, &tv);
		if (rc < 0)
			continue;

		if (FD_ISSET(listener_, &rset)) {
			for (;;) {
				net::socket_t s = ::accept(listener_, nullptr, nullptr);
				if (s == net::invalid_socket)
					break;
				if (clients_.size() >= kMaxClients) {
					net::close_socket(s);
					continue;
				}
				net::set_nonblocking(s, true);
				Client c;
				c.sock = s;
				clients_.emplace(next_id_++, std::move(c));
			}
		}

		std::vector<ClientId> dead;
		for (auto &kv : clients_) {
			Client &c = kv.second;
			bool alive = true;

			if (FD_ISSET(c.sock, &rset)) {
				int n = (int)::recv(c.sock, buf, (int)sizeof(buf), 0);
				if (n > 0) {
					c.in.append(buf, (size_t)n);
					handle_readable(kv.first, c);
				} else if (n == 0 || !net::would_block()) {
					alive = false;
				}
			}

			if (alive && !c.out.empty() && FD_ISSET(c.sock, &wset)) {
				int n = (int)::send(c.sock, c.out.data(), (int)c.out.size(), 0);
				if (n > 0)
					c.out.erase(0, (size_t)n);
				else if (!net::would_block())
					alive = false;
			}

			if (c.out.size() > kMaxOutbuf)
				alive = false; /* consumer too slow */
			if (c.close_after_write && c.out.empty())
				alive = false;
			if (!alive)
				dead.push_back(kv.first);
		}

		for (ClientId id : dead) {
			auto it = clients_.find(id);
			bool was_ws = it->second.websocket;
			net::close_socket(it->second.sock);
			clients_.erase(it);
			if (was_ws && on_close_)
				on_close_(id);
		}
	}
}

void LocalServer::handle_readable(ClientId id, Client &c)
{
	if (c.close_after_write)
		return;
	if (!c.websocket) {
		if (!handle_http(id, c))
			return;
	}
	if (c.websocket)
		handle_ws_frames(id, c);
}

bool LocalServer::handle_http(ClientId id, Client &c)
{
	size_t end = c.in.find("\r\n\r\n");
	if (end == std::string::npos) {
		if (c.in.size() > kMaxRequest) {
			c.out += simple_response(431, "Request Header Fields Too Large", "");
			c.close_after_write = true;
		}
		return false;
	}

	std::string head = c.in.substr(0, end);
	c.in.erase(0, end + 4);

	std::istringstream is(head);
	std::string request_line;
	std::getline(is, request_line);
	std::istringstream rl(trim(request_line));
	std::string method, target, version;
	rl >> method >> target >> version;

	std::map<std::string, std::string> headers;
	std::string line;
	while (std::getline(is, line)) {
		size_t colon = line.find(':');
		if (colon == std::string::npos)
			continue;
		headers[lower(trim(line.substr(0, colon)))] = trim(line.substr(colon + 1));
	}

	std::string path = target.substr(0, target.find('?'));
	path = url_decode(path);

	if (method != "GET") {
		c.out += simple_response(405, "Method Not Allowed", "");
		c.close_after_write = true;
		return false;
	}

	if (path == "/ws") {
		auto key = headers.find("sec-websocket-key");
		if (lower(headers["upgrade"]) != "websocket" || key == headers.end()) {
			c.out += simple_response(400, "Bad Request", "WebSocket upgrade required");
			c.close_after_write = true;
			return false;
		}
		auto digest = sha1(key->second + kWsGuid);
		std::string accept = base64_encode(digest.data(), digest.size());
		c.out += "HTTP/1.1 101 Switching Protocols\r\n"
			 "Upgrade: websocket\r\n"
			 "Connection: Upgrade\r\n"
			 "Sec-WebSocket-Accept: " +
			 accept + "\r\n\r\n";
		c.websocket = true;
		if (on_open_)
			on_open_(id);
		return true;
	}

	serve_file(c, path);
	c.close_after_write = true;
	return false;
}

void LocalServer::serve_file(Client &c, const std::string &raw_path)
{
	std::string path = raw_path == "/" ? "/dock.html" : raw_path;
	if (path.find("..") != std::string::npos || path.find('\\') != std::string::npos ||
	    path.find(':') != std::string::npos) {
		c.out += simple_response(403, "Forbidden", "");
		return;
	}

	std::ifstream f(web_root_ + path, std::ios::binary);
	if (!f) {
		c.out += simple_response(404, "Not Found", "not found");
		return;
	}
	std::ostringstream body;
	body << f.rdbuf();
	std::string data = body.str();

	std::ostringstream os;
	os << "HTTP/1.1 200 OK\r\n"
	   << "Content-Type: " << mime_for(path) << "\r\n"
	   << "Content-Length: " << data.size() << "\r\n"
	   << "Cache-Control: no-store\r\n"
	   << "Access-Control-Allow-Origin: *\r\n"
	   << "Connection: close\r\n\r\n";
	c.out += os.str();
	c.out += data;
}

bool LocalServer::handle_ws_frames(ClientId id, Client &c)
{
	for (;;) {
		if (c.in.size() < 2)
			return true;
		const auto *p = (const uint8_t *)c.in.data();
		bool fin = (p[0] & 0x80) != 0;
		uint8_t opcode = p[0] & 0x0F;
		bool masked = (p[1] & 0x80) != 0;
		uint64_t len = p[1] & 0x7F;
		size_t pos = 2;
		if (len == 126) {
			if (c.in.size() < 4)
				return true;
			len = (uint64_t)p[2] << 8 | p[3];
			pos = 4;
		} else if (len == 127) {
			if (c.in.size() < 10)
				return true;
			len = 0;
			for (int i = 0; i < 8; i++)
				len = (len << 8) | p[2 + i];
			pos = 10;
		}
		if (len > kMaxMessage || !masked) {
			/* Clients must mask; oversized frames are refused. */
			c.out += make_frame(0x8, "");
			c.close_after_write = true;
			return false;
		}
		if (c.in.size() < pos + 4 + len)
			return true;

		uint8_t mask[4];
		memcpy(mask, p + pos, 4);
		pos += 4;
		std::string payload = c.in.substr(pos, (size_t)len);
		for (size_t i = 0; i < payload.size(); i++)
			payload[i] = (char)(payload[i] ^ mask[i % 4]);
		c.in.erase(0, pos + (size_t)len);

		switch (opcode) {
		case 0x0: /* continuation */
			c.fragments += payload;
			if (c.fragments.size() > kMaxMessage) {
				c.close_after_write = true;
				return false;
			}
			if (fin) {
				if (c.fragment_opcode == 0x1 && on_message_)
					on_message_(id, c.fragments);
				c.fragments.clear();
			}
			break;
		case 0x1: /* text */
		case 0x2: /* binary (ignored) */
			if (fin) {
				if (opcode == 0x1 && on_message_)
					on_message_(id, payload);
			} else {
				c.fragment_opcode = opcode;
				c.fragments = payload;
			}
			break;
		case 0x8: /* close */
			c.out += make_frame(0x8, payload.substr(0, 2));
			c.close_after_write = true;
			return false;
		case 0x9: /* ping */
			c.out += make_frame(0xA, payload);
			break;
		default:
			break;
		}
	}
}

} // namespace uc
