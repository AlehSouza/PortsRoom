// Catálogo do Port's Room.
// Para adicionar um port novo, copie um bloco de JOGOS e preencha os campos.
// A página do jogo (/jogos/<id>) é gerada sozinha.
//
// release.prefixoTag: tag das releases no GitHub (ex.: "zelda3-v1.0.0").
// O site procura a release mais recente com esse prefixo e mostra o botão de download.
// Nunca coloque link para ROM ou arquivo com dados do jogo aqui.

export const REPO = "AlehSouza/PortsRoom";

export type Status = "disponivel" | "beta" | "em-andamento" | "planejado";

export type Jogo = {
  id: string;
  titulo: string;
  plataforma: string;
  ano: number;
  genero?: string;
  status: Status;
  cor: string;
  sigla: string;
  resumo: string;
  descricao: string;
  recursos: string[];
  tags: string[];
  requisitos: string[];
  precisaPython?: boolean;
  romsAceitas?: { nome: string; nota: string; sha1: string }[];
  passos: string[];
  controles?: [string, string][];
  dicas?: string[];
  creditos?: string;
  // arquivo: nome do .zip anexado à release (usado como plano B se a API do GitHub falhar).
  release?: { prefixoTag: string; arquivo: string };
};

export const STATUS: Record<Status, { rotulo: string; classe: string }> = {
  disponivel: { rotulo: "Disponível", classe: "ok" },
  beta: { rotulo: "Beta", classe: "beta" },
  "em-andamento": { rotulo: "Em andamento", classe: "dev" },
  planejado: { rotulo: "Planejado", classe: "plan" }
};

export const JOGOS: Jogo[] = [
  {
    id: "zelda-alttp",
    titulo: "The Legend of Zelda: A Link to the Past",
    plataforma: "Super Nintendo",
    ano: 1991,
    genero: "Ação e aventura",
    status: "beta",
    cor: "#3fae5a",
    sigla: "ALttP",
    resumo:
      "Reimplementação completa do jogo em C, rodando nativa no Windows. Menu próprio, saves em qualquer lugar e 60 fps travados.",
    descricao:
      "Não é emulador: o código do jogo foi reescrito em C (projeto zelda3, licença MIT) e compilado como um programa nativo de Windows. A sua ROM é usada só uma vez, para extrair gráficos, mapas, músicas e textos. Funciona com a ROM americana original ou com a tradução brasileira da Kaptor-X/CBT, com acentos.",
    recursos: [
      "Menu inicial: Jogar, Carregar, Controles e Volume",
      "Esc pausa o jogo, com Salvar e Carregar em 3 slots",
      "Save do jogo e configurações gravados automaticamente",
      "60 fps travados, a mesma taxa do SNES",
      "Tela cheia (Alt+Enter) e widescreen opcional",
      "Troca de teclas no próprio menu",
      "Controles de Xbox e PlayStation",
      "Texto em português com acentos (com a ROM PT-BR)",
      "Um único .exe de 64 bits, sem DLLs"
    ],
    tags: ["PT-BR", "60 fps", "Widescreen", "Saves em 3 slots"],
    requisitos: [
      "Windows 10 ou 11, 64 bits",
      "Nada para instalar: é só o .exe",
      "Sua própria ROM do jogo, extraída de um cartucho que você possui"
    ],
    romsAceitas: [
      {
        nome: "The Legend of Zelda: A Link to the Past (EUA), sem patch",
        nota: "O jogo fica em inglês.",
        sha1: "6D4F10A8B10E10DBE624CB23CF03B88BB8252973"
      },
      {
        nome: "A Lenda de Zelda (BR), tradução Kaptor-X/CBT (1999)",
        nota: "O jogo fica em português, com acentos.",
        sha1: "3B3FEB7D34AA7EF3A544157A584131A07D99B98A"
      }
    ],
    passos: [
      "Baixe o pacote .zip no botão lá em cima e extraia numa pasta só dele (por exemplo, Documentos\\Zelda).",
      "Abra \"The Legend of Zelda - A Link to the Past.exe\". Se o Windows avisar que protegeu o computador, clique em \"Mais informações\" e \"Executar assim mesmo\".",
      "Na primeira vez, o jogo pede a sua ROM (.sfc ou .smc). Escolha o arquivo e espere alguns segundos.",
      "Pronto: o jogo abre no menu. Daqui em diante a ROM não é mais necessária."
    ],
    controles: [
      ["Setas", "Direcional"],
      ["X", "Botão A"],
      ["Z", "Botão B"],
      ["S", "Botão X"],
      ["A", "Botão Y"],
      ["C / V", "L / R"],
      ["Enter", "Start"],
      ["Shift direito", "Select"],
      ["Esc", "Pausa (Salvar, Carregar, Controles, Volume)"],
      ["F1 a F3", "Carregar slot 1 a 3"],
      ["Alt+Enter", "Tela cheia"]
    ],
    dicas: [
      "Os saves ficam na pasta saves\\ dentro do jogo. Para levar o progresso para outro PC, copie essa pasta.",
      "Tem um save de emulador (.srm de 8 KB, do SNES9x, bsnes etc.)? Copie ele para saves\\sram.dat e continue de onde parou.",
      "Tamanho da janela, widescreen (ExtendedAspectRatio), tela cheia e shaders ficam em \"The Legend of Zelda - A Link to the Past.ini\". Dá para editar no Bloco de Notas.",
      "Esta é uma versão de testes. Se algo der errado, abra uma issue no GitHub contando o que aconteceu."
    ],
    creditos:
      "Baseado no projeto snesrev/zelda3 (licença MIT). Adaptação, menu em português e pacote para Windows pelo Port's Room.",
    release: { prefixoTag: "zelda3-v", arquivo: "PortsRoom-Zelda-ALttP-Windows-x64.zip" }
  },
  {
    id: "zombies-ate-my-neighbors",
    titulo: "Zombies Ate My Neighbors",
    plataforma: "Super Nintendo",
    ano: 1993,
    genero: "Ação, co-op para 2 jogadores",
    status: "beta",
    cor: "#6ac44a",
    sigla: "ZAMN",
    resumo:
      "O clássico da LucasArts e Konami num .exe só para Windows, com menu em português, co-op local para 2 jogadores e saves em qualquer lugar.",
    descricao:
      "Ainda não existe uma decompilação pública de Zombies Ate My Neighbors, então este port leva o núcleo de Super Nintendo snes9x embutido dentro do próprio .exe, com o menu e os controles do Port's Room por cima. Para você é um programa normal de Windows: abre, escolhe Jogar e pronto. Uma recompilação estática para código nativo está nos planos.",
    recursos: [
      "Menu inicial: Jogar, Carregar, Controles, Volume e Tela cheia",
      "Esc pausa o jogo, com a música baixinha ao fundo",
      "Salvar e Carregar em 3 slots, em qualquer ponto da fase",
      "Co-op local: teclas próprias para o Jogador 1 e o Jogador 2",
      "Troca de teclas no próprio menu",
      "Controles de Xbox e PlayStation (o segundo controle é o Jogador 2)",
      "Um único .exe de 64 bits, sem DLLs"
    ],
    tags: ["2 jogadores", "Saves em 3 slots", "Menu PT-BR"],
    requisitos: [
      "Windows 10 ou 11, 64 bits",
      "Nada para instalar: é só o .exe",
      "Sua própria ROM do jogo, extraída de um cartucho que você possui"
    ],
    romsAceitas: [
      {
        nome: "Zombies Ate My Neighbors (EUA)",
        nota: "Com ou sem o cabeçalho de 512 bytes.",
        sha1: "1BE79496D7A38B293D6A5D9FBA0E16F3CB37D5FF"
      }
    ],
    passos: [
      "Baixe o pacote .zip no botão lá em cima e extraia numa pasta só dele.",
      "Abra \"Zombies Ate My Neighbors.exe\". Se o Windows avisar que protegeu o computador, clique em \"Mais informações\" e \"Executar assim mesmo\".",
      "Na primeira vez, o jogo pede a sua ROM (.sfc ou .smc). Se ela estiver na mesma pasta do .exe, ele usa sozinho.",
      "Pronto: o jogo abre no menu. Escolha Jogar."
    ],
    controles: [
      ["W A S D", "Jogador 1: andar"],
      ["J / K", "Jogador 1: atirar (Y) / usar item (B)"],
      ["U / I / Q / E", "Jogador 1: X / A / L / R"],
      ["Enter / Tab", "Jogador 1: Start / Select"],
      ["Setas", "Jogador 2: andar"],
      ["1 / 2 (numérico)", "Jogador 2: atirar (Y) / usar item (B)"],
      ["4 / 5 / 7 / 9 (numérico)", "Jogador 2: X / A / L / R"],
      ["Enter / + (numérico)", "Jogador 2: Start / Select"],
      ["Esc", "Pausa (Salvar, Carregar, Controles, Volume)"],
      ["Alt+Enter ou F11", "Tela cheia"]
    ],
    dicas: [
      "Os saves ficam na pasta saves\\ ao lado do jogo. Para levar o progresso para outro PC, copie essa pasta.",
      "Volume, tela cheia, tamanho da janela e teclas ficam em \"Zombies Ate My Neighbors.ini\". Dá para editar no Bloco de Notas.",
      "Esta é uma versão de testes. Se algo der errado, abra uma issue no GitHub contando o que aconteceu."
    ],
    creditos:
      "Roda no núcleo snes9x (licença não comercial). Menu em português, co-op e pacote para Windows pelo Port's Room. Zombies Ate My Neighbors é da LucasArts e Konami.",
    release: { prefixoTag: "zamn-v", arquivo: "PortsRoom-ZAMN-Windows-x64.zip" }
  },
  {
    id: "metal-warriors",
    titulo: "Metal Warriors",
    plataforma: "Super Nintendo",
    ano: 1995,
    genero: "Ação com robôs, versus para 2 jogadores",
    status: "beta",
    cor: "#f8a040",
    sigla: "MW",
    resumo:
      "Os robôs gigantes da LucasArts e Konami num .exe só para Windows, com menu em português, versus local para 2 jogadores e saves em qualquer lugar.",
    descricao:
      "Ainda não existe uma decompilação pública de Metal Warriors, então este port leva o núcleo de Super Nintendo snes9x embutido dentro do próprio .exe, com o menu e os controles do Port's Room por cima (o mesmo do Zombies Ate My Neighbors). Funciona com a ROM americana e com traduções feitas em cima dela, como a tradução em português do Brasil.",
    recursos: [
      "Menu inicial: Jogar, Carregar, Controles, Volume e Tela cheia",
      "Esc pausa o jogo, com a música baixinha ao fundo",
      "Salvar e Carregar em 3 slots, em qualquer ponto da missão",
      "Modo versus: teclas próprias para o Jogador 1 e o Jogador 2",
      "Troca de teclas no próprio menu",
      "Controles de Xbox e PlayStation (o segundo controle é o Jogador 2)",
      "Um único .exe de 64 bits, sem DLLs"
    ],
    tags: ["2 jogadores", "Saves em 3 slots", "Menu PT-BR"],
    requisitos: [
      "Windows 10 ou 11, 64 bits",
      "Nada para instalar: é só o .exe",
      "Sua própria ROM do jogo, extraída de um cartucho que você possui"
    ],
    romsAceitas: [
      {
        nome: "Metal Warriors (EUA)",
        nota: "Com ou sem o cabeçalho de 512 bytes. Traduções feitas sobre a versão americana (ex.: PT-BR) também funcionam.",
        sha1: "BCF0A4D5370547C9D6E5317210E12BDEA3994F15"
      }
    ],
    passos: [
      "Baixe o pacote .zip no botão lá em cima e extraia numa pasta só dele.",
      "Abra \"Metal Warriors.exe\". Se o Windows avisar que protegeu o computador, clique em \"Mais informações\" e \"Executar assim mesmo\".",
      "Na primeira vez, o jogo pede a sua ROM (.sfc ou .smc). Se ela estiver na mesma pasta do .exe, ele usa sozinho.",
      "Pronto: o jogo abre no menu. Escolha Jogar."
    ],
    controles: [
      ["W A S D", "Jogador 1: andar e mirar"],
      ["J / K", "Jogador 1: atirar (Y) / jato (B)"],
      ["U / I", "Jogador 1: ações do robô (X / A)"],
      ["Q / E", "Jogador 1: arma coletada (L) / escudo (R)"],
      ["Tab / Enter", "Jogador 1: sair ou entrar no robô (Select) / Start"],
      ["Setas", "Jogador 2: andar e mirar"],
      ["1 / 2 (numérico)", "Jogador 2: atirar (Y) / jato (B)"],
      ["4 / 5 / 7 / 9 (numérico)", "Jogador 2: X / A / L / R"],
      ["+ / Enter (numérico)", "Jogador 2: Select / Start"],
      ["Esc", "Pausa (Salvar, Carregar, Controles, Volume)"],
      ["Alt+Enter ou F11", "Tela cheia"]
    ],
    dicas: [
      "Os saves ficam na pasta saves\\ ao lado do jogo. Para levar o progresso para outro PC, copie essa pasta.",
      "Volume, tela cheia, tamanho da janela e teclas ficam em \"Metal Warriors.ini\". Dá para editar no Bloco de Notas.",
      "Esta é uma versão de testes. Se algo der errado, abra uma issue no GitHub contando o que aconteceu."
    ],
    creditos:
      "Roda no núcleo snes9x (licença não comercial). Menu em português, versus e pacote para Windows pelo Port's Room. Metal Warriors é da LucasArts e Konami.",
    release: { prefixoTag: "metalwarriors-v", arquivo: "PortsRoom-MetalWarriors-Windows-x64.zip" }
  },
  {
    id: "zelda-ocarina-of-time",
    titulo: "The Legend of Zelda: Ocarina of Time",
    plataforma: "Nintendo 64",
    ano: 1998,
    genero: "Ação e aventura",
    status: "beta",
    cor: "#4f86e8",
    sigla: "OoT",
    resumo:
      "O Zelda de Nintendo 64 num .exe só para Windows, com gráficos em alta resolução, saves em qualquer lugar e controle de Xbox ou PlayStation.",
    descricao:
      "Este port leva o núcleo de Nintendo 64 mupen64plus-next (com o renderizador GLideN64) embutido dentro do próprio .exe, com um frontend do Port's Room por cima. Para você é um programa normal de Windows: abre e o jogo começa. Funciona com a ROM original e com traduções e hacks feitos em cima dela, como a tradução em português do Brasil.",
    recursos: [
      "Renderização em 1280x960 (dá para mudar no .ini)",
      "Save do jogo gravado automaticamente",
      "F5 / F9: salvar e carregar em qualquer ponto",
      "Esc pausa o jogo e abre o menu, com troca de teclas",
      "Tela cheia (Alt+Enter ou F11)",
      "Controles de Xbox e PlayStation, analógico direito nos botões C",
      "Um único .exe de 64 bits, sem DLLs"
    ],
    tags: ["PT-BR", "Alta resolução", "Saves em qualquer lugar"],
    requisitos: [
      "Windows 10 ou 11, 64 bits",
      "Placa de vídeo com OpenGL 3.3",
      "Nada para instalar: é só o .exe",
      "Sua própria ROM do jogo, extraída de um cartucho que você possui"
    ],
    romsAceitas: [
      {
        nome: "Ocarina of Time Redux (T1.8), tradução PT-BR",
        nota: "A versão testada. Texto em português com acentos.",
        sha1: "DB757847A2A506D9012C104C7AC2B10C87026CB5"
      },
      {
        nome: "The Legend of Zelda: Ocarina of Time (EUA) v1.0",
        nota: "O jogo fica em inglês.",
        sha1: "AD69C91157F6705E8AB06C79FE08AAD47BB57BA7"
      }
    ],
    passos: [
      "Baixe o pacote .zip no botão lá em cima e extraia numa pasta só dele.",
      "Abra \"The Legend of Zelda - Ocarina of Time.exe\". Se o Windows avisar que protegeu o computador, clique em \"Mais informações\" e \"Executar assim mesmo\".",
      "Na primeira vez, o jogo pede a sua ROM (.z64, .n64 ou .v64). Se ela estiver na mesma pasta do .exe, ele usa sozinho.",
      "Pronto: o jogo começa direto."
    ],
    controles: [
      ["W A S D", "Analógico (Shift esquerdo anda devagar)"],
      ["K / J", "Botão A (ação) / Botão B (espada)"],
      ["Q / E / Tab", "Z (mirar) / R (escudo) / L (mapa)"],
      ["Setas", "Botões C (itens e Navi)"],
      ["Enter", "Start (menu do jogo)"],
      ["Esc", "Pausa (Controles, Volume, Salvar, Carregar)"],
      ["F5 / F9", "Salvar / carregar estado"],
      ["Alt+Enter ou F11", "Tela cheia"]
    ],
    dicas: [
      "O save do jogo fica em saves\\cartucho.sav ao lado do .exe. Para levar o progresso para outro PC, copie a pasta saves.",
      "As teclas se trocam no menu do Esc. Volume, tela cheia e resolução também ficam em \"The Legend of Zelda - Ocarina of Time.ini\".",
      "Esta é uma versão de testes. Se algo der errado, abra uma issue no GitHub contando o que aconteceu."
    ],
    creditos:
      "Roda no núcleo mupen64plus-next com GLideN64 (GPLv2). Frontend e pacote para Windows pelo Port's Room. Tradução PT-BR do romsportugues.com. The Legend of Zelda é da Nintendo.",
    release: { prefixoTag: "oot-v", arquivo: "PortsRoom-OoT-Windows-x64.zip" }
  },
  {
    id: "zelda-majoras-mask",
    titulo: "The Legend of Zelda: Majora's Mask",
    plataforma: "Nintendo 64",
    ano: 2000,
    genero: "Ação e aventura",
    status: "beta",
    cor: "#8e3fb8",
    sigla: "MM",
    resumo:
      "Três dias até a lua cair, agora num .exe só para Windows: menu do Port's Room, gráficos em alta resolução, saves em qualquer lugar e controle de Xbox ou PlayStation.",
    descricao:
      "Este port leva o núcleo de Nintendo 64 mupen64plus-next (com o renderizador GLideN64) embutido dentro do próprio .exe, com o menu do Port's Room por cima. Para você é um programa normal de Windows: abre no menu, e a intro só começa quando você escolhe Jogar. Feito com a ROM americana do jogo.",
    recursos: [
      "Menu inicial: Jogar, Controles, Volume, Idioma e Tela cheia",
      "Esc pausa com a música mais baixa, sem perder o momento",
      "Renderização em 1280x960 (dá para mudar no .ini)",
      "Save do jogo (Canção do Tempo e corujas) gravado automaticamente",
      "F5 / F9: salvar e carregar em qualquer ponto",
      "Controles de Xbox e PlayStation, analógico direito nos botões C",
      "Um único .exe de 64 bits, sem DLLs"
    ],
    tags: ["Alta resolução", "Saves em qualquer lugar", "Menu do Port's Room"],
    requisitos: [
      "Windows 10 ou 11, 64 bits",
      "Placa de vídeo com OpenGL 3.3",
      "Nada para instalar: é só o .exe",
      "Sua própria ROM do jogo, extraída de um cartucho que você possui"
    ],
    romsAceitas: [
      {
        nome: "The Legend of Zelda: Majora's Mask (EUA)",
        nota: "A versão testada. O jogo fica em inglês.",
        sha1: "D6133ACE5AFAA0882CF214CF88DABA39E266C078"
      }
    ],
    passos: [
      "Baixe o pacote .zip no botão lá em cima e extraia numa pasta só dele.",
      "Abra \"The Legend of Zelda - Majora's Mask.exe\". Se o Windows avisar que protegeu o computador, clique em \"Mais informações\" e \"Executar assim mesmo\".",
      "Na primeira vez, o jogo pede a sua ROM (.z64, .n64 ou .v64). Se ela estiver na mesma pasta do .exe, ele usa sozinho.",
      "No menu do Port's Room, escolha Jogar."
    ],
    controles: [
      ["W A S D", "Analógico (Shift esquerdo anda devagar)"],
      ["K / J", "Botão A (ação) / Botão B (espada)"],
      ["Q / E / Tab", "Z (mirar) / R (escudo) / L"],
      ["Setas", "Botões C (itens, máscaras e Tatl)"],
      ["Enter", "Start (menu do jogo)"],
      ["Esc", "Pausa (Salvar, Carregar, Controles, Volume, Idioma)"],
      ["F5 / F9", "Salvar / carregar estado"],
      ["Alt+Enter ou F11", "Tela cheia"]
    ],
    dicas: [
      "O save do jogo fica em saves\\cartucho.sav ao lado do .exe. Para levar o progresso para outro PC, copie a pasta saves.",
      "As teclas se trocam no menu (Controles). Volume, idioma, tela cheia e resolução também ficam em \"The Legend of Zelda - Majora's Mask.ini\".",
      "Esta é uma versão de testes. Se algo der errado, abra uma issue no GitHub contando o que aconteceu."
    ],
    creditos:
      "Roda no núcleo mupen64plus-next com GLideN64 (GPLv2). Frontend e pacote para Windows pelo Port's Room. The Legend of Zelda é da Nintendo.",
    release: { prefixoTag: "mm-v", arquivo: "PortsRoom-MM-Windows-x64.zip" }
  },
  {
    id: "biker-mice-from-mars",
    titulo: "Biker Mice from Mars",
    plataforma: "Super Nintendo",
    ano: 1994,
    genero: "Corrida de combate, 2 jogadores em tela dividida",
    status: "beta",
    cor: "#ffc828",
    sigla: "BMM",
    resumo:
      "Os ratos motoqueiros de Marte num .exe só para Windows, com menu em português, corrida em tela dividida para 2 jogadores e saves em qualquer lugar.",
    descricao:
      "Ainda não existe uma decompilação pública de Biker Mice from Mars, então este port leva o núcleo de Super Nintendo snes9x embutido dentro do próprio .exe, com o menu e os controles do Port's Room por cima (o mesmo do Metal Warriors e do Zombies Ate My Neighbors). Funciona com a ROM americana e com traduções feitas em cima dela, como a tradução em português do Brasil.",
    recursos: [
      "Menu inicial: Jogar, Carregar, Controles, Volume e Tela cheia",
      "Esc pausa o jogo, com a música baixinha ao fundo",
      "Salvar e Carregar em 3 slots, no meio de qualquer corrida",
      "2 jogadores em tela dividida, cada um com as próprias teclas",
      "Troca de teclas no próprio menu",
      "Controles de Xbox e PlayStation (o segundo controle é o Jogador 2)",
      "Um único .exe de 64 bits, sem DLLs"
    ],
    tags: ["2 jogadores", "Saves em 3 slots", "Menu PT-BR"],
    requisitos: [
      "Windows 10 ou 11, 64 bits",
      "Nada para instalar: é só o .exe",
      "Sua própria ROM do jogo (americana ou tradução feita sobre ela), extraída de um cartucho que você possui"
    ],
    passos: [
      "Baixe o pacote .zip no botão lá em cima e extraia numa pasta só dele.",
      "Abra \"Biker Mice from Mars.exe\". Se o Windows avisar que protegeu o computador, clique em \"Mais informações\" e \"Executar assim mesmo\".",
      "Na primeira vez, o jogo pede a sua ROM (.sfc ou .smc). Se ela estiver na mesma pasta do .exe, ele usa sozinho.",
      "Pronto: o jogo abre no menu. Escolha Jogar."
    ],
    controles: [
      ["W A S D", "Jogador 1: direcional"],
      ["K / J / I / U", "Jogador 1: botões B / Y / A / X"],
      ["Q / E", "Jogador 1: L / R"],
      ["Tab / Enter", "Jogador 1: Select / Start"],
      ["Setas", "Jogador 2: direcional"],
      ["2 / 1 / 5 / 4 (numérico)", "Jogador 2: B / Y / A / X"],
      ["7 / 9 (numérico)", "Jogador 2: L / R"],
      ["+ / Enter (numérico)", "Jogador 2: Select / Start"],
      ["Esc", "Pausa (Salvar, Carregar, Controles, Volume)"],
      ["Alt+Enter ou F11", "Tela cheia"]
    ],
    dicas: [
      "Os saves ficam na pasta saves\\ ao lado do jogo. Para levar o progresso para outro PC, copie essa pasta.",
      "Volume, tela cheia, tamanho da janela e teclas ficam em \"Biker Mice from Mars.ini\". Dá para editar no Bloco de Notas.",
      "Esta é uma versão de testes. Se algo der errado, abra uma issue no GitHub contando o que aconteceu."
    ],
    creditos:
      "Roda no núcleo snes9x (licença não comercial). Menu em português, 2 jogadores e pacote para Windows pelo Port's Room. Biker Mice from Mars é da Brentwood Television Funnies e Konami.",
    release: { prefixoTag: "bikermice-v", arquivo: "PortsRoom-BikerMice-Windows-x64.zip" }
  },
  {
    id: "rock-n-roll-racing",
    titulo: "Rock n' Roll Racing",
    plataforma: "Super Nintendo",
    ano: 1993,
    genero: "Corrida de combate, 2 jogadores",
    status: "beta",
    cor: "#ffd040",
    sigla: "RR",
    resumo:
      "O clássico de corrida com tiros e heavy metal da Blizzard num .exe só para Windows, com menu em português, 2 jogadores e saves em qualquer lugar.",
    descricao:
      "Ainda não existe uma decompilação pública de Rock n' Roll Racing, então este port leva o núcleo de Super Nintendo snes9x embutido dentro do próprio .exe, com o menu e os controles do Port's Room por cima (o mesmo do Metal Warriors). Funciona com a ROM americana e com traduções feitas em cima dela.",
    recursos: [
      "Menu inicial: Jogar, Carregar, Controles, Volume e Tela cheia",
      "Esc pausa o jogo, com a música baixinha ao fundo",
      "Salvar e Carregar em 3 slots, em qualquer ponto",
      "2 jogadores na mesma pista, com teclas próprias para cada um",
      "Troca de teclas no próprio menu",
      "Controles de Xbox e PlayStation (o segundo controle é o Jogador 2)",
      "Um único .exe de 64 bits, sem DLLs"
    ],
    tags: ["2 jogadores", "Saves em 3 slots", "Menu PT-BR"],
    requisitos: [
      "Windows 10 ou 11, 64 bits",
      "Nada para instalar: é só o .exe",
      "Sua própria ROM do jogo, extraída de um cartucho que você possui"
    ],
    romsAceitas: [
      {
        nome: "Rock n' Roll Racing (EUA)",
        nota: "Com ou sem o cabeçalho de 512 bytes. Traduções feitas sobre a versão americana também funcionam.",
        sha1: "4B1BF6BE051A68C11B08B3700F9E2CBEEC410322"
      }
    ],
    passos: [
      "Baixe o pacote .zip no botão lá em cima e extraia numa pasta só dele.",
      "Abra \"Rock n' Roll Racing.exe\". Se o Windows avisar que protegeu o computador, clique em \"Mais informações\" e \"Executar assim mesmo\".",
      "Na primeira vez, o jogo pede a sua ROM (.sfc ou .smc). Se ela estiver na mesma pasta do .exe, ele usa sozinho.",
      "Pronto: o jogo abre no menu. Escolha Jogar."
    ],
    controles: [
      ["W A S D", "Jogador 1: direcional"],
      ["J / K", "Jogador 1: botões Y / B"],
      ["U / I", "Jogador 1: botões X / A"],
      ["Q / E", "Jogador 1: botões L / R"],
      ["Tab / Enter", "Jogador 1: Select / Start"],
      ["Setas", "Jogador 2: direcional"],
      ["1 / 2 / 4 / 5 (numérico)", "Jogador 2: Y / B / X / A"],
      ["7 / 9 (numérico)", "Jogador 2: L / R"],
      ["+ / Enter (numérico)", "Jogador 2: Select / Start"],
      ["Esc", "Pausa (Salvar, Carregar, Controles, Volume)"],
      ["Alt+Enter ou F11", "Tela cheia"]
    ],
    dicas: [
      "Os saves ficam na pasta saves\\ ao lado do jogo. Para levar o progresso para outro PC, copie essa pasta.",
      "Volume, tela cheia, tamanho da janela e teclas ficam em \"Rock n' Roll Racing.ini\". Dá para editar no Bloco de Notas.",
      "Esta é uma versão de testes. Se algo der errado, abra uma issue no GitHub contando o que aconteceu."
    ],
    creditos:
      "Roda no núcleo snes9x (licença não comercial). Menu em português, 2 jogadores e pacote para Windows pelo Port's Room. Rock n' Roll Racing é da Blizzard Entertainment e Interplay.",
    release: { prefixoTag: "rnrr-v", arquivo: "PortsRoom-RockNRollRacing-Windows-x64.zip" }
  },
  {
    id: "soul-reaver",
    titulo: "Legacy of Kain: Soul Reaver",
    plataforma: "PlayStation",
    ano: 1999,
    genero: "Ação e aventura",
    status: "beta",
    cor: "#1f8a80",
    sigla: "SR",
    resumo:
      "O primeiro PlayStation do Port's Room: Raziel em Nosgoth num .exe para Windows, com menu do Port's Room, 3D em dobro de resolução, saves em qualquer lugar e controle de Xbox ou PlayStation.",
    descricao:
      "Este port leva o núcleo de PlayStation PCSX-ReARMed embutido dentro do próprio .exe, com o menu do Port's Room por cima. A BIOS do PlayStation é emulada, então você só precisa do seu CD do jogo (a imagem .cue/.bin, .chd ou .pbp). Abre no menu, e a intro só começa quando você escolhe Jogar. Feito e testado com o CD americano (SLUS-00708).",
    recursos: [
      "Menu inicial: Jogar, Controles, Volume, Idioma, Gráficos e Tela cheia",
      "Esc pausa com a música mais baixa, sem perder o momento",
      "3D com o dobro da resolução do PlayStation (ou o visual original)",
      "Cartão de memória salvo automaticamente ao lado do jogo",
      "F5 / F9: salvar e carregar em qualquer ponto",
      "Controles de Xbox e PlayStation com analógico e vibração",
      "Não precisa de BIOS: um único .exe de 64 bits, sem DLLs"
    ],
    tags: ["Primeiro de PS1", "Saves em qualquer lugar", "Menu do Port's Room"],
    requisitos: [
      "Windows 10 ou 11, 64 bits",
      "Qualquer placa de vídeo (o PlayStation é desenhado no processador)",
      "Nada para instalar: é só o .exe",
      "Sua própria imagem do CD do jogo, feita de um disco que você possui"
    ],
    romsAceitas: [
      {
        nome: "Legacy of Kain: Soul Reaver (EUA) — arquivo .bin",
        nota: "A versão testada (SLUS-00708). Escolha o .cue que acompanha o .bin. O jogo fica em inglês.",
        sha1: "A7B4A52966DB2576995C7B8236CA6D472DC33BCB"
      }
    ],
    passos: [
      "Baixe o pacote .zip no botão lá em cima e extraia numa pasta só dele.",
      "Coloque o seu jogo (.cue e .bin) nessa pasta ou numa pasta dentro dela. Se preferir, deixe onde está: o jogo pergunta onde ele fica.",
      "Abra \"Legacy of Kain - Soul Reaver.exe\". Se o Windows avisar que protegeu o computador, clique em \"Mais informações\" e \"Executar assim mesmo\".",
      "No menu do Port's Room, escolha Jogar."
    ],
    controles: [
      ["W A S D", "Andar (Alt esquerdo anda devagar)"],
      ["Espaço", "X: pular e planar"],
      ["J / K / L", "Quadrado (ação/atacar) / Bola (devorar alma) / Triângulo (golpe fatal)"],
      ["C / Shift", "L1 (agachar) / R1 (andar furtivo)"],
      ["Q / E", "L2 / R2: girar a câmera"],
      ["Enter / Tab", "Start (menu do jogo) / Select (glifos)"],
      ["Esc", "Pausa (Salvar, Carregar, Controles, Volume, Idioma, Gráficos)"],
      ["F5 / F9", "Salvar / carregar estado"],
      ["Alt+Enter ou F11", "Tela cheia"]
    ],
    dicas: [
      "O save do jogo (Start > Save Game) fica em saves\\cartao-de-memoria.mcd ao lado do .exe. Para levar o progresso para outro PC, copie a pasta saves.",
      "Se tiver a BIOS de um PlayStation seu (ex.: scph1001.bin), coloque na pasta bios ao lado do .exe e ela é usada no lugar da emulada.",
      "As teclas se trocam no menu (Controles). Volume, idioma, gráficos e tela cheia também ficam em \"Legacy of Kain - Soul Reaver.ini\".",
      "Esta é uma versão de testes. Se algo der errado, abra uma issue no GitHub contando o que aconteceu."
    ],
    creditos:
      "Roda no núcleo de PlayStation PCSX-ReARMed (GPLv2). Frontend e pacote para Windows pelo Port's Room. Legacy of Kain: Soul Reaver é da Crystal Dynamics e Eidos (hoje Square Enix / Embracer).",
    release: { prefixoTag: "soulreaver-v", arquivo: "PortsRoom-SoulReaver-Windows-x64.zip" }
  },
  {
    id: "god-of-war-ghost-of-sparta",
    titulo: "God of War: Ghost of Sparta",
    plataforma: "PSP",
    ano: 2010,
    genero: "Ação e aventura",
    status: "beta",
    cor: "#b3261e",
    sigla: "GoS",
    resumo:
      "O primeiro PSP do Port's Room: Kratos em Atlântida e Esparta num .exe para Windows, com menu do Port's Room, 3D em até 4x a resolução do PSP, saves em qualquer lugar e controle de Xbox ou PlayStation.",
    descricao:
      "Este port leva o núcleo de PSP PPSSPP embutido dentro do próprio .exe, com o menu do Port's Room por cima. Você só precisa da sua ISO do UMD: ela fica fora do .exe (são 1,7 GB) e o jogo acha sozinho se estiver na mesma pasta. Abre no menu, e a abertura só começa quando você escolhe Jogar. Feito para o UMD americano (UCUS-98737), que tem inglês, francês e espanhol.",
    recursos: [
      "Menu inicial: Jogar, Controles, Volume, Idioma do menu e do jogo, Resolução e Tela cheia",
      "Esc pausa com a música mais baixa, sem perder o momento",
      "3D em 2x, 3x ou 4x a resolução do PSP",
      "Saves do jogo guardados ao lado do .exe",
      "F5 / F9: salvar e carregar em qualquer ponto",
      "Controles de Xbox e PlayStation, com esquiva no analógico direito",
      "Um único .exe de 64 bits, sem DLLs"
    ],
    tags: ["Primeiro de PSP", "Saves em qualquer lugar", "Menu do Port's Room"],
    requisitos: [
      "Windows 10 ou 11, 64 bits",
      "Placa de vídeo com OpenGL 3.3 (qualquer uma dos últimos 10 anos)",
      "Nada para instalar: é só o .exe",
      "Sua própria imagem do UMD do jogo, feita de um disco que você possui"
    ],
    romsAceitas: [
      {
        nome: "God of War: Ghost of Sparta (EUA) — arquivo .iso",
        nota: "A versão do port (UCUS-98737, 1.747.714.048 bytes). Também aceita .cso ou .chd feitos dela. O UMD não tem português: o idioma do jogo é inglês, francês ou espanhol.",
        sha1: "3238B23F3F99E6D7B598D7703B53A4F5437D0B6C"
      }
    ],
    passos: [
      "Baixe o pacote .zip no botão lá em cima e extraia numa pasta só dele.",
      "Coloque a sua ISO nessa pasta (ou numa pasta dentro dela). Se preferir, deixe onde está: o jogo pergunta onde ela fica.",
      "Abra \"God of War - Ghost of Sparta.exe\". Se o Windows avisar que protegeu o computador, clique em \"Mais informações\" e \"Executar assim mesmo\".",
      "No menu do Port's Room, escolha o idioma do jogo e depois Jogar."
    ],
    controles: [
      ["W A S D", "Analógico (Alt esquerdo anda devagar)"],
      ["Espaço", "X: pular"],
      ["J / K", "Quadrado (ataque leve) / Triângulo (ataque forte)"],
      ["L", "Bola: agarrar e usar"],
      ["Shift / Q", "R (defender) / L (magia: segure e aperte outro botão)"],
      ["E", "L+R: esquivar (junto com W A S D)"],
      ["Setas", "Direcional"],
      ["Enter / Tab", "Start (pausa do jogo) / Select"],
      ["Esc", "Pausa (Salvar, Carregar, Controles, Volume, Idioma, Resolução)"],
      ["F5 / F9", "Salvar / carregar estado"],
      ["Alt+Enter ou F11", "Tela cheia"]
    ],
    dicas: [
      "Os saves do jogo ficam em saves\\PSP\\SAVEDATA ao lado do .exe. Para levar o progresso para outro PC, copie a pasta saves.",
      "A pasta sistema guarda arquivos do núcleo PPSSPP (fontes do PSP e correções por jogo). Se apagar, ele cria de novo.",
      "As teclas se trocam no menu (Controles). Volume, idiomas, resolução e tela cheia também ficam em \"God of War - Ghost of Sparta.ini\".",
      "Esta é uma versão de testes. Se algo der errado, abra uma issue no GitHub contando o que aconteceu."
    ],
    creditos:
      "Roda no núcleo de PSP PPSSPP (GPLv2+). Frontend e pacote para Windows pelo Port's Room. God of War é da Sony Interactive Entertainment e do Ready at Dawn.",
    release: { prefixoTag: "gow-v", arquivo: "PortsRoom-GoW-GhostOfSparta-Windows-x64.zip" }
  }
];

// Ideias para os próximos ports. Aparecem como "slots livres" na estante.
export const EM_BREVE = [
  { plataforma: "SNES", texto: "Próximo port" },
  { plataforma: "Mega Drive", texto: "Em votação" },
  { plataforma: "PS1", texto: "Mais jogos em votação" }
];
