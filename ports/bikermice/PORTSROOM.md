# Biker Mice from Mars — port para Windows (PortsRoom)

Não existe decompilação pública de Biker Mice from Mars (dezembro de 2026), então, como no
[Metal Warriors](../metalwarriors/PORTSROOM.md) e no [ZAMN](../zamn/PORTSROOM.md), o port leva o
núcleo de Super Nintendo snes9x **embutido no próprio .exe**, com o frontend SDL2 compartilhado
de [`ports/snes-common`](../snes-common). Aqui ficam só as coisas do jogo: `src/game.h` (nome,
cabeçalho da ROM, cores do menu), o ícone e o LEIA-ME.

**Regra do repositório:** nenhuma ROM, save ou build com o jogo entra no git (`ports/.gitignore`).

## O que tem

- Menu inicial antes da intro (Jogar, Carregar, Controles, Volume, Tela cheia, Sair). Esc ou
  Guide pausa e abre o mesmo menu com Salvar; a música segue baixinha durante a pausa.
- 3 slots de save state em `saves/`.
- 2 jogadores (corrida em tela dividida): teclas separadas para Jogador 1 e 2, trocáveis no menu.
- Menu só em português; sem item "Idioma" (a língua vem da ROM: americana ou tradução PT-BR).
- Aceita a ROM americana e traduções feitas sobre ela (o teste é o nome interno
  `Biker Mice from Mars` no cabeçalho LoROM), com ou sem cabeçalho de 512 bytes.

## Compilar

```sh
sudo apt install mingw-w64 curl zip
ports/bikermice/build_windows.sh                          # público: dist/Biker Mice from Mars.zip
ports/bikermice/build_windows.sh --private-with-rom x.smc # PRIVADO: dist-private/, nunca publicar
ports/bikermice/build_windows.sh --linux                  # teste no Linux (libsdl2-dev)
build/linux/bikermice --teste 2400 shot rom.smc           # roda sem janela e salva prints
```

## Como foi verificado

Linux, sem janela, com uma ROM traduzida para PT-BR (cabeçalho `Biker Mice from Mars`, LoROM
1152 KiB + cabeçalho de 512 bytes): telas de abertura, menu do jogo em português, modo de 2
motocas, os dois jogadores escolhendo pilotos com as próprias teclas e a corrida em tela dividida.
Pausa: guardar estado, só som, restaurar e comparar: estado idêntico.

```sh
PORTSROOM_TESTE_A_CADA=300 PORTSROOM_TESTE_TECLAS="300:1:start,500:1:start,700:1:start,1100:1:baixo,1200:1:start,1350:1:start,1500:2:start,1600:1:b,1700:2:b,2200:1:start,2300:2:start,2600:1:start,2700:2:start,2900:1:start,3000:2:start" \
  build/linux/bikermice --teste 4000 shot rom.smc
```

## Licenças

snes9x: uso não comercial (vai no pacote como `LICENCA-snes9x.txt`). libretro-common: MIT.
font8x8: domínio público. Ícone: desenho próprio do Port's Room.
