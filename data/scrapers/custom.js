/*
 * Chat Unificado - "Personalizado" reader.
 *
 * Reads any chat page from four CSS selectors configured in the plugin:
 *   row    - one element per chat message (required)
 *   name   - author name inside the row
 *   text   - message body inside the row (defaults to the whole row)
 *   avatar - <img> inside the row
 * Messages already on the page when it loads are treated as history and skipped.
 */
(function () {
	"use strict";
	if (window.__OCU_CUSTOM_ACTIVE) return;
	window.__OCU_CUSTOM_ACTIVE = true;

	var cfg = (window.__OCU_CFG && window.__OCU_CFG.custom) || {};
	var SEEN = "data-ocu-seen";
	var AUTO = !cfg.row; /* no selectors: find the chat list on our own */

	function safeUrl(value) {
		try {
			var url = new URL(value, location.href);
			return /^https?:$/.test(url.protocol) ? url.href : "";
		} catch (e) {
			return "";
		}
	}

	function escapeHtml(s) {
		return String(s || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
	}

	/* Text plus inline images (emotes); everything else is flattened to text. */
	function toHtml(node) {
		if (node.nodeType === 3) return escapeHtml(node.textContent);
		if (node.nodeType !== 1 || /^(SCRIPT|STYLE|BUTTON|SVG|svg)$/.test(node.nodeName)) return "";
		if (node.nodeName === "IMG") {
			var src = safeUrl(node.getAttribute("src") || "");
			var alt = node.getAttribute("alt") || "";
			return src ? '<img src="' + escapeHtml(src) + '" alt="' + escapeHtml(alt) + '">' : escapeHtml(alt);
		}
		var out = "";
		for (var i = 0; i < node.childNodes.length; i++) out += toHtml(node.childNodes[i]);
		return out;
	}

	function q(row, selector) {
		if (!selector) return null;
		try { return row.querySelector(selector); } catch (e) { return null; }
	}

	var NAME_HINT = /(author|user-?name|username|display-?name|nick|sender|chat-?name|\bname\b|\buser\b)/i;
	var TEXT_HINT = /(message|msg|text|content|body|comment)/i;
	var AVATAR_HINT = /(avatar|profile|pfp|user-?image|photo)/i;

	function hint(el) {
		return (el.className && typeof el.className === "string" ? el.className : "") + " " +
			(el.getAttribute("data-testid") || "") + " " + (el.id || "");
	}

	/* Auto mode: the shortest element hinted as a name, the longest hinted as text. */
	function guess(row) {
		var name = null, textEl = null, avatar = null;
		var all = row.querySelectorAll("*");
		for (var i = 0; i < all.length && i < 200; i++) {
			var el = all[i], h = hint(el), t = (el.textContent || "").trim();
			if (!avatar && el.nodeName === "IMG" && (AVATAR_HINT.test(h) || AVATAR_HINT.test(el.alt || ""))) avatar = el;
			if (!t) continue;
			if (NAME_HINT.test(h) && t.length <= 40 && (!name || t.length < name.textContent.trim().length)) name = el;
			else if (TEXT_HINT.test(h) && (!textEl || t.length > textEl.textContent.trim().length)) textEl = el;
		}
		if (textEl && name && (textEl.contains(name) || name.contains(textEl))) textEl = null;
		return { name: name, text: textEl, avatar: avatar };
	}

	function readRow(row) {
		var g = AUTO ? guess(row) : null;
		var nameEl = AUTO ? g.name : q(row, cfg.name);
		var textEl = AUTO ? (g.text || row) : (q(row, cfg.text) || (cfg.text ? null : row));
		if (!textEl) return null;
		var name = nameEl ? nameEl.textContent.trim().replace(/:\s*$/, "") : "";
		var html = toHtml(textEl).replace(/\s+/g, " ").trim();
		if (!html) return null;
		if (nameEl && textEl === row && name) {
			/* The body includes the author name: drop it from the front. */
			var escName = escapeHtml(name);
			if (html.indexOf(escName) === 0) html = html.slice(escName.length).replace(/^[:\s]+/, "");
		}
		if (!name) {
			/* "Nome: mensagem" written as plain text. */
			var m = (row.textContent || "").trim().match(/^([^:\n]{1,30}):\s+([\s\S]+)$/);
			if (m) {
				name = m[1].trim();
				var escPrefix = escapeHtml(m[1]);
				var at = html.indexOf(escPrefix);
				html = at === 0 ? html.slice(escPrefix.length).replace(/^[:\s]+/, "") : html;
			}
		}
		if (!name) name = "\u2014";
		var avatarEl = AUTO ? g.avatar : q(row, cfg.avatar);
		return {
			chatname: name,
			chatmessage: html,
			chatimg: avatarEl ? safeUrl(avatarEl.getAttribute("src") || "") : "",
			nameColor: nameEl ? getComputedStyle(nameEl).color : "",
			chatbadges: "",
			hasDonation: "",
			membership: "",
			textonly: false,
			type: "custom"
		};
	}

	function rows() {
		if (AUTO) return chatList ? chatList.children : [];
		try { return document.querySelectorAll(cfg.row); } catch (e) { return []; }
	}

	/*
	 * Auto mode: the chat list is the element that keeps receiving new
	 * children with the same shape. Nothing is sent until it is found, and the
	 * rows already there at that moment count as history.
	 */
	var chatList = null;
	var growth = typeof WeakMap === "function" ? new WeakMap() : null;
	function shape(el) {
		return el.nodeName + "." + (typeof el.className === "string" ? el.className.split(/\s+/).slice(0, 2).join(".") : "");
	}
	function learn(mutations) {
		if (chatList || !growth) return;
		for (var i = 0; i < mutations.length; i++) {
			var mu = mutations[i];
			for (var k = 0; k < mu.addedNodes.length; k++) {
				var n = mu.addedNodes[k];
				if (n.nodeType !== 1 || /^(SCRIPT|STYLE|LINK|META|IFRAME)$/.test(n.nodeName)) continue;
				var t = (n.textContent || "").trim();
				if (!t || t.length > 2000) continue;
				var parent = n.parentElement;
				if (!parent || parent === document.body) continue;
				var g = growth.get(parent) || { count: 0, shape: shape(n) };
				if (g.shape === shape(n)) g.count++;
				growth.set(parent, g);
				if (g.count >= 3) {
					chatList = parent;
					console.info("[fbt-multichat] personalizado: lista do chat encontrada", parent);
					markExisting();
					return;
				}
			}
		}
	}

	function markExisting() {
		var list = rows();
		for (var i = 0; i < list.length; i++) list[i].setAttribute(SEEN, "1");
	}

	var pending = null;
	function scan() {
		pending = null;
		var list = rows();
		for (var i = 0; i < list.length; i++) {
			var row = list[i];
			if (row.hasAttribute(SEEN)) continue;
			var msg = readRow(row);
			if (!msg) continue; /* still rendering: try again on the next mutation */
			row.setAttribute(SEEN, "1");
			chrome.runtime.sendMessage(chrome.runtime.id, { message: msg }, function () {});
		}
	}

	function start() {
		if (!AUTO) markExisting();
		new MutationObserver(function (mutations) {
			if (AUTO && !chatList) return learn(mutations);
			if (!pending) pending = setTimeout(scan, 100);
		}).observe(document.body, { childList: true, subtree: true, characterData: true });
		/* Hidden pages throttle timers; the bridge clock also triggers a scan. */
		(window.__OCU_TICKS = window.__OCU_TICKS || []).push(function () { if (!AUTO || chatList) scan(); });
	}

	if (document.body) start();
	else document.addEventListener("DOMContentLoaded", start);
})();
