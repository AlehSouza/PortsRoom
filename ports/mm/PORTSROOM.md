# The Legend of Zelda: Majora's Mask — port para Windows (PortsRoom)

Mesmo modelo do port de Ocarina of Time: **núcleo de Nintendo 64 embutido no .exe**
([mupen64plus-libretro-nx](https://github.com/libretro/mupen64plus-libretro-nx), GPLv2, commit
`8623e49`, GLideN64 em OpenGL 3.3, recompilador dinâmico) com o frontend SDL2 do Port's Room.
Núcleo, frontend e build ficam em [`ports/n64-common`](../n64-common); aqui ficam só
`src/game.h`, o ícone e o LEIA-ME.

**Regra do repositório:** nenhuma ROM, save ou build com o jogo entra no git (`ports/.gitignore`).

## O que tem

- Padrão Port's Room (`GAME_START_MENU` no `game.h`): o menu é a primeira tela (Jogar, Carregar
  estado se houver, Controles, Volume, Idioma do menu PT/EN, Tela cheia, Sair). A intro só
  começa no "Jogar".
- Esc (ou Guide no controle) pausa e abre o mesmo menu (Continuar, Salvar/Carregar estado...).
  A música continua mais baixa (35%): o jogo roda sem entrada atrás da imagem congelada e volta
  exatamente para o momento da pausa ao fechar o menu (estado serializado na abertura).
- Save do cartucho (Flash RAM) em `saves/cartucho.sav`. Patch nosso
  (`n64-common/patches/0001-zelda-savetype.patch`): ROMs de MM com MD5 desconhecido (traduções e a
  build privada, que descomprime os arquivos Yaz0) continuam usando Flash RAM.
- Teclado (WASD = analógico, K = A, J = B, Q = Z, E = R, Tab = L, Enter = Start, setas = C,
  Shift = andar devagar), controles de Xbox/PlayStation, F5/F9, F11 / Alt+Enter.
- Teste sem janela no Linux: `./build_windows.sh --linux`, depois com Xvfb:
  `PORTSROOM_TESTE_A_CADA=300 build/linux/mm --teste 1500 shot rom.z64` (gera também
  `shot_inicio.bmp` com o menu inicial e `shot_menu0/1.bmp` com a pausa).

## ROM (verificada em 2026-12-11)

| ROM | SHA-1 |
|---|---|
| The Legend of Zelda: Majora's Mask (USA) — a usada | `d6133ace5afaa0882cf214cf88daba39e266c078` |

Bate com o dump conhecido "(U) [!]" do banco do mupen64plus (MD5 `2a0a8acb61538235bc1094d297fb6556`).
O jogo fica em inglês; o item Idioma troca a língua do menu do Port's Room.
