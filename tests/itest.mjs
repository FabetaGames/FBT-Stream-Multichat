import { spawn } from 'node:child_process';
const srv = spawn('./build/core_test', ['build/web'], { stdio: ['pipe', 'pipe', 'inherit'] });
let out = '';
srv.stdout.on('data', d => { out += d; });
const wait = ms => new Promise(r => setTimeout(r, ms));
while (!out.includes('READY')) await wait(50);
const fail = (m) => { console.error('FAIL', m); srv.kill(); process.exit(1); };

// HTTP
let r = await fetch('http://127.0.0.1:18765/');
if ((await r.text()) !== '<h1>dock ok</h1>\n') fail('dock');
const net = await import('node:net');
for (const p of ['/../core_test.cpp', '/%2e%2e/core_test.cpp', '/..%5ccore_test.cpp']) {
  const resp = await new Promise(res => { const c = net.connect(18765, '127.0.0.1', () => c.write(`GET ${p} HTTP/1.1\r\nHost: x\r\n\r\n`)); let b=''; c.on('data', d => b += d); c.on('end', () => res(b)); });
  if (!resp.startsWith('HTTP/1.1 403')) fail('traversal ' + p + ' ' + resp.slice(0, 20));
}
r = await fetch('http://127.0.0.1:18765/nope.js'); if (r.status !== 404) fail('404');

// two viewers
const msgs = [[], []];
const socks = [0, 1].map(i => new WebSocket('ws://127.0.0.1:18765/ws'));
await Promise.all(socks.map((s, i) => new Promise(res => { s.onopen = res; s.onmessage = e => msgs[i].push(JSON.parse(e.data)); })));
socks[0].send(JSON.stringify({ t: 'hello' }));
await wait(150);
if (msgs[0][0]?.t !== 'sources' || msgs[0][0].items.length !== 2) fail('sources ' + JSON.stringify(msgs[0]));
if (msgs[0][1]?.t !== 'history' || msgs[0][1].items.length !== 0) fail('history');

srv.stdin.write('collector {"t":"status","s":"ready"}\n');
const big = 'x'.repeat(70000); // forces 64-bit frame length path
srv.stdin.write('collector {"t":"chat","m":{"chatname":"Zé","chatmessage":"oi <b>' + big + '</b>"}}\n');
srv.stdin.write('collector {"t":"chat","m":"not-an-object"}\n');
srv.stdin.write('collector {"t":"chat","m":{"broken":}\n');
srv.stdin.write('twitch\n');
await wait(300);
const chats1 = msgs[1].filter(m => m.t === 'chat');
if (chats1.length !== 2) fail('chat count ' + chats1.length + JSON.stringify(msgs[1].map(m=>m.t)));
if (chats1[0].m.chatname !== 'Zé' || chats1[0].platform !== 'youtube' || chats1[0].label !== 'Meu YT') fail('envelope');
if (chats1[0].m.chatmessage.length !== 70000 + 10) fail('big payload');
if (chats1[1].platform !== 'twitch' || chats1[1].m.chatname !== 'Fulano') fail('twitch');
const states = msgs[1].filter(m => m.t === 'sources').map(m => m.items[0].state);
if (states.slice(0,2).join() !== 'connected,live' || msgs[1].filter(m=>m.t==='sources').pop().items[1].state !== 'live') fail('states ' + states);

// late viewer gets history
const late = new WebSocket('ws://127.0.0.1:18765/ws'); const lm = [];
await new Promise(res => { late.onopen = res; late.onmessage = e => lm.push(JSON.parse(e.data)); });
late.send(JSON.stringify({ t: 'hello' })); await wait(150);
if (lm.find(m => m.t === 'history')?.items.length !== 2) fail('late history');

// commands
late.send(JSON.stringify({ t: 'cmd', cmd: 'openConnections', sourceId: 's1' }));
late.send(JSON.stringify({ t: 'cmd', cmd: 'clear' }));
await wait(200);
if (!out.includes('CMD openConnections s1')) fail('cmd');
if (!msgs[0].some(m => m.t === 'clear')) fail('clear');
srv.stdin.write('expire\n'); await wait(150);
if (msgs[0].filter(m=>m.t==='sources').pop().items[0].state !== 'offline') fail('expire');

// abrupt disconnect + many clients
late.close(); socks[0].close();
const many = Array.from({ length: 30 }, () => new WebSocket('ws://127.0.0.1:18765/ws'));
await Promise.all(many.map(s => new Promise(res => { s.onopen = res; s.onerror = res; })));
srv.stdin.write('twitch\n'); await wait(200);
many.forEach(s => s.close());
srv.stdin.write('quit\n');
await new Promise(res => srv.on('exit', c => { if (c !== 0) fail('exit ' + c); res(); }));
console.log('integration ok');
