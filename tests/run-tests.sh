#!/usr/bin/env bash
# Testes que rodam sem o OBS: núcleo C++ (com AddressSanitizer), servidor
# WebSocket, URLs das plataformas e um teste ponta a ponta no Chrome com os
# leitores reais (precisa de Node 22+ e "npm i playwright" nesta pasta).
set -euo pipefail
cd "$(dirname "$0")"
S=../src
mkdir -p build/web && echo '<h1>dock ok</h1>' > build/web/dock.html
CXX="${CXX:-g++} -std=c++17 -O1 -g -fsanitize=address,undefined -I$S"
$CXX core_test.cpp $S/core/*.cpp -o build/core_test -lpthread
$CXX -DDATA_DIR=\"$(cd ../data && pwd)\" url_test.cpp $S/platforms.cpp -o build/url_test
$CXX -Iqtstub e2e_harness.cpp $S/core/*.cpp $S/ui/title-relay.cpp -o build/e2e_harness -lpthread
./build/core_test
./build/url_test > build/url_test.log && echo "url tests ok" || { grep -E "FAIL|regras" build/url_test.log; exit 1; }
node itest.mjs
if node -e "require.resolve('playwright')" 2>/dev/null; then node e2e.mjs; else echo "(pulando e2e: instale o playwright com 'npm i playwright')"; fi
