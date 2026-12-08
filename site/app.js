const grade = document.getElementById("catalogo");
const contador = document.getElementById("contador");

function ficha(jogo, n) {
  const a = el("a", { class: "ficha", href: `jogo.html?id=${jogo.id}`, style: { "--cor": jogo.cor || "#f2c14e" } },
    el("div", { class: "cartucho" },
      el("span", { class: "slot-num" }, String(n).padStart(2, "0")),
      el("span", { class: "sigla" }, jogo.sigla || jogo.titulo.slice(0, 4)),
      el("span", { class: "plat" }, jogo.plataforma)
    ),
    el("div", { class: "ficha-info" },
      el("div", { class: "ficha-topo" }, seloStatus(jogo.status), el("span", { class: "ano" }, String(jogo.ano))),
      el("h3", {}, jogo.titulo),
      el("p", {}, jogo.resumo),
      el("ul", { class: "tags" }, (jogo.tags || []).map((t) => el("li", {}, t))),
      el("span", { class: "entrar" }, "▶ Ver e baixar")
    )
  );
  return a;
}

function vazia(item, n) {
  return el("div", { class: "ficha vazia", "aria-hidden": "true" },
    el("div", { class: "cartucho" },
      el("span", { class: "slot-num" }, String(n).padStart(2, "0")),
      el("span", { class: "sigla" }, "?"),
      el("span", { class: "plat" }, item.plataforma)
    ),
    el("div", { class: "ficha-info" }, el("h3", {}, item.texto), el("p", {}, "Slot livre na estante."))
  );
}

function render(filtro) {
  const jogos = window.JOGOS.filter((j) => filtro === "todos" || j.status === filtro);
  const itens = jogos.map((j, i) => ficha(j, i + 1));
  if (filtro === "todos") (window.EM_BREVE || []).forEach((e, i) => itens.push(vazia(e, jogos.length + i + 1)));
  grade.replaceChildren(...(itens.length ? itens : [el("p", { class: "vazio" }, "Nenhum jogo com esse status ainda.")]));
}

contador.textContent = `${window.JOGOS.length} ${window.JOGOS.length === 1 ? "jogo" : "jogos"} na estante`;

document.querySelectorAll(".filtro").forEach((b) =>
  b.addEventListener("click", () => {
    document.querySelectorAll(".filtro").forEach((x) => x.classList.remove("ativo"));
    b.classList.add("ativo");
    render(b.dataset.status);
  })
);
render("todos");
