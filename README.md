# Port's Room

Uma sala de retrogames rodando nativos no Windows, sem emulação: traduções revisadas, melhorias gráficas, fps travado e menu de configurações.

## Site (lobby)

Site em **Next.js 16** (App Router, TypeScript) na pasta [`site/`](site/), publicado na Vercel a partir da `main`.

- Rodar localmente: `cd site && npm install && npm run dev` e abra http://localhost:3000
- **Adicionar um jogo:** acrescente um bloco em [`site/data/jogos.ts`](site/data/jogos.ts). A página `/jogos/<id>` é gerada sozinha.
- **Botão de download:** o servidor procura no GitHub a release mais recente cuja tag começa com o `release.prefixoTag` do jogo e linka o `.zip` dela (cache de 5 minutos). Opcional: defina `GITHUB_TOKEN` na Vercel para evitar o limite de requisições anônimas da API do GitHub.

### Vercel

Ao importar o repositório na Vercel, em **Root Directory** escolha `site`. O framework (Next.js) é detectado sozinho; não precisa mudar build nem output.

## Publicar uma versão do Zelda

```bash
git tag zelda3-v0.1.0
git push origin zelda3-v0.1.0
```

O workflow [`zelda3-release.yml`](.github/workflows/zelda3-release.yml) compila o pacote público, confere que não há dados do jogo dentro e cria a release. Uma tag com sufixo (ex.: `zelda3-v0.1.0-beta`) vira pré-lançamento.

## ROMs

Este repositório **não contém nem distribui ROMs**, saves ou dados extraídos de jogos. Cada port exige uma ROM extraída pelo próprio jogador de um cartucho que ele possui. O build privado (`ports/zelda3/dist-private/`) contém dados do jogo e nunca deve ser publicado.
