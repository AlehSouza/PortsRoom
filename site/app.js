const ROTULOS = {
  "em-andamento": "Em andamento",
  planejado: "Planejado",
  disponivel: "Disponível"
};

const lista = document.getElementById("lista-jogos");
const modal = document.getElementById("modal");

function el(tag, attrs = {}, ...filhos) {
  const n = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (k === "class") n.className = v;
    else n.setAttribute(k, v);
  }
  for (const f of filhos) n.append(f);
  return n;
}

function cartao(jogo) {
  const card = el("article", { class: "card" },
    el("div", { class: "card-topo" },
      el("span", { class: `status status-${jogo.status}` }, ROTULOS[jogo.status] || jogo.status),
      el("span", { class: "plataforma" }, `${jogo.plataforma} · ${jogo.ano}`)
    ),
    el("h3", {}, jogo.titulo),
    el("p", {}, jogo.descricao),
    el("ul", { class: "tags" }, ...jogo.recursos.map((r) => el("li", {}, r)))
  );

  if (typeof jogo.progresso === "number") {
    const barra = el("div", { class: "progresso", title: `${jogo.progresso}% concluído` });
    barra.append(el("div", { style: `width:${jogo.progresso}%` }));
    card.append(barra);
  }

  const botao = el("button", { class: "botao" }, jogo.download ? "Baixar" : "Como instalar");
  botao.addEventListener("click", () => abrir(jogo));
  card.append(botao);
  return card;
}

function abrir(jogo) {
  document.getElementById("modal-titulo").textContent = jogo.titulo;
  const corpo = document.getElementById("modal-corpo");
  corpo.replaceChildren(
    el("p", {}, "ROM necessária (não fornecida): ", el("strong", {}, jogo.romNecessaria)),
    el("ol", {}, ...jogo.instrucoes.map((i) => el("li", {}, i))),
    jogo.download
      ? el("a", { class: "botao", href: jogo.download }, "Baixar port")
      : el("p", { class: "em-breve" }, "Download em breve. O port ainda está em desenvolvimento.")
  );
  modal.showModal();
}

modal.querySelector(".fechar").addEventListener("click", () => modal.close());
modal.addEventListener("click", (e) => { if (e.target === modal) modal.close(); });

function render(filtro = "todos") {
  const jogos = window.JOGOS.filter((j) => filtro === "todos" || j.status === filtro);
  lista.replaceChildren(
    ...(jogos.length ? jogos.map(cartao) : [el("p", { class: "vazio" }, "Nenhum jogo com esse status ainda.")])
  );
}

document.querySelectorAll(".filtro").forEach((b) =>
  b.addEventListener("click", () => {
    document.querySelectorAll(".filtro").forEach((x) => x.classList.remove("ativo"));
    b.classList.add("ativo");
    render(b.dataset.status);
  })
);

render();
