# Legacy of Kain: Soul Reaver — port para Windows (PortsRoom)

Primeiro port de PlayStation do Port's Room: **núcleo de PS1 embutido no .exe**
([PCSX-ReARMed](https://github.com/libretro/pcsx_rearmed), GPLv2, commit `7392607`, GPU por
software com SSE, recompilador lightrec, BIOS emulada em HLE) com o frontend SDL2 do Port's Room.
Núcleo, frontend e build ficam em [`ports/psx-common`](../psx-common); aqui ficam só `src/game.h`,
o ícone e o LEIA-ME.

**Regra do repositório:** nenhuma imagem de CD, save ou build com o jogo entra no git (`ports/.gitignore`).

## Por que núcleo embutido e não a decomp

- [Gh0stBlade/KAIN2](https://github.com/Gh0stBlade/KAIN2) (decomp com port de PC): parada desde
  abril de 2024, 444 funções ainda `UNIMPLEMENTED()`, só compila em 32 bits. Não dá para jogar inteiro.
- [fmil95/soul-re](https://github.com/fmil95/soul-re): decomp "matching" do protótipo, sem port de PC.
- Quando alguma delas ficar completa, dá para trocar o núcleo mantendo o mesmo menu e o mesmo .exe.

## O que tem

- Padrão Port's Room: o menu é a primeira tela (Jogar, Carregar estado se houver, Controles,
  Volume, Idioma do menu PT/EN, Gráficos Nítidos/Originais, Tela cheia, Sair). A intro só começa no "Jogar".
- Esc (ou Guide no controle) pausa e abre o mesmo menu. A música continua a 35%: o jogo roda sem
  entrada atrás da imagem congelada e volta exatamente para o momento da pausa (estado serializado).
  A renderização em thread do núcleo fica desligada para a primeira imagem depois da volta não ser velha.
- Cartão de memória 1 em `saves/cartao-de-memoria.mcd` (gravado 3 s depois de mudar e ao sair).
- DualShock na porta 1 (o núcleo liga o modo analógico sozinho); teclado manda as direções para o
  analógico e para o direcional. Rótulos e teclas padrão do jogo em `src/game.h`.
- O .exe não carrega o CD (683 MB): acha um .cue/.chd/.pbp/.bin ao lado do .exe (ou numa pasta
  dentro), senão pergunta e guarda o caminho no .ini. Confere o código do disco (SLUS00708).
- BIOS real opcional na pasta `bios/`.

## Teste sem janela (Linux)

```
./build_windows.sh --linux
PORTSROOM_TESTE_A_CADA=500 build/linux/soulreaver --teste 6000 shot "/caminho/Soul Reaver.cue"
```

Gera `shot_NNNNN.bmp`, `shot_inicio.bmp` (menu inicial), `shot_menu0/1.bmp` (pausa e controles) e
confere que a pausa volta ao mesmo quadro. `PORTSROOM_TESTE_TECLAS="2500:S,2510:,2800:X,..."`
aperta botões (X, Q=quadrado, O=bola, T=triângulo, S=Start, E=Select, 1-4=L1/R1/L2/R2, U/D/L/R);
`PORTSROOM_TESTE_SALVAR_EM=N` grava um estado no quadro N e `PORTSROOM_TESTE_CARREGAR=1` começa dele.

Verificado em 2026-12-11: logos, FMV, título, Start Game, cutscene do Submundo, Raziel andando e
"Save Game" gravando no cartão (arquivo SOUL REAVER A).

## Disco (verificado em 2026-12-11)

| Arquivo | SHA-1 |
|---|---|
| Legacy of Kain - Soul Reaver (USA).bin (683.030.208 bytes, 1 faixa MODE2/2352) | `a7b4a52966db2576995c7b8236ca6d472dc33bcb` |
