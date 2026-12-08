const id = new URLSearchParams(location.search).get("id");
const jogo = window.JOGOS.find((j) => j.id === id);
const main = document.getElementById("jogo");

if (!jogo) {
  document.title = "Jogo não encontrado · Port's Room";
  main.replaceChildren(
    el("section", { class: "painel" }, el("h2", {}, "Jogo não encontrado"),
      el("p", {}, "Esse cartucho não está na estante. "), el("a", { href: "index.html" }, "Voltar ao lobby"))
  );
} else {
  document.title = `${jogo.titulo} · Port's Room`;
  document.documentElement.style.setProperty("--cor", jogo.cor || "#f2c14e");

  const caixaDownload = el("div", { class: "download", id: "download" },
    el("p", { class: "carregando" }, "Procurando a versão mais recente…"));

  main.replaceChildren(
    el("section", { class: "jogo-hero" },
      el("div", { class: "cartucho grande" },
        el("span", { class: "sigla" }, jogo.sigla || ""),
        el("span", { class: "plat" }, jogo.plataforma)),
      el("div", {},
        el("div", { class: "ficha-topo" }, seloStatus(jogo.status),
          el("span", { class: "ano" }, `${jogo.plataforma} · ${jogo.ano} · ${jogo.genero || ""}`)),
        el("h2", {}, jogo.titulo),
        el("p", {}, jogo.descricao),
        caixaDownload)
    ),

    el("section", { class: "aviso", role: "note" },
      el("strong", {}, "Nenhum dado do jogo vem no download. "),
      "O pacote traz só o programa e o extrator. Você precisa da sua própria ROM, extraída de um cartucho que você possui. O Port's Room não fornece nem indica onde conseguir ROMs."),

    el("div", { class: "colunas" },
      el("section", { class: "painel" }, el("h3", {}, "O que tem nesse port"),
        el("ul", { class: "lista-check" }, jogo.recursos.map((r) => el("li", {}, r)))),
      el("section", { class: "painel" }, el("h3", {}, "Requisitos"),
        el("ul", { class: "lista-check" }, jogo.requisitos.map((r) => el("li", {}, r))),
        jogo.precisaPython
          ? el("p", { class: "nota" }, "Por enquanto o Python é necessário uma vez, para gerar os dados do jogo a partir da sua ROM. Depois disso o jogo roda sozinho. Uma versão que dispensa o Python está nos planos.")
          : null)
    ),

    el("section", { class: "painel" }, el("h3", {}, "Passo a passo"),
      el("ol", { class: "passos" }, jogo.passos.map((p) => el("li", {}, p)))),

    jogo.romsAceitas
      ? el("section", { class: "painel" }, el("h3", {}, "ROMs aceitas"),
          el("p", { class: "nota" }, "O extrator confere a ROM pelo SHA1 (sem o cabeçalho de 512 bytes). Outras versões ou ROMs modificadas são recusadas."),
          el("ul", { class: "roms" }, jogo.romsAceitas.map((r) =>
            el("li", {}, el("strong", {}, r.nome), el("span", {}, r.nota), el("code", {}, `SHA1 ${r.sha1}`)))))
      : null,

    jogo.controles
      ? el("section", { class: "painel" }, el("h3", {}, "Controles padrão"),
          el("div", { class: "teclas" }, jogo.controles.map(([k, a]) => el("div", {}, el("kbd", {}, k), el("span", {}, a)))))
      : null,

    jogo.dicas
      ? el("section", { class: "painel" }, el("h3", {}, "Dicas"),
          el("ul", { class: "lista-check" }, jogo.dicas.map((d) => el("li", {}, d))))
      : null,

    el("p", { class: "creditos" }, jogo.creditos || "")
  );

  buscarRelease(jogo)
    .then((rel) => {
      if (!rel) {
        caixaDownload.replaceChildren(
          el("button", { class: "botao", disabled: "" }, "Download em breve"),
          el("p", { class: "nota" }, "A primeira versão pública ainda não foi publicada. Volte daqui a pouco."));
        return;
      }
      const data = new Date(rel.data).toLocaleDateString("pt-BR");
      caixaDownload.replaceChildren(
        el("a", { class: "botao", href: rel.url }, `⬇ Baixar para Windows (${formatarTamanho(rel.tamanho)})`),
        el("p", { class: "nota" }, `Versão ${rel.versao} · ${data}${rel.prerelease ? " · pré-lançamento" : ""} · `,
          el("a", { href: rel.pagina }, "notas da versão")));
    })
    .catch(() => {
      caixaDownload.replaceChildren(
        el("a", { class: "botao", href: `https://github.com/${window.PORTSROOM.repo}/releases` }, "⬇ Ver downloads no GitHub"),
        el("p", { class: "nota" }, "Não deu para consultar a versão mais recente agora. Procure a release que começa com " + jogo.release.prefixoTag));
    });
}
