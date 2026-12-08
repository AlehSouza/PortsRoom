# Zelda: A Link to the Past — port nativo (PortsRoom)

Este diretório é uma cópia do [snesrev/zelda3](https://github.com/snesrev/zelda3)
(licença MIT, commit `45a149d`, outubro de 2026), uma reimplementação completa do jogo em C.
Não é emulação: o código do jogo roda nativamente, e a ROM é usada só uma vez para
extrair gráficos, mapas, músicas e textos para `zelda3_assets.dat`.

**Regra do repositório:** nenhuma ROM, save, asset extraído ou outro dado com copyright
entra no git (`ports/.gitignore` bloqueia). Cada jogador usa a própria ROM.

## O que mudou em relação ao upstream

- `build_windows.sh`: compila `The Legend of Zelda - A Link to the Past.exe` (64 bits) com MinGW-w64 (Linux, WSL ou CI),
  com SDL2 linkado estaticamente (sem DLL), e monta o pacote
  `dist/The Legend of Zelda - A Link to the Past.zip` com o extrator de assets (scripts Python, sem dados do jogo).
- `.github/workflows/zelda3-windows.yml`: gera esse pacote a cada push/PR.
- `LEIA-ME.txt`: instruções em português para o jogador (vai dentro do pacote).
- `assets/util.py`: mensagem clara em português quando a ROM é traduzida/modificada
  (o caso mais comum é uma tradução renomeada como "USA").
- **ROM base PT-BR**: a tradução "A Lenda de Zelda (BR)" (Kaptor-X/CBT, 1999,
  SHA1 `3B3FEB7D…`) é aceita como ROM base, no lugar da USA. Ela tem o mesmo layout da USA
  e só troca glifos da fonte por letras acentuadas. O `dialogue.txt` extraído sai legível
  (acentos reais) e recodifica para o mesmo texto do jogo (397 de 397 falas conferidas).
  A ROM tinha desenhado â e õ por cima do X e do Y, o que estragava os menus em inglês
  ("PLAõER SELECT"); movemos â e õ para slots livres da fonte e redesenhamos X e Y
  (`text_compression.LangBR_CBT`, `sprite_sheets.fix_font_br_cbt`).
- **Modo portátil**: o executável passa a rodar a partir da própria pasta. No Windows, as configurações ficam em
  `The Legend of Zelda - A Link to the Past.ini` (um `zelda3.ini` antigo é renomeado sozinho).
  Se não houver, ele cria um padrão (o ini vai embutido no `.exe` via `src/portsroom_embed.S`),
  e a pasta `saves/` é criada sozinha.
- **Build privado de arquivo único** (`build_windows.sh --private-with-assets <zelda3_assets.dat>`):
  embute os assets extraídos da SUA ROM no `.exe`, gerando `dist-private/The Legend of Zelda - A Link to the Past.exe`.
  Esse `.exe` contém dados do jogo: é só para uso pessoal e nunca pode ir para o repositório,
  o site ou outra pessoa (`dist-private/` está no `.gitignore`, e o CI nunca usa essa opção).
- **Menu inicial e de pausa** (`src/portsroom_menu.c`): é a primeira tela; o jogo (e a
  cutscene de abertura) só começa em "Jogar". Esc (ou o botão Guide do controle) pausa o jogo
  e abre o menu de novo: a imagem congela atrás e a música continua a 35% do volume.
  Itens: Jogar/Continuar, Salvar e Carregar (save state em qualquer lugar, 3 slots em
  `saves/save0..2.sav`, os mesmos do F1-F3; Carregar também aparece antes de começar),
  Controles (troca as teclas do teclado, com "Restaurar padrão") e Volume (0 a 100). Tudo fica salvo no `zelda3.ini` (`[KeyMap] Controls`,
  `[Sound] Volume`). Usa a fonte do próprio jogo. O menu é só em português.
- `saves/ref` (replays de referência, 6,4 MB) foi removido para manter o repositório leve.

## Compilar

```sh
sudo apt install mingw-w64 curl zip   # Ubuntu / WSL
ports/zelda3/build_windows.sh
```

Para Linux nativo: `sudo apt install libsdl2-dev && make zelda3` (veja `BUILDING.md`).

## Como foi verificado

- Linux: compilou sem warnings (`-Werror`), assets extraídos da ROM PT-BR, o save `.srm`
  do jogador carregou e o texto aparece com acentos ("Meu nome é Zelda", "calabouço").
- Windows: o `.exe` (PE32+ x64, GUI) compilado com MinGW-w64 e SDL2 2.30.10;
  o pacote extrai os assets corretamente. Falta rodar o `.exe` num Windows real.

## Próximos passos

1. **Tradução PT-BR revisada**: editar `assets/dialogue.txt` (já com acentos) e traduzir
   os menus que ficaram em inglês (seleção de jogador, nome, itens).
2. **Menu de configurações dentro do jogo** (hoje tudo fica no `zelda3.ini`):
   resolução, tela cheia, widescreen, shaders, trava de 60/30 fps, controles.
3. **Trava de 30 fps opcional** e opções gráficas (widescreen 16:9, shaders CRT, Mode 7 em alta).
4. **`.exe` público que extrai sozinho**: na primeira execução, pedir/achar a ROM do jogador
   e gerar os assets sem Python (portar o extrator para C, conferindo byte a byte com o
   `zelda3_assets.dat` do extrator em Python).
5. **Instalador/launcher** integrado ao lobby do site.
