# Metal Warriors — port para Windows (PortsRoom)

Não existe decompilação pública de Metal Warriors (dezembro de 2026), então, como no
[Zombies Ate My Neighbors](../zamn/PORTSROOM.md), o port leva um núcleo de Super Nintendo
**embutido no próprio .exe**: o snes9x (libretro, linkado estaticamente) com o frontend SDL2
compartilhado do Port's Room. Tudo que é comum aos ports de SNES fica em
[`ports/snes-common`](../snes-common): núcleo, frontend (`src/frontend.c`) e script de build.
Aqui ficam só as coisas do jogo: `src/game.h` (nome, cabeçalho da ROM, cores do menu), o ícone
e o LEIA-ME.

**Regra do repositório:** nenhuma ROM, save ou build com o jogo entra no git (`ports/.gitignore`).

## O que tem

- Menu inicial antes da intro (Jogar, Carregar, Controles, Volume, Tela cheia, Sair). Esc ou
  Guide pausa e abre o mesmo menu com Salvar; a música segue a 35% durante a pausa.
- 3 slots de save state em `saves/`.
- 2 jogadores (modo versus): teclas separadas para Jogador 1 e 2, trocáveis no menu.
- Menu só em português; sem item "Idioma" (a língua vem da ROM: americana ou tradução PT-BR).
- Aceita a ROM americana e traduções feitas sobre ela (o teste é o nome interno
  `METAL WARRIORS` no cabeçalho), com ou sem cabeçalho de 512 bytes.

## Compilar

```sh
sudo apt install mingw-w64 curl zip
ports/metalwarriors/build_windows.sh                          # público: dist/Metal Warriors.zip
ports/metalwarriors/build_windows.sh --private-with-rom x.smc # PRIVADO: dist-private/, nunca publicar
ports/metalwarriors/build_windows.sh --linux                  # teste no Linux (libsdl2-dev)
build/linux/metalwarriors --teste 2400 shot rom.smc           # roda sem janela e salva prints
```

## Licenças

snes9x: uso não comercial (vai no pacote como `LICENCA-snes9x.txt`). libretro-common: MIT.
font8x8: domínio público. Ícone: desenho próprio do Port's Room.

## Como foi verificado

- Linux, sem janela, com a tradução PT-BR (cabeçalho `METAL WARRIORS BR`, 2 MiB): logos, intro
  em português, tela de título, fase 1 do modo de 1 jogador com os textos traduzidos.
- Versus: com `PORTSROOM_TESTE_TECLAS` o teste escolhe "Head to Head", o Jogador 2 escolhe o
  robô com as próprias teclas e a luta começa com a tela dividida.
- Pausa: guardar estado, 2 s só de som, restaurar e comparar: estado idêntico.

Roteiro de teclas no teste (quadro:jogador:botão, cada um segurado por 4 quadros):

```sh
PORTSROOM_TESTE_A_CADA=75 PORTSROOM_TESTE_TECLAS="1600:1:start,1900:1:baixo,2000:1:start,2150:2:start,2210:1:start" \
  build/linux/metalwarriors --teste 3000 shot rom.smc
```
