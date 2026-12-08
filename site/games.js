// Lista de jogos do lobby. Para adicionar um jogo, copie um bloco e preencha os campos.
// status: "em-andamento" | "planejado" | "disponivel"
window.JOGOS = [
  {
    id: "alttp",
    titulo: "The Legend of Zelda: A Link to the Past",
    plataforma: "Super Nintendo",
    ano: 1991,
    status: "em-andamento",
    progresso: 10,
    descricao:
      "Port nativo para Windows a partir da recompilação do jogo original. Planejado: tradução PT-BR revisada, modo widescreen, 60 fps travados e menu de configurações.",
    recursos: ["Tradução PT-BR", "60 fps", "Widescreen", "Menu de configurações"],
    romNecessaria: "The Legend of Zelda: A Link to the Past (EUA)",
    download: null, // preencha com o link da release quando houver
    instrucoes: [
      "Baixe o port na página de releases (em breve).",
      "Extraia a ROM do seu próprio cartucho e coloque o arquivo na pasta do port.",
      "Execute o programa. Ele verifica a ROM e gera os arquivos do jogo na sua máquina.",
      "Ajuste resolução, fps e idioma no menu de configurações."
    ]
  }
];
