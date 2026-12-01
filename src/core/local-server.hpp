#pragma once

#include "core/net.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace uc {

/*
 * Tiny HTTP + WebSocket server bound to 127.0.0.1.
 *  - GET /<file>  serves static files from the web root (dock/overlay pages)
 *  - GET /ws      upgrades to WebSocket (text frames only)
 * One background thread, select()-based, no external dependencies.
 */
class LocalServer {
public:
	using ClientId = uint64_t;
	using MessageHandler = std::function<void(ClientId, const std::string &)>;
	using ClientHandler = std::function<void(ClientId)>;

	LocalServer() = default;
	~LocalServer();
	LocalServer(const LocalServer &) = delete;
	LocalServer &operator=(const LocalServer &) = delete;

	/* Handlers must be set before start(); they run on the server thread. */
	void on_message(MessageHandler h) { on_message_ = std::move(h); }
	void on_open(ClientHandler h) { on_open_ = std::move(h); }
	void on_close(ClientHandler h) { on_close_ = std::move(h); }

	bool start(uint16_t port, const std::string &web_root);
	void stop();
	bool running() const { return running_; }
	uint16_t port() const { return port_; }

	/* Thread-safe. */
	void send(ClientId id, const std::string &text);
	void broadcast(const std::string &text);

private:
	struct Client {
		net::socket_t sock = net::invalid_socket;
		bool websocket = false;
		bool close_after_write = false;
		std::string in;
		std::string out;
		std::string fragments;
		uint8_t fragment_opcode = 0;
	};

	void run();
	void handle_readable(ClientId id, Client &c);
	bool handle_http(ClientId id, Client &c);
	bool handle_ws_frames(ClientId id, Client &c);
	void serve_file(Client &c, const std::string &path);
	void drain_outbox();
	static std::string make_frame(uint8_t opcode, const std::string &payload);

	std::string web_root_;
	uint16_t port_ = 0;
	net::socket_t listener_ = net::invalid_socket;
	std::thread thread_;
	std::atomic<bool> running_{false};

	std::map<ClientId, Client> clients_; /* server thread only */
	ClientId next_id_ = 1;

	std::mutex outbox_mutex_;
	std::vector<std::pair<ClientId, std::string>> outbox_; /* id 0 = broadcast */

	MessageHandler on_message_;
	ClientHandler on_open_;
	ClientHandler on_close_;
};

} // namespace uc
