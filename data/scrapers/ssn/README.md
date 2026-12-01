# Leitores de chat do Social Stream Ninja

Os arquivos desta pasta foram copiados sem modificações de
[steveseguin/social_stream](https://github.com/steveseguin/social_stream)
(commit `b0f124bc0aa6486f2de0e13e23864f6fb1fe63a7`), licenciados sob a GPL-3.0 (veja `LICENSE.txt`).

O plugin injeta `../bridge.js` antes deles. A ponte imita a API
`chrome.runtime` que esses leitores esperam encontrar numa extensão, então eles
funcionam dentro dos docks de navegador do OBS sem alterações.

Para atualizar: copie as versões novas dos mesmos arquivos de `sources/`
no repositório original.
