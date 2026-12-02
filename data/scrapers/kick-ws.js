/*
 * FBT Stream Multichat - Kick reader.
 *
 * Runs on a kick.com page (the popout chat). Instead of reading the page's
 * HTML, which Kick changes often, it asks Kick's own API for the chatroom id
 * and listens to the same real-time feed (Pusher) the Kick website uses.
 * Also reports the live viewer count.
 */
(function () {
	"use strict";
	if (window.__OCU_KICK) return;
	window.__OCU_KICK = true;

	var post = window.__OCU_POST;
	if (typeof post !== "function") return;

	var PUSHER_URL = "wss://ws-us2.pusher.com/app/34bf7a0ff419a2a775b9?protocol=7&client=js&version=8.4.0&flash=false";
	var VIEWERS_EVERY_MS = 60000;

	var parts = location.pathname.split("/").filter(Boolean);
	var slug = parts[0] === "popout" ? parts[1] : parts[0];
	if (!slug) return;

	var channel = null;
	var ws = null;
	var lastActivity = 0;
	var seen = {};
	var seenOrder = [];

	function escapeHtml(s) {
		return String(s == null ? "" : s)
			.replace(/&/g, "&amp;")
			.replace(/</g, "&lt;")
			.replace(/>/g, "&gt;")
			.replace(/"/g, "&quot;")
			.replace(/'/g, "&#39;");
	}

	/* "[emote:37226:KEKW]" -> emote image */
	function renderContent(text) {
		var out = "";
		var re = /\[emote:(\d+):([^\]]*)\]/g;
		var last = 0;
		var m;
		while ((m = re.exec(text))) {
			out += escapeHtml(text.slice(last, m.index));
			out += '<img class="emote" src="https://files.kick.com/emotes/' + m[1] + '/fullsize" alt="' + escapeHtml(m[2]) + '">';
			last = re.lastIndex;
		}
		return out + escapeHtml(text.slice(last));
	}

	var BADGE_KEYS = { broadcaster: "broadcaster", moderator: "moderator", vip: "vip", subscriber: "subscriber", founder: "founder", og: "og", verified: "verified", staff: "staff", sub_gifter: "gifter" };
	var BADGE_TEXT = { broadcaster: "Streamer", moderator: "Mod", vip: "VIP", subscriber: "Sub", founder: "Founder", og: "OG", verified: "Verificado", staff: "Staff", sub_gifter: "Gifter" };

	function badges(identity) {
		var list = (identity && identity.badges) || [];
		var out = [];
		for (var i = 0; i < list.length; i++) {
			var b = list[i] || {};
			var key = BADGE_KEYS[b.type];
			if (!key) continue;
			var text = BADGE_TEXT[b.type] || b.text || b.type;
			if (b.type === "subscriber" && b.count) text += " " + b.count;
			out.push({ type: "text", text: text, key: key });
		}
		return out;
	}

	function remember(id) {
		if (!id) return true;
		if (seen[id]) return false;
		seen[id] = 1;
		seenOrder.push(id);
		if (seenOrder.length > 500) delete seen[seenOrder.shift()];
		return true;
	}

	function emit(message) {
		post({ t: "chat", m: message });
	}

	function eventMessage(name, html, eventType, extra) {
		var m = {
			chatname: name || "",
			chatmessage: html,
			chatimg: "",
			nameColor: "",
			chatbadges: [],
			hasDonation: "",
			membership: "",
			textonly: false,
			type: "kick",
			event: eventType
		};
		for (var k in extra || {}) m[k] = extra[k];
		emit(m);
	}

	function handleChat(data) {
		if (!data || !remember(String(data.id))) return;
		var sender = data.sender || {};
		var identity = sender.identity || {};
		var html = renderContent(String(data.content || ""));
		var meta = data.metadata || {};
		if (data.type === "reply" && meta.original_sender && meta.original_sender.username) {
			html = '<i>&#8618; @' + escapeHtml(meta.original_sender.username) + "</i> " + html;
		}
		emit({
			chatname: sender.username || "",
			chatmessage: html,
			chatimg: sender.profile_pic || "",
			nameColor: identity.color || "",
			chatbadges: badges(identity),
			hasDonation: "",
			membership: "",
			textonly: false,
			type: "kick",
			id: String(data.id || ""),
			userid: String(sender.id || "")
		});
	}

	function handleEvent(name, data) {
		switch (name) {
			case "App\\Events\\ChatMessageEvent":
				handleChat(data);
				break;
			case "App\\Events\\MessageDeletedEvent":
				if (data && data.message && data.message.id) post({ t: "delete", d: { id: String(data.message.id) } });
				break;
			case "App\\Events\\UserBannedEvent":
				if (data && data.user && data.user.id) post({ t: "delete", d: { userid: String(data.user.id) } });
				break;
			case "App\\Events\\SubscriptionEvent":
				eventMessage(data.username, escapeHtml(data.username) + " se inscreveu" + (data.months > 1 ? " (" + data.months + " meses)" : "") + "!", "subscription", { membership: "Sub" });
				break;
			case "App\\Events\\GiftedSubscriptionsEvent": {
				var n = (data.gifted_usernames || []).length;
				eventMessage(data.gifter_username, escapeHtml(data.gifter_username || "Alguém") + " deu " + n + " inscriç" + (n === 1 ? "ão" : "ões") + " de presente!", "giftedsubs", { membership: "Sub" });
				break;
			}
			case "App\\Events\\StreamHostEvent":
				eventMessage(data.host_username, escapeHtml(data.host_username) + " hospedou o canal com " + (data.number_viewers || 0) + " espectadores!", "raid");
				break;
			case "App\\Events\\KicksGifted":
			case "KicksGifted": {
				var sender = (data && data.sender && data.sender.username) || "";
				var amount = data && data.gift && data.gift.amount;
				eventMessage(sender, escapeHtml(sender) + " enviou " + (amount || "") + " Kicks" + (data.message ? ": " + escapeHtml(data.message) : ""), "kicks", { hasDonation: amount ? amount + " Kicks" : "Kicks" });
				break;
			}
			default:
				break;
		}
	}

	function connect() {
		if (!channel || !channel.chatroom || !channel.chatroom.id) return;
		if (ws && (ws.readyState === 0 || ws.readyState === 1)) return;
		try {
			ws = new WebSocket(PUSHER_URL);
		} catch (e) {
			setTimeout(connect, 10000);
			return;
		}
		var room = channel.chatroom.id;
		ws.onopen = function () { lastActivity = Date.now(); };
		ws.onmessage = function (e) {
			lastActivity = Date.now();
			var msg;
			try { msg = JSON.parse(e.data); } catch (err) { return; }
			if (msg.event === "pusher:connection_established") {
				var names = ["chatrooms." + room + ".v2", "chatroom_" + room];
				if (channel.id) names.push("channel." + channel.id, "channel_" + channel.id);
				names.forEach(function (name) {
					ws.send(JSON.stringify({ event: "pusher:subscribe", data: { auth: "", channel: name } }));
				});
				post({ t: "status", s: "ready" });
				return;
			}
			if (msg.event === "pusher:ping") {
				ws.send(JSON.stringify({ event: "pusher:pong", data: {} }));
				return;
			}
			if (msg.event && msg.event.indexOf("pusher") === 0) return;
			var data = msg.data;
			if (typeof data === "string") {
				try { data = JSON.parse(data); } catch (err) { return; }
			}
			try { handleEvent(msg.event, data || {}); } catch (err) { console.error("[fbt-multichat] kick", err); }
		};
		var self = ws;
		ws.onclose = function () {
			if (ws === self) ws = null;
			setTimeout(connect, 5000);
		};
		ws.onerror = function () {};
	}

	/*
	 * Finding the chatroom id is the fragile part: Kick's API sits behind
	 * Cloudflare and can refuse requests after a restart. So, in order:
	 *   1. a room typed by the user ("canal#123456" -> #room=123456 in the URL)
	 *   2. the room remembered from an earlier successful lookup
	 *   3. Kick's API (v2, then v1)
	 *   4. the chat page's own code
	 * and, if nothing works for a while, the page reader as plan B.
	 */
	var cacheKey = "fbt-kick-room-" + slug.toLowerCase();
	var manualRoom = Number((location.hash.match(/room=(\d+)/) || [])[1] || 0);
	var startedAt = Date.now();
	var FALLBACK_MS = (window.__OCU_CFG && window.__OCU_CFG.kickFallbackMs) || 40000;
	var fallbackActive = false;

	function getJson(url) {
		return fetch(url, { credentials: "include", headers: { Accept: "application/json" } }).then(function (r) {
			if (!r.ok) throw new Error("HTTP " + r.status + " em " + url);
			return r.json();
		});
	}

	function fetchChannel() {
		var s = encodeURIComponent(slug);
		return getJson("/api/v2/channels/" + s).catch(function () {
			return getJson("/api/v1/channels/" + s);
		});
	}

	function cachedRoom() {
		try {
			var v = JSON.parse(localStorage.getItem(cacheKey) || "null");
			return v && v.room ? v : null;
		} catch (e) {
			return null;
		}
	}

	function saveRoom(room, channelId) {
		try { localStorage.setItem(cacheKey, JSON.stringify({ room: room, channelId: channelId || null })); } catch (e) {}
	}

	function roomFromPage() {
		var html = document.documentElement.innerHTML;
		var m = html.match(/\\?"chatroom\\?"\s*:\s*\{\s*\\?"id\\?"\s*:\s*(\d+)/) ||
			html.match(/chatroom_id\\?"\s*:\s*(\d+)/) ||
			html.match(/chatrooms\.(\d+)/);
		return m ? Number(m[1]) : 0;
	}

	function reportViewers(ch) {
		var live = ch && ch.livestream && (ch.livestream.is_live !== false);
		var n = live ? Number(ch.livestream.viewer_count || ch.livestream.viewers || 0) : 0;
		post({ t: "viewers", n: isFinite(n) ? n : 0, live: !!live });
	}

	function useRoom(room, channelId, source) {
		if (channel || fallbackActive || !room) return;
		console.info("[fbt-multichat] kick: sala " + room + " (" + source + ")");
		channel = { id: channelId || null, chatroom: { id: room } };
		connect();
	}

	/* Plan B: the page reader (Social Stream Ninja's kick.js), registered as a lazy script by the plugin. */
	function startFallback() {
		if (fallbackActive || channel) return;
		var lazy = window.__OCU_LAZY || [];
		if (!lazy.length) return;
		fallbackActive = true;
		console.warn("[fbt-multichat] kick: sem acesso ao feed; lendo o chat pela página");
		lazy.forEach(function (fn) { try { fn(); } catch (e) {} });
		post({ t: "status", s: "ready" });
	}

	var fetching = false;
	var nextStart = 0;
	var retry = 5000;
	var lastViewers = 0;
	function start() {
		if (fetching || channel || fallbackActive) return;
		if (manualRoom) return useRoom(manualRoom, null, "informada");
		var cached = cachedRoom();
		if (cached) useRoom(cached.room, cached.channelId, "memorizada");
		fetching = true;
		fetchChannel()
			.then(function (ch) {
				fetching = false;
				var room = ch && ch.chatroom && ch.chatroom.id;
				if (!room) throw new Error("resposta sem chatroom");
				saveRoom(room, ch.id);
				lastViewers = Date.now();
				reportViewers(ch);
				if (channel && !channel.id) channel.id = ch.id;
				useRoom(room, ch.id, "API");
			})
			.catch(function (err) {
				fetching = false;
				if (channel) return; /* already connected from the cached room */
				var fromPage = roomFromPage();
				if (fromPage) {
					saveRoom(fromPage, null);
					return useRoom(fromPage, null, "página");
				}
				console.warn("[fbt-multichat] kick: " + err.message);
				post({ t: "status", s: "waiting" });
				if (Date.now() - startedAt > FALLBACK_MS) return startFallback();
				nextStart = Date.now() + retry;
				setTimeout(start, retry);
				retry = Math.min(retry * 2, 60000);
			});
	}

	/*
	 * Upkeep. Hidden pages get their timers throttled almost to a stop, so this
	 * runs from both a page timer and the bridge's worker-driven __OCU_PING.
	 * Pusher drops clients that stay silent, so ping when idle and reconnect
	 * whenever the socket is gone.
	 */
	function tick() {
		var now = Date.now();
		if (fallbackActive) return;
		if (!channel) {
			if (now - startedAt > FALLBACK_MS) startFallback();
			else if (now >= nextStart) start();
			return;
		}
		if (!ws || ws.readyState === 3) {
			ws = null;
			connect();
		} else if (ws.readyState === 1) {
			var idle = now - lastActivity;
			if (idle > 150000) ws.close();
			else if (idle > 50000) ws.send(JSON.stringify({ event: "pusher:ping", data: {} }));
		}
		if (now - lastViewers > 60000) {
			lastViewers = now;
			fetchChannel().then(reportViewers).catch(function () {});
		}
	}
	(window.__OCU_TICKS = window.__OCU_TICKS || []).push(tick);
	setInterval(tick, 20000);

	start();
})();
