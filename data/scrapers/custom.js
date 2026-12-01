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
	if (!cfg.row) {
		console.warn("[unified-chat] custom source has no row selector");
		return;
	}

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

	function readRow(row) {
		var nameEl = q(row, cfg.name);
		var textEl = q(row, cfg.text) || (cfg.text ? null : row);
		if (!textEl) return null;
		var name = nameEl ? nameEl.textContent.trim().replace(/:\s*$/, "") : "";
		var html = toHtml(textEl).replace(/\s+/g, " ").trim();
		if (!html) return null;
		if (nameEl && textEl === row && name) {
			/* The body includes the author name: drop it from the front. */
			var escName = escapeHtml(name);
			if (html.indexOf(escName) === 0) html = html.slice(escName.length).replace(/^[:\s]+/, "");
		}
		var avatarEl = q(row, cfg.avatar);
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
		try { return document.querySelectorAll(cfg.row); } catch (e) { return []; }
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
		markExisting();
		new MutationObserver(function () {
			if (!pending) pending = setTimeout(scan, 100);
		}).observe(document.body, { childList: true, subtree: true, characterData: true });
	}

	if (document.body) start();
	else document.addEventListener("DOMContentLoaded", start);
})();
