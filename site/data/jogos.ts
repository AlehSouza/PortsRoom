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
      "Python 3, só na primeira vez, para extrair os dados da sua ROM",
      "Sua própria ROM do jogo, extraída de um cartucho que você possui"
    ],
    precisaPython: true,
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
      "Baixe o pacote .zip no botão lá em cima e extraia numa pasta (por exemplo, C:\\Jogos\\Zelda).",
      "Instale o Python 3 em python.org/downloads, marcando a opção \"Add python.exe to PATH\".",
      "Copie a sua ROM para a pasta do jogo com o nome zelda3.sfc (ou zelda3.smc).",
      "Clique duas vezes em get_python_libs.bat. Ele instala o Pillow e o PyYAML.",
      "Clique duas vezes em extract_assets.bat. Ele cria o arquivo zelda3_assets.dat.",
      "Abra \"The Legend of Zelda - A Link to the Past.exe\". Pronto: daqui em diante a ROM não é mais necessária."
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
  }
];

// Ideias para os próximos ports. Aparecem como "slots livres" na estante.
export const EM_BREVE = [
  { plataforma: "SNES", texto: "Próximo port" },
  { plataforma: "Mega Drive", texto: "Em votação" },
  { plataforma: "PS1", texto: "Em votação" }
];
