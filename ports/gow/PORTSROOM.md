# God of War: Ghost of Sparta — port para Windows (PortsRoom)

Primeiro port de PSP do Port's Room: **núcleo de PSP embutido no .exe**
([PPSSPP](https://github.com/hrydgard/ppsspp) `v1.19.3`, GPLv2+, build libretro, renderizador
OpenGL 3.3 core, JIT x86-64) com o frontend SDL2 do Port's Room. Núcleo, frontend e build ficam em
[`ports/psp-common`](../psp-common); aqui ficam só `src/game.h`, o ícone e o LEIA-ME.

**Regra do repositório:** nenhuma ISO, save ou build com o jogo entra no git (`ports/.gitignore`).

## O que tem

- Padrão Port's Room: o menu é a primeira tela (Jogar, Carregar estado se houver, Controles,
  Volume, Idioma do menu PT/EN, Idioma do jogo EN/FR/ES, Resolução 2x/3x/4x, Tela cheia, Sair).
  O núcleo só liga no "Jogar", então a abertura começa ali e o idioma escolhido vale (o jogo lê o
  idioma do PSP uma vez, ao iniciar).
- Esc (ou Guide no controle) pausa e abre o mesmo menu. A música continua a 35%: o jogo roda sem
  entrada atrás da imagem congelada e volta exatamente para o momento da pausa (estado serializado).
- Saves do jogo em `saves/PSP/SAVEDATA` (memory stick do PPSSPP), estado rápido em `saves/estado-rapido.st`.
- Teclado e controle (SDL GameController). O analógico direito faz L+R + direção (a esquiva).
- O .exe não carrega a ISO (1,7 GB): acha .iso/.cso/.chd ao lado do .exe, numa pasta dentro ou na
  pasta de cima, senão pergunta e guarda o caminho no .ini. Confere o serial do UMD (UMD_DATA.BIN).
- Os arquivos de dados do PPSSPP (compat.ini, atlas do PPGe, fontes latinas do PSP, tabelas da VFPU)
  vão dentro do .exe (.xz, 2,3 MB) e são extraídos para `sistema/PPSSPP/` na primeira vez.

## Teste sem janela (Linux)

```
./build_windows.sh --linux
PORTSROOM_TESTE_A_CADA=300 build/linux/gow --teste 3000 shot "/caminho/God of War - Ghost of Sparta (USA) (En,Fr,Es).iso"
```

Gera `shot_NNNNN.bmp`, `shot_inicio.bmp` (menu inicial), `shot_menu0/1.bmp` (pausa e controles).
`PORTSROOM_TESTE_TECLAS="900:S,910:,1200:X"` aperta botões (X, Q=quadrado, O=bola, T=triângulo,
S=Start, E=Select, 1/2=L/R, U/D/L/R). Verificado em 2026-12-11 com demos livres do pspautotests
(cubo 3D com VFPU, HelloWorld): imagem, pausa com estado salvo e volta. A ISO do jogo ficou no PC
do xande (grande demais para o container), então o jogo em si é testado no Windows.

## UMD

| Arquivo | Tamanho | SHA-1 (redump) |
|---|---|---|
| God of War - Ghost of Sparta (USA) (En,Fr,Es).iso, UCUS-98737 v2.00 | 1.747.714.048 bytes | `3238b23f3f99e6d7b598d7703b53a4f5437d0b6c` |

O tamanho da ISO do xande bate com o redump; o SHA-1 não foi calculado aqui.
