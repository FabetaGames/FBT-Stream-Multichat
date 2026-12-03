# FBT Stream Multichat para OBS Studio

Plugin nativo (C++) que junta o chat de várias plataformas em **um único lugar dentro do OBS**:
um dock para você ler enquanto transmite e uma fonte de overlay para mostrar na cena, com ou sem fundo.

Inspirado no [Social Stream Ninja](https://github.com/steveseguin/social_stream), mas sem o app
Electron separado: tudo roda dentro do próprio OBS, reaproveitando o navegador que o OBS já tem.

| Dock dentro do OBS | Overlay com fundo / sem fundo |
|---|---|
| ![dock](docs/img/dock.png) | ![overlay](docs/img/overlay.png) |

## Plataformas

| Plataforma | Como lê o chat | Login? | O que digitar em "Canal / link" |
|---|---|---|---|
| Twitch | conexão direta (IRC anônimo), **sem navegador** | não | nome do canal |
| YouTube | aba de navegador + conexão interna do chat do YouTube (não depende da tela; plano B: leitura da página) | não | `@canal`, ID do vídeo ou link da live |
| Kick | aba de navegador + feed em tempo real da Kick (Pusher), sem depender do HTML da página | não | nome do canal |
| TikTok | aba de navegador | às vezes | `@usuario` |
| Facebook | aba de navegador | **sim** | link do vídeo ao vivo |
| Instagram | aba de navegador | **sim** | `@usuario` ou link da live |
| X (Twitter) | aba de navegador | **sim** | link do chat da transmissão |
| Steam | aba de navegador | não | SteamID64 ou link do chat |
| Bilibili / Bilibili.tv | aba de navegador | não | número da sala / link |
| Gosh Live, Starvios, Velora | aba de navegador | não | canal ou link |
| **Personalizado** | aba de navegador + seletores CSS que você define | depende | link da página do chat |

O canal do YouTube pode ser informado pelo `@canal`: quando a live começa, o plugin vai sozinho para o chat dela
(enquanto não estiver ao vivo, tenta de novo a cada minuto).

## Como usar

1. Instale o plugin (veja abaixo) e abra o OBS.
2. **Ferramentas → FBT Stream Multichat: Configurações** → *Adicionar*, escolha a plataforma e preencha o canal/link.
3. O dock **FBT Stream Multichat** é o painel de controle (sem chat): plataformas com ícone, estado e espectadores,
   tamanho da letra dos overlays *com fundo*, *sem fundo* e *compacto* (A− / A+ muda na hora, na cena) e os botões
   Configurar, Páginas e login, Limpar chat e Limpar atividades.
   O chat fica no dock **Chat (FBT Stream Multichat)** (ative em *Docks*) ou em qualquer dock de navegador com
   `http://127.0.0.1:8765/dock.html`. Com o menu fechado, ele mostra uma faixa com o logo, a bolinha de estado e os
   espectadores de cada plataforma; o botão **☰** abre o menu (tamanho da letra, opções e **Ocultar tudo, menos o
   chat**).
4. O dock **Plataformas (espectadores)** mostra o ícone de cada plataforma, o estado e quantas pessoas estão
   assistindo, mais o total. Para plataformas que pedem login (Facebook, Instagram, X…), clique em
   **Páginas e login** (ou na plataforma) e entre na sua conta uma vez. O login fica salvo.
5. O dock **Atividades** mostra só os eventos, o mais novo no topo: doações (bits, Super Chat, Kicks, presentes),
   inscrições e membros, seguidores, raids e hosts, e outros (curtidas, compartilhamentos). No menu ☰ dá para
   escolher quais tipos aparecem, mudar o tamanho da letra e limpar a lista (sem apagar o chat).
6. Na cena, adicione a fonte **FBT Stream Multichat (overlay)**. Nas propriedades dela você escolhe:
   o conteúdo (*chat e atividades*, *só o chat* ou *só atividades*), *com fundo (balões)*, *sem fundo (texto com contorno)* ou *compacto*, tamanho da fonte, quantidade de mensagens,
   sumir depois de X segundos, avatares, emblemas, eventos (subs, presentes) e direção.

O overlay também funciona numa Fonte de Navegador comum ou em outro programa:
`http://127.0.0.1:8765/overlay.html?style=clean` — opções: `style=bubble|clean|compact`, `font=20`, `max=30`,
`fade=0`, `lines=6`, `avatars=0/1`, `icons=0/1`, `badges=0/1`, `events=0/1`, `align=top|bottom`,
`only=chat|activity`, `platforms=twitch,youtube` (filtra por plataforma). O feed de atividades também funciona
como fonte de navegador: `http://127.0.0.1:8765/activity.html?transparent=1` (opções: `kinds=donation,sub,follow,raid,other`, `font=18`).

### Personalizado (qualquer site)

Escolha **Personalizado** e cole o link da página do chat. Não precisa de mais nada:

1. Se o link for de um dos **mais de 170 sites** que o Social Stream Ninja suporta (Rumble, DLive, Trovo, Picarto,
   Owncast, Discord, Restream, Streamlabs, Zoom, Vimeo e muitos outros), o plugin usa o leitor certo sozinho
   (regras em `data/scrapers/ssn/sites.txt`).
2. Se for de uma plataforma do menu (YouTube, Kick…), usa o leitor dela.
3. Se for de qualquer outro site, um detector automático percebe em qual lista as mensagens novas aparecem e lê
   nome, texto e avatar. As mensagens que já estavam na página ficam de fora.

Os seletores CSS (*cada mensagem*, *autor*, *texto*, *avatar*) continuam disponíveis, mas são opcionais: servem
para afinar a leitura num site que o detector não entenda bem.

## Por que é leve

- **Twitch** não abre navegador nenhum: é um socket e uma thread pequena.
- As outras plataformas usam o **navegador que o OBS já carrega** (o mesmo dos docks), em vez de um Electron
  à parte. Cada plataforma ativa custa uma aba desse navegador, então ative só as que você usa.
- O servidor local (dock/overlay) é escrito do zero em C++, sem dependências, e escuta só em `127.0.0.1`.
- O overlay é HTML/JS puro, sem frameworks.

## Como funciona

```
 Twitch ── IRC (C++) ─────────────────────────────┐
                                                  ▼
 Dock "Conexões do Chat"                     ┌─────────┐   WebSocket   ┌──────────────────┐
  aba YouTube ─┐  leitor + bridge.js          │ ChatHub │ ────────────▶ │ dock.html        │
  aba Kick ────┼─ document.title ─▶ Qt ─────▶│  (C++)  │ ws://127.0.0.1│ overlay.html (N) │
  aba TikTok ──┘  (titleChanged)             └─────────┘               └──────────────────┘
```

- Cada aba do dock de conexões é um painel do obs-browser. O plugin injeta `data/scrapers/bridge.js` seguido do
  leitor da plataforma (os leitores vêm do Social Stream Ninja, sem modificação).
- `bridge.js` imita a parte da API `chrome.runtime` que esses leitores usam e envia cada mensagem pelo **título
  da página** (`OCU1|seq|parte|total|base64`). Isso funciona até em sites com CSP rígida (X, Facebook), que
  bloqueariam uma conexão para `127.0.0.1`; o obs-browser repassa cada mudança de título ao plugin.
- O `ChatHub` (C++) junta tudo, guarda um histórico e transmite por WebSocket para o dock e para os overlays.
- O HTML que vem das plataformas é sanitizado no dock/overlay (só texto, formatação básica e imagens).

## Instalação

### Baixar compilado (GitHub Actions)

O projeto usa o [template oficial de plugins do OBS](https://github.com/obsproject/obs-plugintemplate).
Ao enviar para um repositório no GitHub, a aba **Actions** compila para Windows, macOS e Ubuntu
automaticamente e deixa os pacotes em *Artifacts*. Criando uma tag `0.1.0`, ele também gera uma *Release*.

- **Windows (recomendado): instalador.** Baixe o `fbt-stream-multichat-…-windows-x64-installer.exe`, feche o OBS e
  execute. Ele detecta o OBS instalado sozinho; para o **OBS portátil**, clique em *Procurar* e escolha a pasta dele.
  Como o instalador não tem assinatura digital, o Windows pode mostrar "O Windows protegeu o computador": clique em
  *Mais informações → Executar assim mesmo*. Para desinstalar: Configurações do Windows → Aplicativos.
- **Windows (manual), OBS 33 ou mais novo:** crie a pasta `fbt-stream-multichat` e coloque dentro dela
  `fbt-stream-multichat.dll` e uma pasta `data` com o conteúdo de `data` do zip:
  - OBS instalado: `C:\ProgramData\obs-studio\plugins\fbt-stream-multichat\`
  - OBS portátil: `<pasta do OBS>\plugins\fbt-stream-multichat\` (pasta `plugins` ao lado de `bin`)

  Não coloque nada na pasta `core`: o OBS 33 só carrega de lá os plugins dele.
- **Windows (manual), OBS 32 ou anterior:** copie `bin\64bit\fbt-stream-multichat.dll` para
  `<pasta do OBS>\obs-plugins\64bit\` e o conteúdo de `data` para
  `<pasta do OBS>\data\obs-plugins\fbt-stream-multichat\`.
- **macOS:** instale o `.pkg` gerado.
- **Ubuntu:** instale o `.deb` gerado.

### Compilar localmente

Requisitos: CMake 3.28+, e o compilador da plataforma (Visual Studio 2022 no Windows, Xcode no macOS).
As dependências do OBS (libobs, Qt6) são baixadas automaticamente pelo `buildspec.json`.

```bash
# Windows
cmake --preset windows-x64
cmake --build --preset windows-x64 --config RelWithDebInfo

# macOS
cmake --preset macos
cmake --build --preset macos --config RelWithDebInfo

# Ubuntu (precisa de libobs-dev, qt6-base-dev, qt6-base-private-dev)
cmake --preset ubuntu-x86_64
cmake --build --preset ubuntu-x86_64
```

Compatível com OBS 31 ou mais novo (a versão base do SDK é a 31.1.1).

## Testes

`tests/run-tests.sh` roda sem o OBS: testes do núcleo C++ (com AddressSanitizer), do servidor HTTP/WebSocket,
das URLs de cada plataforma e um teste ponta a ponta no Chrome (via Playwright) em que leitores reais do
Social Stream Ninja leem páginas simuladas, as mensagens passam pela ponte do título, pelo decodificador C++ e
aparecem no dock e no overlay.

## Limitações conhecidas

- **Somente leitura**: o plugin lê o chat, não envia mensagens.
- Os leitores dependem do HTML de cada plataforma. Quando um site muda, o leitor pode parar até ser
  atualizado: basta copiar a versão nova do arquivo correspondente de `sources/` do Social Stream Ninja para
  `data/scrapers/ssn/`.
- No Linux com **Wayland**, o OBS não oferece docks de navegador: só a Twitch funciona; o dock e o overlay
  continuam acessíveis em `http://127.0.0.1:8765/`.
- Na primeira vez que o OBS abre, o dock "Conexões do Chat" aparece por um instante para iniciar as abas
  (o obs-browser só cria um navegador quando ele fica visível) e depois volta ao estado em que estava.

## Estrutura

```
src/core/        servidor HTTP/WebSocket, hub de mensagens, Twitch IRC (C++ puro, testável sem OBS)
src/ui/          docks, diálogo de configurações, ponte do título (Qt)
src/overlay-source.cpp  fonte "FBT Stream Multichat (overlay)"
src/platforms.cpp       lista de plataformas e montagem das URLs
data/scrapers/   bridge.js, custom.js e os leitores do Social Stream Ninja (ssn/)
data/web/        dock.html, overlay.html, common.js
tests/           testes
```

## Licença e créditos

GPL-3.0 (veja `LICENSE`). Os leitores em `data/scrapers/ssn/` são do
[Social Stream Ninja](https://github.com/steveseguin/social_stream), de Steve Seguin e colaboradores, também
GPL-3.0. A estrutura de build vem do `obs-plugintemplate` do projeto OBS. `src/third_party/browser-panel.hpp`
é do [obs-browser](https://github.com/obsproject/obs-browser) (GPL-2.0 ou posterior).

Este projeto não é afiliado ao OBS Project, ao Social Stream Ninja nem às plataformas citadas.
