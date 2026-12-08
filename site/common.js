// Funções usadas pelo lobby e pela página de cada jogo.
const STATUS = {
  disponivel: { rotulo: "Disponível", classe: "ok" },
  beta: { rotulo: "Beta", classe: "beta" },
  "em-andamento": { rotulo: "Em andamento", classe: "dev" },
  planejado: { rotulo: "Planejado", classe: "plan" }
};

function el(tag, attrs = {}, ...filhos) {
  const n = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (v == null) continue;
    if (k === "class") n.className = v;
    else if (k === "style" && typeof v === "object") Object.assign(n.style, v);
    else n.setAttribute(k, v);
  }
  for (const f of filhos.flat()) if (f != null) n.append(f);
  return n;
}

function seloStatus(status) {
  const s = STATUS[status] || { rotulo: status, classe: "plan" };
  return el("span", { class: `selo selo-${s.classe}` }, s.rotulo);
}

function formatarTamanho(bytes) {
  return bytes > 1048576 ? `${(bytes / 1048576).toFixed(1)} MB` : `${Math.round(bytes / 1024)} KB`;
}

// Procura a release mais recente do jogo no GitHub (pelo prefixo da tag).
async function buscarRelease(jogo) {
  if (!jogo.release) return null;
  const cacheKey = `pr-release-${jogo.id}`;
  const cache = sessionStorage.getItem(cacheKey);
  if (cache) return JSON.parse(cache);
  const r = await fetch(`https://api.github.com/repos/${window.PORTSROOM.repo}/releases?per_page=50`);
  if (!r.ok) throw new Error(`GitHub respondeu ${r.status}`);
  const releases = await r.json();
  const rel = releases.find(
    (x) => !x.draft && x.tag_name.startsWith(jogo.release.prefixoTag) && x.assets.some((a) => a.name.endsWith(".zip"))
  );
  const res = rel
    ? (() => {
        const a = rel.assets.find((x) => x.name.endsWith(".zip"));
        return {
          versao: rel.tag_name.slice(jogo.release.prefixoTag.length),
          data: rel.published_at,
          pagina: rel.html_url,
          url: a.browser_download_url,
          tamanho: a.size,
          prerelease: rel.prerelease
        };
      })()
    : null;
  sessionStorage.setItem(cacheKey, JSON.stringify(res));
  return res;
}
