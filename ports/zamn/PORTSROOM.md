# Zombies Ate My Neighbors — port para Windows (PortsRoom)

Não existe decompilação pública de Zombies Ate My Neighbors (dezembro de 2026), então este port
leva um núcleo de Super Nintendo **embutido no próprio .exe**: o [snes9x](https://github.com/libretro/snes9x)
(versão libretro, commit `f79edac`) linkado estaticamente, com um frontend SDL2 próprio que faz o
menu, o vídeo, o som e os controles. Núcleo, frontend e build são compartilhados com os outros ports
de SNES em [`ports/snes-common`](../snes-common); aqui ficam só `src/game.h`, o ícone e o LEIA-ME. Para o jogador é um
programa normal de Windows. A próxima etapa planejada é tentar uma recompilação estática
(ex.: [snesrecomp](https://github.com/mstan/snesrecomp)) mantendo o mesmo menu.

**Regra do repositório:** nenhuma ROM, save ou build com o jogo entra no git (`ports/.gitignore`).
Cada jogador usa a própria ROM.

## O que tem

- **Menu inicial** (primeira tela; a intro só começa em "Jogar"): Jogar, Carregar, Controles,
  Volume, Tela cheia, Sair. Esc (ou o botão Guide) pausa e abre o mesmo menu com Salvar.
- **Pausa de verdade com música baixa**: ao pausar, o estado exato do jogo é guardado; durante a
  pausa só o chip de som (SPC700 + DSP) continua rodando (`S9xAPURunDetached`, patch nosso em
  `snes-common/third_party/snes9x/apu/apu.cpp` e `portsroom_run_audio_only` em `libretro/libretro.cpp`), a 35% do volume.
  Ao continuar (ou salvar), o estado guardado é restaurado, então o jogo volta exatamente do quadro
  em que parou.
- **Save states**: 3 slots em `saves/slot1..3.sav` (formato do snes9x).
- **2 jogadores**: teclas separadas para Jogador 1 (WASD + J/K/U/I/Q/E) e Jogador 2 (setas +
  teclado numérico), trocáveis no menu; o 1º controle é o Jogador 1 e o 2º é o Jogador 2.
- **Configuração** em `Zombies Ate My Neighbors.ini` ao lado do .exe (volume, tela cheia, escala,
  teclas, caminho da ROM).
- **ROM**: usa a do .ini, ou uma `.sfc/.smc` na pasta do .exe, ou abre um seletor de arquivo.
  Aceita a americana (e a europeia), com ou sem cabeçalho de 512 bytes.
- Menu só em português (o jogo em si é só em inglês). Fonte: font8x8 (domínio público).

## Compilar

```sh
sudo apt install mingw-w64 curl zip
ports/zamn/build_windows.sh                          # público: dist/Zombies Ate My Neighbors.zip
ports/zamn/build_windows.sh --private-with-rom x.smc # PRIVADO: dist-private/, nunca publicar
ports/zamn/build_windows.sh --linux                  # teste no Linux (libsdl2-dev)
build/linux/zamn --teste 2400 shot rom.smc           # roda sem janela e salva prints + menus
```

## Licenças

- snes9x: licença própria, **uso não comercial** (vai no pacote como `LICENCA-snes9x.txt`).
- libretro-common: MIT. font8x8: domínio público.

## Como foi verificado

- Linux, sem janela: o jogo passa pelas logos da Konami e LucasArts, tela de título, seleção de
  personagem e entra na fase 1 ("Zombie Panic") com Start apertado pelo teste.
- Pausa: guardar estado, 2 s só de som, restaurar e comparar: estado idêntico.
- Windows: `.exe` PE32+ x64 só com DLLs do sistema. Falta jogar num Windows real.
