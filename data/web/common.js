/* Chat Unificado - shared code for the dock and overlay pages. */
(function (global) {
	"use strict";

	/* domain: used to show the platform's own site icon (favicon), loaded at runtime from the platform. */
	var PLATFORMS = {
		twitch: { name: "Twitch", tag: "TW", color: "#9146FF", domain: "twitch.tv" },
		youtube: { name: "YouTube", tag: "YT", color: "#FF0033", domain: "youtube.com" },
		kick: { name: "Kick", tag: "KICK", color: "#53FC18", dark: true, domain: "kick.com" },
		tiktok: { name: "TikTok", tag: "TT", color: "#FE2C55", domain: "tiktok.com" },
		facebook: { name: "Facebook", tag: "FB", color: "#1877F2", domain: "facebook.com" },
		instagram: { name: "Instagram", tag: "IG", color: "#E1306C", domain: "instagram.com" },
		x: { name: "X", tag: "X", color: "#E7E9EA", dark: true, domain: "x.com" },
		steam: { name: "Steam", tag: "STEAM", color: "#66C0F4", dark: true, domain: "steamcommunity.com" },
		bilibili: { name: "Bilibili", tag: "BILI", color: "#00A1D6", domain: "bilibili.com" },
		bilibilitv: { name: "Bilibili.tv", tag: "BILI", color: "#00A1D6", domain: "bilibili.tv" },
		gosh: { name: "Gosh", tag: "GOSH", color: "#FF8A00", dark: true, domain: "gosh.com" },
		starvios: { name: "Starvios", tag: "STAR", color: "#A78BFA", dark: true, domain: "starvios.com" },
		velora: { name: "Velora", tag: "VEL", color: "#22C55E", dark: true, domain: "velora.tv" },
		custom: { name: "Personalizado", tag: "\u2605", color: "#9CA3AF", dark: true }
	};

	function platform(id) {
		return PLATFORMS[id] || { name: id || "?", tag: (id || "?").slice(0, 4).toUpperCase(), color: "#9CA3AF", dark: true };
	}

	function safeUrl(value) {
		if (typeof value !== "string" || !value) return "";
		if (/^data:image\/(png|gif|jpe?g|webp|avif);base64,/i.test(value)) return value;
		try {
			var url = new URL(value, location.href);
			return url.protocol === "https:" || url.protocol === "http:" ? url.href : "";
		} catch (e) {
			return "";
		}
	}

	var KEEP = { B: 1, I: 1, EM: 1, STRONG: 1, U: 1, S: 1, SMALL: 1, SUB: 1, SUP: 1, BR: 1, SPAN: 1, IMG: 1 };
	var DROP = { SCRIPT: 1, STYLE: 1, IFRAME: 1, OBJECT: 1, EMBED: 1, SVG: 1, svg: 1, TEMPLATE: 1, LINK: 1, META: 1, VIDEO: 1, AUDIO: 1, FORM: 1, INPUT: 1, BUTTON: 1, TEXTAREA: 1, SELECT: 1 };

	/* Chat HTML comes from third-party pages: keep text, basic formatting and images only. */
	function sanitizeInto(target, html) {
		var doc = new DOMParser().parseFromString("<body>" + html + "</body>", "text/html");
		(function walk(src, dst) {
			for (var n = src.firstChild; n; n = n.nextSibling) {
				if (n.nodeType === 3) {
					dst.appendChild(document.createTextNode(n.nodeValue));
				} else if (n.nodeType === 1) {
					var tag = n.nodeName;
					if (DROP[tag]) continue;
					if (!KEEP[tag]) {
						walk(n, dst); /* unwrap */
						continue;
					}
					if (tag === "IMG") {
						var src2 = safeUrl(n.getAttribute("src"));
						if (!src2) {
							var alt = n.getAttribute("alt");
							if (alt) dst.appendChild(document.createTextNode(alt));
							continue;
						}
						var img = document.createElement("img");
						img.src = src2;
						img.alt = n.getAttribute("alt") || "";
						img.className = "emote";
						img.referrerPolicy = "no-referrer";
						img.loading = "lazy";
						dst.appendChild(img);
						continue;
					}
					var el = document.createElement(tag);
					walk(n, el);
					dst.appendChild(el);
				}
			}
		})(doc.body, target);
	}

	function text(value) {
		return typeof value === "string" ? value : value == null ? "" : String(value);
	}

	function badgeNodes(badges) {
		var out = [];
		if (!badges) return out;
		var list = Array.isArray(badges) ? badges : [badges];
		for (var i = 0; i < list.length && out.length < 6; i++) {
			var b = list[i];
			if (typeof b === "string") {
				var u = safeUrl(b);
				if (u) {
					var img = document.createElement("img");
					img.className = "badge";
					img.src = u;
					img.referrerPolicy = "no-referrer";
					out.push(img);
				}
			} else if (b && typeof b === "object") {
				if (b.type === "text" && b.text) {
					var span = document.createElement("span");
					span.className = "badge-text badge-" + text(b.key).replace(/[^a-z0-9_-]/gi, "");
					span.textContent = text(b.text).slice(0, 16);
					out.push(span);
				} else if (b.src || b.url) {
					var u2 = safeUrl(b.src || b.url);
					if (u2) {
						var img2 = document.createElement("img");
						img2.className = "badge";
						img2.src = u2;
						img2.referrerPolicy = "no-referrer";
						out.push(img2);
					}
				}
			}
		}
		return out;
	}

	/* Builds one message element. opts: {avatars, icons, badges, time} */
	function renderMessage(env, opts) {
		var m = env.m || {};
		var p = platform(env.platform);
		var row = document.createElement("div");
		row.className = "msg";
		row.dataset.source = env.sourceId || "";
		row.dataset.platform = env.platform || "";
		if (m.meta && m.meta.messageId != null) row.dataset.mid = String(m.meta.messageId);
		if (m.id != null && m.id !== "") row.dataset.id = String(m.id);
		if (m.userid != null && m.userid !== "") row.dataset.uid = String(m.userid);
		if (m.hasDonation) row.classList.add("donation");
		if (m.membership) row.classList.add("member");
		if (m.event) row.classList.add("event");

		if (opts.avatars) {
			var av = safeUrl(m.chatimg);
			var avatar = document.createElement(av ? "img" : "div");
			avatar.className = "avatar";
			if (av) {
				avatar.src = av;
				avatar.referrerPolicy = "no-referrer";
				avatar.onerror = function () { this.style.visibility = "hidden"; };
			} else {
				avatar.textContent = (text(m.chatname).trim()[0] || "?").toUpperCase();
				avatar.style.background = p.color;
				avatar.style.color = p.dark ? "#111" : "#fff";
			}
			row.appendChild(avatar);
		}

		var body = document.createElement("div");
		body.className = "body";
		var head = document.createElement("div");
		head.className = "head";

		if (opts.icons) {
			var tag = document.createElement("span");
			tag.className = "ptag";
			tag.textContent = p.tag;
			tag.title = (env.label ? env.label + " — " : "") + p.name;
			tag.style.background = p.color;
			tag.style.color = p.dark ? "#111" : "#fff";
			head.appendChild(tag);
		}
		if (opts.badges) badgeNodes(m.chatbadges).forEach(function (b) { head.appendChild(b); });

		if (m.chatname) {
			var name = document.createElement("span");
			name.className = "name";
			name.textContent = text(m.chatname).slice(0, 80);
			var color = text(m.nameColor);
			if (/^(#[0-9a-f]{3,8}|rgba?\([\d\s.,%]+\)|hsla?\([\d\s.,%deg]+\))$/i.test(color)) name.style.color = color;
			head.appendChild(name);
		}
		if (m.hasDonation) {
			var don = document.createElement("span");
			don.className = "donation-amount";
			don.textContent = text(m.hasDonation).slice(0, 40);
			head.appendChild(don);
		}
		if (opts.time) {
			var t = document.createElement("span");
			t.className = "time";
			var d = new Date(env.ts || Date.now());
			t.textContent = ("0" + d.getHours()).slice(-2) + ":" + ("0" + d.getMinutes()).slice(-2);
			head.appendChild(t);
		}
		body.appendChild(head);

		var content = document.createElement("div");
		content.className = "content";
		if (m.textonly) content.textContent = text(m.chatmessage);
		else sanitizeInto(content, text(m.chatmessage));
		var contentImg = safeUrl(m.contentimg);
		if (contentImg) {
			var ci = document.createElement("img");
			ci.className = "content-img";
			ci.src = contentImg;
			ci.referrerPolicy = "no-referrer";
			content.appendChild(ci);
		}
		body.appendChild(content);
		row.appendChild(body);
		return row;
	}

	/* Should this envelope be shown at all? (skips viewer-count pings and empty rows) */
	function displayable(env, showEvents) {
		var m = env && env.m;
		if (!m || typeof m !== "object") return false;
		if (m.event && !showEvents) return false;
		var hasText = text(m.chatmessage).trim() !== "" || !!m.contentimg || !!m.hasDonation;
		if (!hasText) return false;
		if (!m.chatname && !m.event) return false;
		return true;
	}

	/* Removes rows targeted by a delete envelope. */
	function applyDelete(container, env) {
		var d = env.d || {};
		var sel = [];
		var src = '[data-source="' + CSS.escape(env.sourceId || "") + '"]';
		if (d.meta && d.meta.messageId != null) sel.push(src + '[data-mid="' + CSS.escape(String(d.meta.messageId)) + '"]');
		if (d.id != null && d.id !== "") sel.push(src + '[data-id="' + CSS.escape(String(d.id)) + '"]');
		if (d.userid != null && d.userid !== "") sel.push(src + '[data-uid="' + CSS.escape(String(d.userid)) + '"]');
		if (!sel.length) return;
		container.querySelectorAll(sel.join(",")).forEach(function (el) { el.remove(); });
	}

	/* WebSocket connection to the plugin with automatic reconnect. */
	function connect(handlers) {
		var ws;
		var delay = 500;
		function open() {
			ws = new WebSocket((location.protocol === "https:" ? "wss://" : "ws://") + location.host + "/ws");
			ws.onopen = function () {
				delay = 500;
				ws.send(JSON.stringify({ t: "hello" }));
				if (handlers.onOpen) handlers.onOpen();
			};
			ws.onmessage = function (e) {
				var data;
				try { data = JSON.parse(e.data); } catch (err) { return; }
				if (handlers.onMessage) handlers.onMessage(data);
			};
			ws.onclose = function () {
				if (handlers.onClose) handlers.onClose();
				setTimeout(open, delay);
				delay = Math.min(delay * 2, 5000);
			};
		}
		open();
		return {
			send: function (obj) {
				if (ws && ws.readyState === 1) ws.send(JSON.stringify(obj));
			}
		};
	}

	function params() {
		var q = new URLSearchParams(location.search);
		return {
			str: function (k, d) { return q.has(k) ? q.get(k) : d; },
			num: function (k, d) { var v = parseFloat(q.get(k)); return isFinite(v) ? v : d; },
			bool: function (k, d) { return q.has(k) ? !/^(0|false|no|off)$/i.test(q.get(k)) : d; }
		};
	}


	/* Platform icon: the site's favicon, with the colored tag as fallback when it cannot load. */
	function platformIcon(id, size) {
		var p = platform(id);
		var box = document.createElement("span");
		box.className = "picon";
		box.style.width = box.style.height = size + "px";
		var fallback = function () {
			box.textContent = p.tag.slice(0, 2);
			box.classList.add("picon-tag");
			box.style.fontSize = Math.max(7, Math.round(size * 0.45)) + "px";
			box.style.background = p.color;
			box.style.color = p.dark ? "#111" : "#fff";
		};
		if (!p.domain) { fallback(); return box; }
		var img = document.createElement("img");
		img.src = "https://www.google.com/s2/favicons?sz=64&domain=" + encodeURIComponent(p.domain);
		img.alt = p.name;
		img.referrerPolicy = "no-referrer";
		img.onerror = function () { img.remove(); fallback(); };
		box.appendChild(img);
		return box;
	}

	function formatCount(n) {
		if (n == null || !isFinite(n)) return "\u2014";
		var short = function (v, digits) { return v.toFixed(digits).replace(/\.0$/, "").replace(".", ","); };
		if (n >= 1e6) return short(n / 1e6, n >= 1e7 ? 0 : 1) + " mi";
		if (n >= 1e4) return short(n / 1e3, n >= 1e5 ? 0 : 1) + " mil";
		return n.toLocaleString("pt-BR");
	}

	/*
	 * Twitch has no browser tab (its chat is read natively), so its viewer
	 * count comes from Twitch's public GraphQL endpoint, queried by the page
	 * and reported to the plugin. Pages that call this share the work.
	 */
	var twitchTimer = null;
	function trackTwitchViewers(getSources, conn) {
		if (twitchTimer) return;
		var run = function () {
			var list = (getSources() || []).filter(function (s) { return s.platform === "twitch" && s.native && s.login; });
			list.forEach(function (s) {
				fetch("https://gql.twitch.tv/gql", {
					method: "POST",
					headers: { "Client-Id": "kimne78kx3ncx6brgo4mv6wki5h1ko", "Content-Type": "text/plain;charset=UTF-8" },
					body: JSON.stringify({ query: 'query{user(login:"' + s.login.replace(/[^a-z0-9_]/gi, "") + '"){stream{viewersCount}}}' })
				}).then(function (r) { return r.json(); }).then(function (d) {
					var stream = d && d.data && d.data.user && d.data.user.stream;
					conn.send({ t: "viewers", sourceId: s.id, n: stream ? stream.viewersCount || 0 : 0 });
				}).catch(function () {});
			});
		};
		setTimeout(run, 2000);
		twitchTimer = setInterval(run, 60000);
	}


	/* Groups SSN-shaped events into the categories shown in the activity dock. */
	var ACTIVITY = {
		donation: { label: "Doações", icon: "\uD83D\uDCB0", color: "#ffc83c", verb: "enviou uma doação" },
		sub: { label: "Inscrições e membros", icon: "\u2B50", color: "#3ddc84", verb: "se inscreveu" },
		follow: { label: "Seguidores", icon: "\u2795", color: "#5b8cff", verb: "começou a seguir" },
		raid: { label: "Raids e hosts", icon: "\uD83D\uDE80", color: "#ff7ab6", verb: "trouxe uma raid" },
		other: { label: "Outros (curtidas, compartilhamentos…)", icon: "\u2728", color: "#b38cff", verb: "" }
	};
	function activityKind(env) {
		var m = (env && env.m) || {};
		var ev = String(m.event || "").toLowerCase();
		if (ev === "viewer_update") return null;
		if (!ev && !m.hasDonation && !m.membership) return null;
		if (/raid|host/.test(ev)) return "raid";
		if (/follow/.test(ev)) return "follow";
		if (m.hasDonation || /donat|tip|bits|cheer|superchat|super_chat|supersticker|stars|coins|kicks|gift(?!edsub|ed_sub|sub)/.test(ev) && !/sub|member/.test(ev)) return "donation";
		if (m.membership || /sub|member|sponsor/.test(ev)) return "sub";
		return "other";
	}

	/* A−/A+ font size remembered per page. */
	function fontSizer(storageKey, min, max, initial, apply) {
		var size = initial;
		try { var saved = parseInt(localStorage.getItem(storageKey), 10); if (saved >= min && saved <= max) size = saved; } catch (e) {}
		apply(size);
		return function (delta) {
			size = Math.max(min, Math.min(max, size + delta));
			try { localStorage.setItem(storageKey, String(size)); } catch (e) {}
			apply(size);
			return size;
		};
	}

	global.UC = {
		platform: platform,
		renderMessage: renderMessage,
		displayable: displayable,
		applyDelete: applyDelete,
		sanitizeInto: sanitizeInto,
		connect: connect,
		params: params,
		platformIcon: platformIcon,
		formatCount: formatCount,
		trackTwitchViewers: trackTwitchViewers,
		fontSizer: fontSizer,
		ACTIVITY: ACTIVITY,
		activityKind: activityKind
	};
})(window);
