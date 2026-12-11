# Rock n' Roll Racing — port para Windows (PortsRoom)

Não existe decompilação pública de Rock n' Roll Racing (dezembro de 2026), então, como no
[Metal Warriors](../metalwarriors/PORTSROOM.md), o port leva o núcleo de Super Nintendo
**embutido no próprio .exe**: o snes9x (libretro, linkado estaticamente) com o frontend SDL2
compartilhado em [`ports/snes-common`](../snes-common). Aqui ficam só as coisas do jogo:
`src/game.h` (nome, cabeçalho da ROM, cores do menu), o ícone e o LEIA-ME.

**Regra do repositório:** nenhuma ROM, save ou build com o jogo entra no git (`ports/.gitignore`).

## O que tem

- Menu inicial antes da intro (Jogar, Carregar, Controles, Volume, Tela cheia, Sair). Esc ou
  Guide pausa e abre o mesmo menu com Salvar; a música segue a 35% durante a pausa.
- 3 slots de save state em `saves/`.
- 2 jogadores na mesma pista (o segundo controle é o Jogador 2), teclas trocáveis no menu.
- Menu só em português; sem item "Idioma" (a língua vem da ROM).
- Aceita a ROM americana (nome interno `ROCK N' ROLL RACING` no cabeçalho), com ou sem cabeçalho de 512 bytes.

## Compilar

```sh
sudo apt install mingw-w64 curl zip
ports/rnrr/build_windows.sh                          # público: dist/Rock n' Roll Racing.zip
ports/rnrr/build_windows.sh --private-with-rom x.smc # PRIVADO: dist-private/, nunca publicar
ports/rnrr/build_windows.sh --linux                  # teste no Linux (libsdl2-dev)
build/linux/rnrr --teste 2400 shot rom.smc           # roda sem janela e salva prints
```
