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
function collectorScript(sourceId, platform, files, url, custom) {
  const cfg = { sourceId, platform, url, custom: custom || { row: '', name: '', text: '', avatar: '' } };
  let s = 'window.__OCU_CFG=' + JSON.stringify(cfg) + ';\n' + fs.readFileSync(ROOT + '/scrapers/bridge.js', 'utf8');
  for (const f of files) s += '\n;try{\n' + fs.readFileSync(ROOT + '/scrapers/' + f, 'utf8') + '\n}catch(e){console.error("[unified-chat] ' + f + '",e)}\n';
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
async function openCollector(sourceId, platform, files, url, custom) {
  const p = await ctx.newPage();
  p.on('pageerror', e => errors.push(sourceId + ': ' + e.message));
  await p.goto(url);
  await p.evaluate(TITLE_SPY);
  await p.evaluate(collectorScript(sourceId, platform, files, url, custom)); // = OnLoadEnd ExecuteJavaScript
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
check(await dock.locator('.chip').count() === 5, 'dock mostra as 5 fontes');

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

await dock.screenshot({ path: 'build/dock.png' });
await overlay.screenshot({ path: 'build/overlay.png' });

// moderation delete (Twitch CLEARMSG path) and clear button
harness.stdin.write('steam1\tnot-a-relay-title\n');
await wait(200);
check(hout.includes('IGNORED not-a-relay-title'), 'títulos normais da página são ignorados');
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
await ctx.route('https://www.youtube.com/**', r => r.fulfill({ contentType: 'text/html', body: '<html><head><title>YT</title></head><body>yt</body></html>' }));
const yt = await ctx.newPage();
await yt.goto('https://www.youtube.com/watch?v=dQw4w9WgXcQ');
await yt.evaluate(collectorScript('yt1', 'youtube', [], 'https://www.youtube.com/@x/live'));
await yt.waitForURL(/live_chat/, { timeout: 5000 }).catch(() => {});
check(yt.url() === 'https://www.youtube.com/live_chat?is_popout=1&v=dQw4w9WgXcQ', 'YouTube: vídeo ao vivo redireciona para o chat popout');

check(errors.length === 0, 'sem erros de JS nas páginas' + (errors.length ? ': ' + errors.join(' / ') : ''));
pumps.forEach(clearInterval);
await browser.close();
harness.stdin.write('quit\n');
await new Promise(r => harness.on('exit', r));
console.log(failures ? `${failures} falha(s)` : 'E2E OK');
process.exit(failures ? 1 : 0);
