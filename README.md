# Port's Room

Uma sala de retrogames rodando nativos no Windows, sem emulação: traduções revisadas, melhorias gráficas, fps travado e menu de configurações.

## Site (lobby)

Site estático em [`site/`](site/), publicado na Vercel a partir da `main` (configuração em [`vercel.json`](vercel.json): sem build, a pasta publicada é `site/`).

- Ver localmente: `cd site && python -m http.server 8000` e abra http://localhost:8000
- **Adicionar um jogo:** acrescente um bloco em [`site/games.js`](site/games.js). A página do jogo (`jogo.html?id=<id>`) é montada sozinha.
- **Botão de download:** o site procura no GitHub a release mais recente cuja tag começa com o `release.prefixoTag` do jogo e linka o `.zip` dela.

## Publicar uma versão do Zelda

```bash
git tag zelda3-v0.1.0
git push origin zelda3-v0.1.0
```

O workflow [`zelda3-release.yml`](.github/workflows/zelda3-release.yml) compila o pacote público, confere que não há dados do jogo dentro e cria a release. Uma tag com sufixo (ex.: `zelda3-v0.1.0-beta`) vira pré-lançamento.

## ROMs

Este repositório **não contém nem distribui ROMs**, saves ou dados extraídos de jogos. Cada port exige uma ROM extraída pelo próprio jogador de um cartucho que ele possui. O build privado (`ports/zelda3/dist-private/`) contém dados do jogo e nunca deve ser publicado.
