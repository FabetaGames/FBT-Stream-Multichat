/*
 * Chat Unificado - collector bridge.
 *
 * Injected by the plugin into every chat page opened in the "Chat connections"
 * dock, before the platform reader. It provides the small part of the
 * chrome.runtime extension API that Social Stream Ninja readers use, and
 * forwards what they capture to the plugin through the page title
 * (see src/ui/title-relay.hpp for the frame format).
 */
(function () {
	"use strict";
	if (window.__OCU_BRIDGE) return;
	window.__OCU_BRIDGE = true;

	var cfg = window.__OCU_CFG || {};
	var MAX_CHUNK = 3000; /* Chromium keeps at most 4096 title characters */
	var seq = Date.now() * 1000;

	/* ---------- transport ---------- */

	function toBase64(text) {
		var bytes = new TextEncoder().encode(text);
		var binary = "";
		for (var i = 0; i < bytes.length; i += 0x8000) {
			binary += String.fromCharCode.apply(null, bytes.subarray(i, i + 0x8000));
		}
		return btoa(binary);
	}

	function post(payload) {
		var data;
		try {
			data = toBase64(JSON.stringify(payload));
		} catch (e) {
			return;
		}
		var total = Math.max(1, Math.ceil(data.length / MAX_CHUNK));
		if (total > 256) return; /* refuse absurdly large payloads (~750 KB) */
		var id = ++seq;
		for (var i = 0; i < total; i++) {
			document.title = "OCU1|" + id + "|" + i + "|" + total + "|" + data.substr(i * MAX_CHUNK, MAX_CHUNK);
		}
	}
	window.__OCU_POST = post;

	/*
	 * Keep-alive clock. Hidden pages get their timers throttled almost to a
	 * stop, but timers inside a Web Worker are not, and the worker's messages
	 * still wake the page. Each tick calls __OCU_PING (status + reader upkeep).
	 * Falls back to a normal timer where the site's CSP forbids blob workers.
	 */
	(function startTicker() {
		var fire = function () {
			try { if (window.__OCU_PING) window.__OCU_PING(); } catch (e) {}
		};
		var fallback = function () {
			if (window.__OCU_TICKER_FALLBACK) return;
			window.__OCU_TICKER_FALLBACK = setInterval(fire, 15000);
		};
		try {
			var src = "setInterval(function(){postMessage(1)},15000);";
			var url = URL.createObjectURL(new Blob([src], { type: "text/javascript" }));
			var worker = new Worker(url);
			worker.onmessage = fire;
			worker.onerror = fallback;
			window.__OCU_TICKER = worker;
		} catch (e) {
			fallback();
		}
	})();

	/* ---------- YouTube: channel /live page -> popout chat ---------- */

	/*
	 * "youtube.com/@canal/live" shows the current stream WITHOUT changing the
	 * address to /watch, so the video id is read from the page itself.
	 */
	function youtubeLiveId() {
		var id = "";
		if (location.pathname === "/watch") id = new URLSearchParams(location.search).get("v") || "";
		var pick = function (url) {
			var m = String(url || "").match(/[?&]v=([\w-]{11})/);
			return m ? m[1] : "";
		};
		if (!id) {
			var canonical = document.querySelector('link[rel="canonical"]');
			id = pick(canonical && canonical.href);
		}
		if (!id) {
			var og = document.querySelector('meta[property="og:url"]');
			id = pick(og && og.content);
		}
		if (!id) {
			try {
				var details = window.ytInitialPlayerResponse && window.ytInitialPlayerResponse.videoDetails;
				if (details && details.videoId && (details.isLive || details.isLiveContent || details.isUpcoming)) id = details.videoId;
			} catch (e) {}
		}
		return /^[\w-]{11}$/.test(id) ? id : "";
	}

	if (/(^|\.)youtube\.com$/.test(location.hostname) && location.pathname !== "/live_chat") {
		var liveId = youtubeLiveId();
		if (liveId) {
			location.replace("https://www.youtube.com/live_chat?is_popout=1&v=" + encodeURIComponent(liveId));
			return;
		}
		/* Channel is not live right now: check again in a minute. */
		var waitingSince = Date.now();
		window.__OCU_PING = function () {
			post({ t: "status", s: "waiting" });
			if (Date.now() - waitingSince > 60000) location.reload();
		};
		post({ t: "status", s: "waiting", url: location.href });
		setTimeout(function () { location.reload(); }, 60000);
		return;
	}

	/* ---------- keep the page "visible" while its dock tab is hidden ---------- */

	try {
		Object.defineProperty(document, "hidden", { configurable: true, get: function () { return false; } });
		Object.defineProperty(document, "visibilityState", { configurable: true, get: function () { return "visible"; } });
		document.addEventListener("visibilitychange", function (e) { e.stopImmediatePropagation(); }, true);
	} catch (e) {}

	/* requestAnimationFrame stops in hidden browsers; fall back to a timer so list renderers keep going. */
	try {
		var nativeRaf = window.requestAnimationFrame.bind(window);
		var nativeCaf = window.cancelAnimationFrame.bind(window);
		var rafHandles = {};
		var rafNext = 1;
		window.requestAnimationFrame = function (cb) {
			var handle = rafNext++;
			var done = false;
			var entry = {};
			var fire = function (ts) {
				if (done) return;
				done = true;
				delete rafHandles[handle];
				clearTimeout(entry.timer);
				nativeCaf(entry.raf);
				cb(ts);
			};
			entry.raf = nativeRaf(fire);
			entry.timer = setTimeout(function () { fire(performance.now()); }, 250);
			rafHandles[handle] = entry;
			return handle;
		};
		window.cancelAnimationFrame = function (handle) {
			var entry = rafHandles[handle];
			if (!entry) return;
			delete rafHandles[handle];
			clearTimeout(entry.timer);
			nativeCaf(entry.raf);
		};
	} catch (e) {}

	/* ---------- chrome.runtime shim for Social Stream Ninja readers ---------- */

	var settings = {
		textonlymode: false,
		captureevents: true,
		capturejoinedevent: false,
		showviewercount: true,
		hypemode: false
	};
	var listeners = [];

	function respond(cb, value) {
		if (typeof cb !== "function") return;
		setTimeout(function () {
			try { cb(value); } catch (e) {}
		}, 0);
	}

	function handle(msg, cb) {
		if (!msg || typeof msg !== "object") return respond(cb, null);
		if (msg.getSettings) return respond(cb, { state: true, streamID: "", settings: settings });
		if (msg.message) {
			var list = Array.isArray(msg.message) ? msg.message : [msg.message];
			for (var i = 0; i < list.length; i++) {
				var m = list[i];
				if (!m || typeof m !== "object") continue;
				if (m.event === "viewer_update") {
					var n = parseInt(m.meta, 10);
					post({ t: "viewers", n: isFinite(n) && n > 0 ? n : 0 });
					continue;
				}
				post({ t: "chat", m: m });
			}
			return respond(cb, true);
		}
		if (msg.delete) {
			post({ t: "delete", d: msg.delete });
			return respond(cb, true);
		}
		respond(cb, null);
	}

	var runtime = {
		id: "unified-chat-bridge",
		lastError: undefined,
		sendMessage: function (a, b, c, d) {
			/* sendMessage(message, cb) | sendMessage(extensionId, message, cb) | (..., options, cb) */
			var msg, cb;
			if (typeof a === "string" && b !== undefined && typeof b !== "function") {
				msg = b;
				cb = typeof c === "function" ? c : d;
			} else {
				msg = a;
				cb = typeof b === "function" ? b : c;
			}
			handle(msg, cb);
		},
		onMessage: {
			addListener: function (fn) { if (typeof fn === "function") listeners.push(fn); },
			removeListener: function (fn) { listeners = listeners.filter(function (x) { return x !== fn; }); },
			hasListener: function (fn) { return listeners.indexOf(fn) !== -1; }
		},
		getURL: function () { return ""; },
		connect: function () {
			var noop = { addListener: function () {}, removeListener: function () {} };
			return { postMessage: function () {}, disconnect: function () {}, onMessage: noop, onDisconnect: noop };
		}
	};

	try {
		if (!window.chrome) window.chrome = {};
		Object.defineProperty(window.chrome, "runtime", { configurable: true, enumerable: true, get: function () { return runtime; } });
	} catch (e) {
		try { window.chrome.runtime = runtime; } catch (e2) {}
	}

	/* Push the settings the reader would get from the extension popup. */
	setTimeout(function () {
		listeners.forEach(function (fn) {
			try { fn({ settings: settings }, {}, function () {}); } catch (e) {}
		});
	}, 1500);

	/* ---------- status heartbeat ---------- */

	/* Called by the keep-alive clock above. */
	window.__OCU_TICKS = window.__OCU_TICKS || [];
	window.__OCU_PING = function () {
		post({ t: "status", s: "ready" });
		/* Readers that need upkeep (reconnects, polling) register here instead of trusting page timers. */
		for (var i = 0; i < window.__OCU_TICKS.length; i++) {
			try { window.__OCU_TICKS[i](); } catch (e) {}
		}
	};
	post({ t: "status", s: "ready", url: location.href });
})();
