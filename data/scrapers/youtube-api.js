/*
 * FBT Stream Multichat - YouTube reader.
 *
 * Runs on youtube.com/live_chat. Instead of reading messages off the screen
 * (which stalls while the page is hidden inside OBS), it asks YouTube for new
 * chat actions through the same internal endpoint the chat page uses
 * (youtubei/v1/live_chat/get_live_chat), with the page's own keys and
 * continuation token. Polling is driven by a Web Worker clock, which hidden
 * pages do not throttle. Also reports the live viewer count.
 *
 * If the page has no usable keys/continuation, the screen reader
 * (Social Stream Ninja's youtube.js, registered as a lazy script) takes over.
 */
(function () {
	"use strict";
	if (window.__OCU_YT) return;
	window.__OCU_YT = true;

	var post = window.__OCU_POST;
	if (typeof post !== "function") return;
	if (!/(^|\.)youtube\.com$/.test(location.hostname) || location.pathname !== "/live_chat") return;

	var videoId = new URLSearchParams(location.search).get("v") || "";
	var homeUrl = (window.__OCU_CFG && window.__OCU_CFG.url) || "";

	function fallback(reason) {
		if (window.__OCU_YT_FALLBACK) return;
		window.__OCU_YT_FALLBACK = true;
		console.warn("[fbt-multichat] youtube: " + reason + "; lendo o chat pela página");
		(window.__OCU_LAZY || []).forEach(function (fn) { try { fn(); } catch (e) {} });
	}

	function cfg(key) {
		try {
			if (window.ytcfg && typeof window.ytcfg.get === "function") {
				var v = window.ytcfg.get(key);
				if (v !== undefined) return v;
			}
			return window.ytcfg && window.ytcfg.data_ && window.ytcfg.data_[key];
		} catch (e) {
			return undefined;
		}
	}

	function pickContinuation(list) {
		list = list || [];
		for (var i = 0; i < list.length; i++) {
			var c = list[i] || {};
			var d = c.invalidationContinuationData || c.timedContinuationData || c.reloadContinuationData || c.liveChatReplayContinuationData;
			if (d && d.continuation) return { token: d.continuation, timeout: d.timeoutMs || 0 };
		}
		return null;
	}

	var apiKey = cfg("INNERTUBE_API_KEY");
	var context = cfg("INNERTUBE_CONTEXT");
	var initial = window.ytInitialData;
	var renderer = initial && initial.contents && initial.contents.liveChatRenderer;
	var next = renderer && pickContinuation(renderer.continuations);

	if (!apiKey || !context || !next) {
		fallback("sem dados do chat na página");
		return;
	}

	/* ---------- message conversion ---------- */

	function escapeHtml(s) {
		return String(s == null ? "" : s)
			.replace(/&/g, "&amp;")
			.replace(/</g, "&lt;")
			.replace(/>/g, "&gt;")
			.replace(/"/g, "&quot;")
			.replace(/'/g, "&#39;");
	}

	function text(t) {
		if (!t) return "";
		if (t.simpleText) return t.simpleText;
		return (t.runs || []).map(function (r) { return r.text || ""; }).join("");
	}

	function bestThumb(img) {
		var list = (img && img.thumbnails) || [];
		var url = list.length ? list[list.length - 1].url : "";
		if (url && url.indexOf("//") === 0) url = "https:" + url;
		return url || "";
	}

	function runsToHtml(message) {
		if (!message) return "";
		if (message.simpleText) return escapeHtml(message.simpleText);
		return (message.runs || []).map(function (r) {
			if (r.emoji) {
				var url = bestThumb(r.emoji.image);
				var alt = (r.emoji.shortcuts && r.emoji.shortcuts[0]) || r.emoji.emojiId || "";
				/* Standard emoji come as unicode ids; custom ones as images. */
				if (!r.emoji.isCustomEmoji && r.emoji.emojiId && !/^UC/.test(r.emoji.emojiId) && r.emoji.emojiId.length <= 8) return escapeHtml(r.emoji.emojiId);
				return url ? '<img class="emote" src="' + escapeHtml(url) + '" alt="' + escapeHtml(alt) + '">' : escapeHtml(alt);
			}
			var t = escapeHtml(r.text || "");
			if (r.bold) t = "<b>" + t + "</b>";
			if (r.italics) t = "<i>" + t + "</i>";
			return t;
		}).join("");
	}

	function badges(list) {
		var out = [];
		(list || []).forEach(function (b) {
			var r = b && b.liveChatAuthorBadgeRenderer;
			if (!r) return;
			var icon = r.icon && r.icon.iconType;
			if (icon === "OWNER") out.push({ type: "text", text: "Streamer", key: "broadcaster" });
			else if (icon === "MODERATOR") out.push({ type: "text", text: "Mod", key: "moderator" });
			else if (icon === "VERIFIED") out.push({ type: "text", text: "✓", key: "verified" });
			else if (r.customThumbnail) {
				var url = bestThumb(r.customThumbnail);
				if (url) out.push(url);
			}
		});
		return out;
	}

	function base(r) {
		return {
			chatname: text(r.authorName),
			chatmessage: "",
			chatimg: bestThumb(r.authorPhoto),
			nameColor: "",
			chatbadges: badges(r.authorBadges),
			hasDonation: "",
			membership: "",
			textonly: false,
			type: "youtube",
			id: r.id || "",
			userid: r.authorExternalChannelId || ""
		};
	}

	var seen = {};
	var seenOrder = [];
	function fresh(id) {
		if (!id) return true;
		if (seen[id]) return false;
		seen[id] = 1;
		seenOrder.push(id);
		if (seenOrder.length > 2000) delete seen[seenOrder.shift()];
		return true;
	}

	function handleItem(item) {
		var r, m;
		if ((r = item.liveChatTextMessageRenderer)) {
			m = base(r);
			m.chatmessage = runsToHtml(r.message);
		} else if ((r = item.liveChatPaidMessageRenderer)) {
			m = base(r);
			m.chatmessage = runsToHtml(r.message);
			m.hasDonation = text(r.purchaseAmountText);
			m.event = "superchat";
		} else if ((r = item.liveChatPaidStickerRenderer)) {
			m = base(r);
			m.hasDonation = text(r.purchaseAmountText);
			m.contentimg = bestThumb(r.sticker);
			m.chatmessage = escapeHtml((r.sticker && r.sticker.accessibility && r.sticker.accessibility.accessibilityData && r.sticker.accessibility.accessibilityData.label) || "Super Sticker");
			m.event = "supersticker";
		} else if ((r = item.liveChatMembershipItemRenderer)) {
			m = base(r);
			var head = text(r.headerPrimaryText) || text(r.headerSubtext);
			var msg = runsToHtml(r.message);
			m.chatmessage = escapeHtml(head) + (msg ? " &mdash; " + msg : "");
			m.membership = text(r.headerSubtext) || "Membro";
			m.event = "membership";
		} else if ((r = item.liveChatSponsorshipsGiftPurchaseAnnouncementRenderer)) {
			var h = (r.header && r.header.liveChatSponsorshipsHeaderRenderer) || {};
			m = base(h);
			m.id = r.id || "";
			m.userid = r.authorExternalChannelId || "";
			m.chatmessage = escapeHtml(text(h.primaryText));
			m.membership = "Membro";
			m.event = "giftpurchase";
		} else if ((r = item.liveChatSponsorshipsGiftRedemptionAnnouncementRenderer)) {
			m = base(r);
			m.chatmessage = runsToHtml(r.message);
			m.membership = "Membro";
			m.event = "giftredemption";
		} else {
			return;
		}
		if (!fresh(m.id)) return;
		if (!m.chatmessage && !m.hasDonation) return;
		post({ t: "chat", m: m });
	}

	function handleActions(actions) {
		(actions || []).forEach(function (a) {
			try {
				if (a.addChatItemAction && a.addChatItemAction.item) handleItem(a.addChatItemAction.item);
				else if (a.markChatItemAsDeletedAction) post({ t: "delete", d: { id: a.markChatItemAsDeletedAction.targetItemId } });
				else if (a.markChatItemsByAuthorAsDeletedAction) post({ t: "delete", d: { userid: a.markChatItemsByAuthorAsDeletedAction.externalChannelId } });
			} catch (e) {}
		});
	}

	/* ---------- polling ---------- */

	var endpoint = "/youtubei/v1/live_chat/get_live_chat?key=" + encodeURIComponent(apiKey) + "&prettyPrint=false";
	var inflight = false;
	var nextAt = 0;
	var failures = 0;
	var ended = false;

	function poll() {
		if (inflight || ended || !next) return;
		inflight = true;
		fetch(endpoint, {
			method: "POST",
			credentials: "include",
			headers: { "Content-Type": "application/json" },
			body: JSON.stringify({ context: context, continuation: next.token })
		})
			.then(function (r) {
				if (!r.ok) throw new Error("HTTP " + r.status);
				return r.json();
			})
			.then(function (data) {
				inflight = false;
				failures = 0;
				var lc = data && data.continuationContents && data.continuationContents.liveChatContinuation;
				if (!lc) {
					/* No continuation: the stream ended. Go back to the channel's /live page to find the next one. */
					ended = true;
					post({ t: "status", s: "waiting" });
					setTimeout(function () { location.href = homeUrl || location.href; }, 30000);
					return;
				}
				handleActions(lc.actions);
				var c = pickContinuation(lc.continuations);
				if (c) next = c;
				var wait = Math.min(10000, Math.max(1500, (c && c.timeout) || 4000));
				nextAt = Date.now() + wait;
			})
			.catch(function (err) {
				inflight = false;
				failures++;
				nextAt = Date.now() + Math.min(30000, 2000 * failures);
				if (failures === 5) console.warn("[fbt-multichat] youtube: " + err.message);
				if (failures >= 8) fallback("o YouTube recusou os pedidos (" + err.message + ")");
			});
	}

	/* ---------- viewers ---------- */

	var metaEndpoint = "/youtubei/v1/updated_metadata?key=" + encodeURIComponent(apiKey) + "&prettyPrint=false";
	var lastViewers = 0;
	var viewerWarned = false;

	function parseCount(value) {
		var n = parseInt(String(value == null ? "" : value).replace(/[^\d]/g, ""), 10);
		return isFinite(n) ? n : null;
	}

	/* Path 1: the endpoint the watch page uses to refresh "N watching now". */
	function viewersFromMetadata() {
		var client = (context && context.client) || {};
		return fetch(metaEndpoint, {
			method: "POST",
			credentials: "include",
			headers: {
				"Content-Type": "application/json",
				"X-Youtube-Client-Name": "1",
				"X-Youtube-Client-Version": client.clientVersion || ""
			},
			body: JSON.stringify({ context: context, videoId: videoId })
		})
			.then(function (r) { return r.ok ? r.json() : null; })
			.then(function (data) {
				var actions = (data && data.actions) || [];
				for (var i = 0; i < actions.length; i++) {
					var v = actions[i].updateViewershipAction;
					var r = v && v.viewCount && v.viewCount.videoViewCountRenderer;
					if (!r) continue;
					var n = parseCount(r.originalViewCount);
					if (n == null) n = parseCount(text(r.extraShortViewCount) || text(r.unlabeledViewCountValue) || text(r.viewCount));
					if (n != null) return n;
				}
				return null;
			});
	}

	/* Path 2: the number written in the watch page itself. */
	function viewersFromWatchPage() {
		return fetch("/watch?v=" + encodeURIComponent(videoId), { credentials: "include" })
			.then(function (r) { return r.ok ? r.text() : ""; })
			.then(function (html) {
				var m = html.match(/"originalViewCount"\s*:\s*"(\d+)"/) ||
					html.match(/"videoViewCountRenderer"\s*:\s*\{\s*"viewCount"\s*:\s*\{\s*"runs"\s*:\s*\[\s*\{\s*"text"\s*:\s*"([\d.,\s\u00a0]+)"/) ||
					html.match(/"concurrentViewers"\s*:\s*"(\d+)"/);
				return m ? parseCount(m[1]) : null;
			});
	}

	function pollViewers() {
		if (!videoId) return;
		lastViewers = Date.now();
		viewersFromMetadata()
			.catch(function () { return null; })
			.then(function (n) { return n != null ? n : viewersFromWatchPage().catch(function () { return null; }); })
			.then(function (n) {
				if (n != null) {
					post({ t: "viewers", n: n });
				} else if (!viewerWarned) {
					viewerWarned = true;
					console.warn("[fbt-multichat] youtube: contagem de espectadores indisponível");
				}
			});
	}

	/* ---------- clock (Web Worker: not throttled while hidden) ---------- */

	function tick() {
		if (window.__OCU_YT_FALLBACK) return;
		var now = Date.now();
		if (now >= nextAt) poll();
		if (now - lastViewers > 60000) pollViewers();
	}

	try {
		var src = "setInterval(function(){postMessage(1)},1000);";
		var worker = new Worker(URL.createObjectURL(new Blob([src], { type: "text/javascript" })));
		worker.onmessage = tick;
		worker.onerror = function () { setInterval(tick, 1000); };
		window.__OCU_YT_CLOCK = worker;
	} catch (e) {
		setInterval(tick, 1000);
	}
	(window.__OCU_TICKS = window.__OCU_TICKS || []).push(tick);

	post({ t: "status", s: "ready" });
	nextAt = Date.now() + 500;
	pollViewers();
})();
