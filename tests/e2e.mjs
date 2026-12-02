import { chromium } from 'playwright';
import { spawn } from 'node:child_process';
import fs from 'node:fs';

const ROOT = new URL('../data', import.meta.url).pathname;
const BASE = 'http://127.0.0.1:18766';
const harness = spawn(process.env.HARNESS || './build/e2e_harness', [ROOT + '/web'], { stdio: ['pipe', 'pipe', 'inherit'] });
let hout = ''; harness.stdout.on('data', d => { hout += d; });
const wait = ms => new Promise(r => setTimeout(r, ms));
while (!hout.includes('READY')) await wait(50);
let failures = 0;
const check = (cond, msg) => { console.log((cond ? 'ok   ' : 'FAIL ') + msg); if (!cond) failures++; };

// Same composition as Controller::buildCollectorScript
function collectorScript(sourceId, platform, files, url, custom, extra) {
  const cfg = Object.assign({ sourceId, platform, url, custom: custom || { row: '', name: '', text: '', avatar: '' } }, extra || {});
  let s = 'window.__OCU_CFG=' + JSON.stringify(cfg) + ';\n' + fs.readFileSync(ROOT + '/scrapers/bridge.js', 'utf8');
  for (const entry of files) {
    const lazy = entry.startsWith('lazy:');
    const f = lazy ? entry.slice(5) : entry;
    const body = fs.readFileSync(ROOT + '/scrapers/' + f, 'utf8');
    if (lazy) s += '\n;(window.__OCU_LAZY=window.__OCU_LAZY||[]).push(function(){try{\n' + body + '\n}catch(e){}});\n';
    else s += '\n;try{\n' + body + '\n}catch(e){console.error("[unified-chat] ' + f + '",e)}\n';
  }
  return s;
}
// Records every title value, like QCefWidget::titleChanged does.
const TITLE_SPY = `window.__titles=[];new MutationObserver(rs=>{for(const r of rs){for(const n of r.addedNodes){const t=n.nodeType===3?n.nodeValue:(n.nodeName==='TITLE'?n.textContent:null);if(t!=null)window.__titles.push(t);}}}).observe(document.documentElement,{subtree:true,childList:true});`;

const browser = await chromium.launch({ executablePath: process.env.CHROME || undefined, args: ['--no-sandbox'] });
const ctx = await browser.newContext({ viewport: { width: 460, height: 640 } });
const errors = [];

// Fake platform pages
await ctx.route('https://steamcommunity.com/**', async route => {
  const u = route.request().url();
  if (u.includes('/broadcast/chatonly/')) return route.fulfill({ contentType: 'text/html', body: '<html><head><title>Steam</title></head><body><iframe id="ChatOnly" src="https://steamcommunity.com/chatframe"></iframe></body></html>' });
  if (u.includes('/chatframe')) return route.fulfill({ contentType: 'text/html', body: '<html><body><div id="ChatMessages"><div class="msg"><span class="ChatName">Antigo</span><span class="tmplChatMessage">mensagem antiga</span></div></div></body></html>' });
  return route.fulfill({ status: 404, body: '' });
});
await ctx.route('https://gosh.com/**', route => route.fulfill({ contentType: 'text/html', body:
  '<html><head><title>Gosh</title></head><body><div class="pc-chat-panel-main" style="height:300px;overflow:auto"><div data-index="0"><div class="chat-message-container"><span class="chat-message-author"><span aria-haspopup="dialog" style="color:rgb(255,120,0)">Velho</span></span><span class="chat-message-body">histórico</span></div></div></div></body></html>' }));

const pumps = [];
async function openCollector(sourceId, platform, files, url, custom, extra) {
  const p = await ctx.newPage();
  p.on('pageerror', e => errors.push(sourceId + ': ' + e.message));
  await p.goto(url);
  await p.evaluate(TITLE_SPY);
  await p.evaluate(collectorScript(sourceId, platform, files, url, custom, extra)); // = OnLoadEnd ExecuteJavaScript
  pumps.push(setInterval(async () => {
    try {
      const titles = await p.evaluate(() => window.__titles.splice(0));
      for (const t of titles) harness.stdin.write(sourceId + '\t' + t + '\n');
    } catch {}
  }, 100));
  return p;
}

// Viewers
const dock = await ctx.newPage();
dock.on('pageerror', e => errors.push('dock: ' + e.message));
await dock.goto(BASE + '/dock.html');
const overlay = await ctx.newPage();
overlay.on('pageerror', e => errors.push('overlay: ' + e.message));
await overlay.setViewportSize({ width: 520, height: 700 });
await overlay.setContent(`<body style="margin:0;background:linear-gradient(135deg,#3a6186,#89253e)"><div style="display:flex;gap:10px;padding:10px">
  <iframe id=a src="${BASE}/overlay.html?style=bubble&font=18&max=8" style="width:245px;height:680px;border:1px dashed #fff8" allowtransparency></iframe>
  <iframe id=b src="${BASE}/overlay.html?style=clean&font=18&max=8" style="width:245px;height:680px;border:1px dashed #fff8" allowtransparency></iframe></div></body>`);
await wait(800);
check(await dock.locator('.chip').count() === 6, 'dock tem as 6 fontes no menu');
check(!(await dock.locator('#chips').isVisible()), 'menu das plataformas começa escondido');
check(await dock.locator('#strip .mini').count() === 6 && await dock.locator('#strip').isVisible(), 'faixa compacta mostra as 6 plataformas com o menu fechado');
check(await dock.locator('#strip .mini .picon').count() === 6 && await dock.locator('#strip .mini .dot').count() === 6, 'faixa: logo e bolinha de cada plataforma');

const steam = await openCollector('steam1', 'steam', ['ssn/steam.js'], 'https://steamcommunity.com/broadcast/chatonly/76561197960287930');
const gosh = await openCollector('gosh1', 'gosh', ['ssn/gosh.js'], 'https://gosh.com/canal');
await wait(4000); // steam reader arms its observer after ~3 s

const addSteam = (name, html) => steam.evaluate(([n, h]) => {
  const d = document.getElementById('ChatOnly').contentDocument;
  const row = d.createElement('div'); row.className = 'msg';
  row.innerHTML = '<span class="ChatName"></span><span class="tmplChatMessage"></span>';
  row.querySelector('.ChatName').textContent = n; row.querySelector('.tmplChatMessage').innerHTML = h;
  d.getElementById('ChatMessages').appendChild(row);
}, [name, html]);
const addGosh = (i, name, text) => gosh.evaluate(([i, n, t]) => {
  const c = document.querySelector('.pc-chat-panel-main');
  const w = document.createElement('div'); w.setAttribute('data-index', String(i));
  w.innerHTML = '<div class="chat-message-container"><span class="chat-message-author"><span aria-haspopup="dialog"></span></span><span class="chat-message-body"></span></div>';
  w.querySelector('[aria-haspopup]').textContent = n; w.querySelector('[aria-haspopup]').style.color = 'rgb(80,200,255)';
  w.querySelector('.chat-message-body').textContent = t; c.appendChild(w);
}, [i, name, text]);

await addSteam('Textão', 'A'.repeat(5000)); // > 1 title chunk
await wait(300);
await addSteam('João Ação', 'Olá pessoal! 🎮 <b>bold</b><img src="x" onerror="window.__pwned=1"><script>window.__pwned=2</script>');
await addGosh(1, 'Maria', 'Boa live! Tudo certo por aqui 👋');
harness.stdin.write('twitch {"chatname":"Gaules","chatmessage":"Bom dia tribo <img class=\\"emote\\" src=\\"https://static-cdn.jtvnw.net/emoticons/v2/25/default/dark/2.0\\" alt=\\"Kappa\\">","nameColor":"#1E90FF","chatbadges":[{"type":"text","text":"Streamer","key":"broadcaster"}],"type":"twitch","id":"tw-1","userid":"9"}\n');
harness.stdin.write('twitch {"chatname":"Fã","chatmessage":"Inscrito há 12 meses!","hasDonation":"500 bits","nameColor":"#FF69B4","chatbadges":[{"type":"text","text":"Sub","key":"subscriber"}],"type":"twitch","id":"tw-2","userid":"10"}\n');
await addGosh(2, 'Pedro', 'Saudações do Kick… digo, do Gosh 😄');
await wait(2500);

const dockNames = await dock.locator('.msg .name').allTextContents();
console.log('dock:', dockNames.join(' | '));
const clamp = await overlay.frameLocator('#a').locator('.msg .content').first().evaluate(e => e.getBoundingClientRect().height);
check(clamp < 18*1.3*6+5, 'mensagem longa limitada a 6 linhas no overlay (' + Math.round(clamp) + 'px)');
check(dockNames.includes('João Ação') && dockNames.includes('Maria') && dockNames.includes('Pedro'), 'mensagens de Steam e Gosh chegaram ao dock pelo título');
check(!dockNames.includes('Antigo') && !dockNames.includes('Velho'), 'histórico antigo da página não foi reenviado');
check(dockNames.includes('Gaules') && dockNames.includes('Fã'), 'mensagens da Twitch nativa chegaram');
const longLen = await dock.evaluate(() => [...document.querySelectorAll('.msg')].find(m => m.querySelector('.name')?.textContent === 'Textão')?.querySelector('.content').textContent.trim().length);
check(longLen === 5000, 'mensagem grande dividida em vários títulos e remontada (' + longLen + ' chars)');
check(/INGEST steam1 \d{4,}/.test(hout), 'harness recebeu payload grande');
const pwned = await dock.evaluate(() => window.__pwned || 0);
const scripts = await dock.evaluate(() => document.querySelectorAll('#list script, #list [onerror]').length);
check(pwned === 0 && scripts === 0, 'HTML do chat sanitizado (sem script/onerror)');
check(await dock.locator('.msg.donation').count() === 1, 'doação destacada');
const fa = overlay.frameLocator('#a'), fb = overlay.frameLocator('#b');
check(await fa.locator('.msg').count() === 6 && await fb.locator('.msg').count() === 6, 'overlays (com e sem fundo) mostram as 6 mensagens');
const bodyBg = await fb.locator('body').evaluate(b => getComputedStyle(b).backgroundColor);
const msgBg = await fb.locator('.msg').first().evaluate(b => getComputedStyle(b).backgroundColor);
check(bodyBg === 'rgba(0, 0, 0, 0)' && msgBg === 'rgba(0, 0, 0, 0)', 'overlay "sem fundo" é transparente');
const states = await dock.locator('.chip').evaluateAll(cs => cs.map(c => c.dataset.state).join(','));
check(states.startsWith('live,live,live'), 'estado das fontes: ' + states);
await dock.click('#menu-btn');
const f0 = await dock.evaluate(() => getComputedStyle(document.querySelector('.msg')).fontSize);
await dock.click('#a-plus'); await dock.click('#a-plus'); await dock.click('#a-plus');
const f1 = await dock.evaluate(() => getComputedStyle(document.querySelector('.msg')).fontSize);
await dock.click('#menu-btn'); // fecha antes de recarregar
check(parseFloat(f1) === parseFloat(f0) + 3, 'A+ aumenta a letra do dock (' + f0 + ' -> ' + f1 + ')');
await dock.reload(); await wait(800);
const f2 = await dock.evaluate(() => getComputedStyle(document.querySelector('.msg')).fontSize);
check(f2 === f1, 'tamanho da letra fica salvo (' + f2 + ')');
check(!(await dock.locator('#chips').isVisible()), 'menu continua fechado depois de recarregar');
await dock.screenshot({ path: 'build/dock.png' });
await dock.click('#menu-btn'); await dock.screenshot({ path: 'build/dock-menu.png' });
check(!(await dock.locator('#strip').isVisible()), 'faixa some com o menu aberto');
await dock.check('#chat-only');
check(!(await dock.locator('#strip').isVisible()) && !(await dock.locator('#menu').isVisible()), '"ocultar tudo menos o chat" esconde faixa e menu');
await dock.mouse.move(5, 300);
await dock.screenshot({ path: 'build/dock-chatonly.png' });
await dock.reload(); await wait(800);
check(!(await dock.locator('#strip').isVisible()), 'modo só chat fica salvo');
await dock.hover('#list'); await dock.click('#menu-btn'); await dock.uncheck('#chat-only'); await dock.click('#menu-btn');
check(await dock.locator('#strip').isVisible(), 'desmarcar volta a mostrar a faixa');

await dock.screenshot({ path: 'build/dock.png' });
await overlay.screenshot({ path: 'build/overlay.png' });

// moderation delete (Twitch CLEARMSG path) and clear button
harness.stdin.write('steam1\tnot-a-relay-title\n');
await wait(200);
check(hout.includes('IGNORED not-a-relay-title'), 'títulos normais da página são ignorados');
await dock.click('#menu-btn');
check(await dock.locator('#chips').isVisible(), 'menu abre ao clicar no botão');
await dock.click('#btn-clear');
await wait(400);
check(await dock.locator('.msg').count() === 0 && await fa.locator('.msg').count() === 0, 'botão limpar limpa dock e overlay');
await dock.click('#btn-conn'); await dock.click('#btn-settings');
await wait(300);
check(hout.includes('CMD openConnections') && hout.includes('CMD settings'), 'botões do dock chegam ao plugin');

// ---- Personalizado
await ctx.route('https://exemplo.test/**', r => r.fulfill({ contentType: 'text/html', body: '<html><body><ul id=c><li class=row><b class=who>Antiga</b> <span class=txt>velha</span></li></ul></body></html>' }));
const cu = await openCollector('cu1', 'custom', ['custom.js'], 'https://exemplo.test/chat', { row: 'li.row', name: '.who', text: '.txt', avatar: 'img.av' });
await cu.evaluate(() => { const li = document.createElement('li'); li.className = 'row'; li.innerHTML = '<img class=av src="https://exemplo.test/a.png"><b class=who>Visitante</b> <span class=txt>Oi do meu site <img src="https://exemplo.test/e.png" alt=":)"> <a href="javascript:alert(1)">link</a></span>'; document.getElementById('c').appendChild(li); });
await wait(1200);
const cuRow = dock.locator('.msg[data-source="cu1"]');
check(await cuRow.count() === 1, 'leitor personalizado captou só a mensagem nova');
check((await cuRow.locator('.name').textContent()) === 'Visitante' && (await cuRow.locator('.content').textContent()).includes('Oi do meu site'), 'personalizado: nome e texto corretos');
check(await cuRow.locator('img.avatar').count() === 1 && await cuRow.locator('.content a').count() === 0, 'personalizado: avatar ok e link removido');

// ---- YouTube: página de vídeo redireciona para o chat popout
await ctx.route('https://www.youtube.com/**', r => {
  const u = r.request().url();
  if (u.includes('/@Fabetatestes-c3n/live')) return r.fulfill({ contentType: 'text/html', body: '<html><head><title>Live</title><link rel="canonical" href="https://www.youtube.com/watch?v=Ab3_dE-fGhI"></head><body>live</body></html>' });
  if (u.includes('/@semlive/live')) return r.fulfill({ contentType: 'text/html', body: '<html><head><title>Canal</title><link rel="canonical" href="https://www.youtube.com/channel/UCxyz"></head><body>canal</body></html>' });
  return r.fulfill({ contentType: 'text/html', body: '<html><head><title>YT</title></head><body>yt</body></html>' });
});
const yt = await ctx.newPage();
await yt.goto('https://www.youtube.com/watch?v=dQw4w9WgXcQ');
await yt.evaluate(collectorScript('yt1', 'youtube', [], 'https://www.youtube.com/@x/live'));
await yt.waitForURL(/live_chat/, { timeout: 5000 }).catch(() => {});
check(yt.url() === 'https://www.youtube.com/live_chat?is_popout=1&v=dQw4w9WgXcQ', 'YouTube: vídeo ao vivo redireciona para o chat popout');
const ytc = await ctx.newPage();
await ytc.goto('https://www.youtube.com/@Fabetatestes-c3n/live');
await ytc.evaluate(collectorScript('yt1', 'youtube', [], 'https://www.youtube.com/@Fabetatestes-c3n/live'));
await ytc.waitForURL(/live_chat/, { timeout: 5000 }).catch(() => {});
check(ytc.url() === 'https://www.youtube.com/live_chat?is_popout=1&v=Ab3_dE-fGhI', 'YouTube: @canal/live ao vivo (endereço não muda) -> acha o vídeo e abre o chat');
const ytn = await ctx.newPage();
await ytn.goto('https://www.youtube.com/@semlive/live');
await ytn.evaluate(collectorScript('yt1', 'youtube', [], 'https://www.youtube.com/@semlive/live'));
await wait(800);
check(ytn.url() === 'https://www.youtube.com/@semlive/live', 'YouTube: canal sem live fica aguardando (não abre live errada)');

// ---- Kick via Pusher (simulado)
const kickSubs = [];
let kcacheApiOk = true;
let kickSocket = null;
await ctx.route('https://kick.com/**', r => {
  const u = r.request().url();
  if (/\/api\/v[12]\/channels\/(kpage|kfail|kman)/.test(u)) return r.fulfill({ status: 403, body: 'cloudflare' });
  if (u.includes('/api/v2/channels/kcache')) return kcacheApiOk ? r.fulfill({ contentType: 'application/json', body: JSON.stringify({ id: 5, chatroom: { id: 888 }, livestream: null }) }) : r.fulfill({ status: 403, body: 'cf' });
  if (u.includes('/popout/kpage/')) return r.fulfill({ contentType: 'text/html', body: '<html><head><title>Kick</title></head><body><script>self.__next_f=self.__next_f||[];self.__next_f.push([1,"{\\"chatroom\\":{\\"id\\":777,\\"slow_mode\\":false}}"])</script></body></html>' });
  if (u.includes('/api/v2/channels/canalkick')) return r.fulfill({ contentType: 'application/json', body: JSON.stringify({ id: 999, slug: 'canalkick', chatroom: { id: 123 }, livestream: { is_live: true, viewer_count: 4321 } }) });
  return r.fulfill({ contentType: 'text/html', body: '<html><head><title>Kick</title></head><body>popout</body></html>' });
});
await ctx.routeWebSocket(/ws-us2\.pusher\.com/, ws => {
  kickSocket = ws;
  ws.onMessage(m => { const d = JSON.parse(m); if (d.event === 'pusher:subscribe') kickSubs.push(d.data.channel); });
  ws.send(JSON.stringify({ event: 'pusher:connection_established', data: JSON.stringify({ socket_id: '1.2', activity_timeout: 120 }) }));
});
const kickPage = await openCollector('ki1', 'kick', ['kick-ws.js'], 'https://kick.com/popout/canalkick/chat');
await wait(1500);
check(kickSubs.includes('chatrooms.123.v2'), 'Kick: inscreveu no chat certo (' + kickSubs.join(', ') + ')');
const kmsg = (id, user, content, extra) => JSON.stringify({ event: 'App\\Events\\ChatMessageEvent', channel: 'chatrooms.123.v2', data: JSON.stringify(Object.assign({ id, chatroom_id: 123, content, type: 'message', sender: { id: 55, username: user, slug: user.toLowerCase(), identity: { color: '#75FD46', badges: [{ type: 'subscriber', text: 'Subscriber', count: 3 }, { type: 'moderator', text: 'Moderator' }] } } }, extra || {})) });
kickSocket.send(kmsg('k-1', 'KickFan', 'salve [emote:37226:KEKW] galera <b>'));
kickSocket.send(kmsg('k-1', 'KickFan', 'duplicada'));
kickSocket.send(kmsg('k-2', 'Outro', 'resposta', { type: 'reply', metadata: { original_sender: { username: 'KickFan' } } }));
kickSocket.send(JSON.stringify({ event: 'App\\Events\\SubscriptionEvent', channel: 'chatrooms.123.v2', data: JSON.stringify({ chatroom_id: 123, username: 'NovoSub', months: 2 }) }));
kickSocket.send(JSON.stringify({ event: 'pusher:ping', data: {} }));
await wait(1500);
const kRows = dock.locator('.msg[data-source="ki1"]');
check(await kRows.count() === 3, 'Kick: 2 mensagens + 1 inscrição, sem duplicar (' + await kRows.count() + ')');
check(await kRows.first().locator('img.emote[src*="files.kick.com/emotes/37226"]').count() === 1, 'Kick: emote convertido em imagem');
check((await kRows.first().locator('.content').textContent()).includes('<b>'), 'Kick: HTML do usuário aparece como texto');
check(await kRows.first().locator('.badge-moderator').count() === 1, 'Kick: emblemas (mod/sub)');
kickSocket.send(JSON.stringify({ event: 'App\\Events\\MessageDeletedEvent', channel: 'chatrooms.123.v2', data: JSON.stringify({ id: 'x', message: { id: 'k-1' } }) }));
await wait(800);
check(await dock.locator('.msg[data-source="ki1"][data-id="k-1"]').count() === 0, 'Kick: mensagem apagada pela moderação some');
check(await kickPage.evaluate(() => window.__OCU_TICKER instanceof Worker && !window.__OCU_TICKER_FALLBACK), 'relógio em Web Worker ativo na página (mantém a página acordada sem o plugin)');
// Kick derruba a conexão; o próximo tique do relógio (simulado aqui) tem que reconectar
const subsBefore = kickSubs.length;
const oldSocket = kickSocket;
await oldSocket.close({ code: 4200, reason: 'idle' });
await wait(300);
await kickPage.evaluate(() => window.__OCU_PING());
await wait(700);
check(kickSubs.length > subsBefore && kickSocket !== oldSocket, 'Kick: reconecta no tique do relógio após a conexão cair');
kickSocket.send(kmsg('k-3', 'DepoisDaQueda', 'voltei'));
await wait(800);
check(await dock.locator('.msg[data-source="ki1"] .name', { hasText: 'DepoisDaQueda' }).count() === 1, 'Kick: mensagens voltam depois da reconexão');

// ---- dock de Atividades
const act = await ctx.newPage();
act.on('pageerror', e => errors.push('activity: ' + e.message));
await act.setViewportSize({ width: 380, height: 520 });
await act.goto(BASE + '/activity.html');
await wait(1000);
const actNames = await act.locator('.act .name').allTextContents();
console.log('atividades:', actNames.join(' | '));
check(actNames.includes('Fã') && actNames.includes('NovoSub'), 'atividades mostra bits da Twitch e inscrição da Kick');
check(!actNames.includes('Gaules') && !actNames.includes('KickFan'), 'atividades não mostra mensagens comuns');
check(await act.locator('.act[data-kind="donation"]').count() === 1 && await act.locator('.act[data-kind="sub"]').count() === 1, 'atividades classificadas (doação / inscrição)');
check(!(await act.locator('#kinds').isVisible()), 'menu das atividades começa escondido');
kickSocket.send(JSON.stringify({ event: 'App\\Events\\StreamHostEvent', channel: 'chatrooms.123.v2', data: JSON.stringify({ chatroom_id: 123, host_username: 'Raider', number_viewers: 250 }) }));
kickSocket.send(JSON.stringify({ event: 'App\\Events\\KicksGifted', channel: 'chatrooms.123.v2', data: JSON.stringify({ sender: { username: 'Generoso' }, gift: { amount: 100 }, message: 'valeu!' }) }));
kickSocket.send(kmsg('k-9', 'Comum', 'mensagem normal'));
await wait(1200);
check((await act.locator('.act .name').first().textContent()) === 'Generoso', 'atividade nova aparece no topo');
check(await act.locator('.act[data-kind="raid"]').count() === 1 && await act.locator('.act[data-kind="donation"]').count() === 2, 'raid e Kicks entram nas categorias certas');
await act.screenshot({ path: 'build/activity.png' });
await act.click('#menu-btn');
await act.locator('.kind-toggle', { hasText: 'Doações' }).click();
check(await act.locator('.act[data-kind="donation"]:visible').count() === 0, 'filtro esconde doações');
await act.locator('.kind-toggle', { hasText: 'Doações' }).click();
const ovAct = await ctx.newPage();
await ovAct.goto(BASE + '/overlay.html?only=activity&max=20');
await wait(800);
kickSocket.send(kmsg('k-10', 'SoChat', 'oi'));
kickSocket.send(JSON.stringify({ event: 'App\\Events\\SubscriptionEvent', channel: 'chatrooms.123.v2', data: JSON.stringify({ chatroom_id: 123, username: 'OutroSub', months: 1 }) }));
await wait(1000);
const ovNames = await ovAct.locator('.msg .name').allTextContents();
check(ovNames.includes('OutroSub') && !ovNames.includes('SoChat'), 'overlay "só atividades" filtra o chat (' + ovNames.join(',') + ')');
await act.click('#btn-clear'); await wait(400);
check(await act.locator('.act').count() === 0 && await dock.locator('.msg[data-source="ki1"]').count() > 0, 'limpar atividades não apaga o chat');

// ---- espectadores: Kick (API) + Twitch (GQL) na página de resumo
await ctx.route('https://gql.twitch.tv/**', r => r.fulfill({ contentType: 'application/json', headers: { 'access-control-allow-origin': '*' }, body: JSON.stringify({ data: { user: { stream: { viewersCount: 15000 } } } }) }));
await ctx.route('https://www.google.com/s2/favicons**', r => r.abort());
const status = await ctx.newPage();
status.on('pageerror', e => errors.push('status: ' + e.message));
await status.setViewportSize({ width: 360, height: 420 });
await status.goto(BASE + '/status.html');
await wait(3500);
const rows = await status.locator('.row').evaluateAll(rs => rs.map(r => r.querySelector('.who').textContent + '=' + r.querySelector('.viewers').textContent));
console.log('resumo:', rows.join(' | '));
check(rows.includes('canalkick=4.321'), 'resumo mostra espectadores da Kick');
check(rows.includes('gaules=15 mil'), 'resumo mostra espectadores da Twitch');
check((await status.locator('#total').textContent()).startsWith('19,3 mil'), 'total de espectadores: ' + await status.locator('#total').textContent());
check(await status.locator('.row .picon').count() === 6, 'cada plataforma tem ícone');
await status.screenshot({ path: 'build/status.png' });

// ---- painel de controle + tamanho da letra dos overlays
const panel = await ctx.newPage();
panel.on('pageerror', e => errors.push('panel: ' + e.message));
await panel.setViewportSize({ width: 280, height: 560 });
await panel.goto(BASE + '/panel.html');
await wait(1500);
check(await panel.locator('.plat').count() === 6 && await panel.locator('.msg').count() === 0, 'painel mostra as plataformas e nenhum chat');
const fontOf = (frame) => overlay.frameLocator(frame).locator('html').evaluate(h => getComputedStyle(h).getPropertyValue('--font').trim());
check((await fontOf('#a')) === '18px', 'overlay com fundo começa com a fonte da URL (18px)');
const bubbleRow = panel.locator('.font-row[data-style="bubble"]');
await bubbleRow.locator('.plus').click(); await wait(200);
await bubbleRow.locator('.plus').click(); await wait(300);
check((await fontOf('#a')) === '22px' && (await fontOf('#b')) === '18px', 'A+ do painel muda só o overlay com fundo, ao vivo (' + await fontOf('#a') + ' / ' + await fontOf('#b') + ')');
await panel.locator('.font-row[data-style="clean"] .minus').click(); await wait(300);
check((await fontOf('#b')) === '19px', 'A− do "sem fundo" muda o overlay sem fundo (' + await fontOf('#b') + ')');
check((await bubbleRow.locator('.val').textContent()) === '22px', 'painel mostra o tamanho atual');
check(hout.includes('CMD overlayFont'), 'plugin é avisado para salvar o tamanho');
const lateOverlay = await ctx.newPage();
await lateOverlay.goto(BASE + '/overlay.html?style=bubble&font=30');
await wait(500);
check((await lateOverlay.locator('html').evaluate(h => getComputedStyle(h).getPropertyValue('--font').trim())) === '22px', 'overlay aberto depois já recebe o tamanho do painel');
await panel.screenshot({ path: 'build/panel.png' });
await panel.click('#font-reset'); await wait(300);
check((await fontOf('#a')) === '18px' && (await fontOf('#b')) === '18px', 'voltar ao padrão restaura a fonte da URL');

// ---- Kick: caminhos alternativos para achar a sala
const kp = await openCollector('ki1', 'kick', ['kick-ws.js', 'lazy:ssn/kick.js'], 'https://kick.com/popout/kpage/chat');
await wait(1500);
check(kickSubs.includes('chatrooms.777.v2'), 'Kick: API bloqueada -> acha a sala no código da página');
const km = await openCollector('ki1', 'kick', ['kick-ws.js', 'lazy:ssn/kick.js'], 'https://kick.com/popout/kman/chat#room=555');
await wait(1200);
check(kickSubs.includes('chatrooms.555.v2'), 'Kick: sala informada à mão (canal#555)');
const kc = await openCollector('ki1', 'kick', ['kick-ws.js'], 'https://kick.com/popout/kcache/chat');
await wait(1200);
kcacheApiOk = false;
const before888 = kickSubs.filter(x => x === 'chatrooms.888.v2').length;
await kc.reload(); await kc.evaluate(TITLE_SPY);
await kc.evaluate(collectorScript('ki1', 'kick', ['kick-ws.js'], 'https://kick.com/popout/kcache/chat'));
await wait(1500);
check(before888 === 1 && kickSubs.filter(x => x === 'chatrooms.888.v2').length === 2, 'Kick: depois de reiniciar com a API bloqueada, usa a sala memorizada');
const kf = await ctx.newPage();
kf.on('pageerror', e => errors.push('kfail: ' + e.message));
await kf.goto('https://kick.com/popout/kfail/chat');
await kf.evaluate(() => { window.__OCU_LAZY = [function () { window.__planB = true; }]; });
await kf.evaluate(collectorScript('ki1', 'kick', ['kick-ws.js', 'lazy:ssn/kick.js'], 'https://kick.com/popout/kfail/chat', null, { kickFallbackMs: 1500 }));
await wait(1000);
await kf.evaluate(() => window.__OCU_PING && window.__OCU_PING());
await wait(4000);
await kf.evaluate(() => window.__OCU_PING && window.__OCU_PING());
await wait(500);
check(await kf.evaluate(() => window.__planB === true && window.__OCU_LAZY.length === 2), 'Kick: sem sala nenhuma -> ativa o plano B (leitor da página)');

// ---- YouTube pela conexão interna (live_chat simulado)
let ytPolls = 0;
const ytChatPage = `<html><head><title>chat</title><script>
  window.ytcfg = { data_: { INNERTUBE_API_KEY: 'KEY123', INNERTUBE_CONTEXT: { client: { clientName: 'WEB', clientVersion: '2.2026' } } }, get: function (k) { return this.data_[k]; } };
  window.ytInitialData = { contents: { liveChatRenderer: { continuations: [{ invalidationContinuationData: { continuation: 'C0', timeoutMs: 1000 } }] } } };
</script></head><body>chat</body></html>`;
const ytAction = (id, name, text, extra) => ({ addChatItemAction: { item: { [extra && extra.kind || 'liveChatTextMessageRenderer']: Object.assign({ id, authorName: { simpleText: name }, authorPhoto: { thumbnails: [{ url: '//yt3.ggpht.com/a.jpg' }] }, authorExternalChannelId: 'UC' + name, message: { runs: [{ text }, { emoji: { emojiId: '\u{1F600}', shortcuts: [':grin:'], image: { thumbnails: [{ url: 'https://e/1.png' }] } } }, { emoji: { emojiId: 'UCx/abc', isCustomEmoji: true, shortcuts: [':fbt:'], image: { thumbnails: [{ url: 'https://yt3.ggpht.com/custom.png' }] } } }] }, authorBadges: [{ liveChatAuthorBadgeRenderer: { icon: { iconType: 'MODERATOR' } } }] }, extra && extra.fields || {}) } } });
await ctx.route('https://www.youtube.com/**', async r => {
  const u = r.request().url();
  if (u.includes('/live_chat?') && r.request().method() === 'GET') return r.fulfill({ contentType: 'text/html', body: ytChatPage });
  if (u.includes('/youtubei/v1/live_chat/get_live_chat')) {
    const body = JSON.parse(r.request().postData());
    ytPolls++;
    const actions = body.continuation === 'C0' ? [ytAction('y1', 'Espectador', 'olá <b>live</b> '), ytAction('y2', 'Generoso', 'valeu!', { kind: 'liveChatPaidMessageRenderer', fields: { purchaseAmountText: { simpleText: 'R$ 10,00' } } })]
      : body.continuation === 'C1' ? [ytAction('y1', 'Espectador', 'repetida'), { markChatItemAsDeletedAction: { targetItemId: 'y1' } }] : [];
    return r.fulfill({ contentType: 'application/json', body: JSON.stringify({ continuationContents: { liveChatContinuation: { continuations: [{ invalidationContinuationData: { continuation: body.continuation === 'C0' ? 'C1' : 'C2', timeoutMs: 1000 } }], actions } } }) });
  }
  if (u.includes('/youtubei/v1/updated_metadata')) {
    const vid = JSON.parse(r.request().postData()).videoId;
    if (vid === 'Zz9_watchPg') return r.fulfill({ status: 400, body: '{}' });
    return r.fulfill({ contentType: 'application/json', body: JSON.stringify({ actions: [{ updateViewershipAction: { viewCount: { videoViewCountRenderer: { viewCount: { simpleText: '1.234 assistindo' }, originalViewCount: '1234' } } } }] }) });
  }
  if (u.includes('/watch?v=Zz9_watchPg')) return r.fulfill({ contentType: 'text/html', body: '<html><script>var ytInitialData={"viewCount":{"videoViewCountRenderer":{"viewCount":{"runs":[{"text":"57"},{"text":" assistindo agora"}]},"isLive":true}}}</script></html>' });
  return r.fallback();
});
await openCollector('yt1', 'youtube', ['youtube-api.js', 'lazy:ssn/youtube.js'], 'https://www.youtube.com/live_chat?is_popout=1&v=Ab3_dE-fGhI');
await wait(4500);
const ytRows = dock.locator('.msg[data-source="yt1"]');
console.log('youtube:', (await ytRows.locator('.name').allTextContents()).join(' | '), 'polls=' + ytPolls);
check(ytPolls >= 2, 'YouTube: plugin busca mensagens novas sozinho (' + ytPolls + ' pedidos)');
check(await dock.locator('.msg[data-source="yt1"] .name', { hasText: 'Generoso' }).count() === 1, 'YouTube: Super Chat chega com valor');
check(await dock.locator('.msg[data-source="yt1"].donation .donation-amount', { hasText: 'R$ 10,00' }).count() === 1, 'YouTube: valor do Super Chat destacado');
check(await dock.locator('.msg[data-source="yt1"][data-id="y1"]').count() === 0, 'YouTube: mensagem apagada pela moderação some (e repetida não duplica)');
check(await panel.locator('.plat', { hasText: 'Canal YT' }).locator('.viewers').textContent() === '1.234', 'YouTube: espectadores aparecem no painel');
await openCollector('yt1', 'youtube', ['youtube-api.js'], 'https://www.youtube.com/live_chat?is_popout=1&v=Zz9_watchPg');
await wait(2500);
check(await panel.locator('.plat', { hasText: 'Canal YT' }).locator('.viewers').textContent() === '57', 'YouTube: se o primeiro caminho falha, lê os espectadores da página do vídeo');

// ---- Personalizado sem seletores (detecção automática)
await ctx.route('https://autodetect.test/**', r => r.fulfill({ contentType: 'text/html', body: '<html><body><header>site</header><div class="feed"><div class="item"><img class="avatar" src="https://autodetect.test/a.png"><span class="username">Velho</span><span class="message-text">antiga</span></div></div><div id="plain"></div></body></html>' }));
const auto = await openCollector('cu1', 'custom', ['custom.js'], 'https://autodetect.test/chat', { row: '', name: '', text: '', avatar: '' });
const addAuto = (n, t) => auto.evaluate(([n, t]) => { const d = document.createElement('div'); d.className = 'item'; d.innerHTML = '<img class="avatar" src="https://autodetect.test/a.png"><span class="username"></span><span class="message-text"></span>'; d.children[1].textContent = n; d.children[2].textContent = t; document.querySelector('.feed').appendChild(d); }, [n, t]);
for (let i = 0; i < 3; i++) { await addAuto('Aquecendo' + i, 'msg ' + i); await wait(150); }
await addAuto('Detectado', 'oi, cheguei pelo detector'); await wait(300);
await addAuto('Outro', 'segunda mensagem'); await wait(800);
await auto.evaluate(() => window.__OCU_PING && window.__OCU_PING());
await wait(800);
const autoNames = await dock.locator('.msg[data-source="cu1"] .name').allTextContents();
console.log('auto:', autoNames.join(' | '));
check(autoNames.includes('Detectado') && autoNames.includes('Outro'), 'personalizado sem seletores: acha a lista do chat e lê as mensagens novas');
check(!autoNames.includes('Velho'), 'personalizado sem seletores: não reenvia o histórico');
check((await dock.locator('.msg[data-source="cu1"] .content', { hasText: 'oi, cheguei pelo detector' }).count()) === 1, 'personalizado sem seletores: separa nome e texto');

check(errors.length === 0, 'sem erros de JS nas páginas' + (errors.length ? ': ' + errors.join(' / ') : ''));
pumps.forEach(clearInterval);
await browser.close();
harness.stdin.write('quit\n');
await new Promise(r => harness.on('exit', r));
console.log(failures ? `${failures} falha(s)` : 'E2E OK');
process.exit(failures ? 1 : 0);
