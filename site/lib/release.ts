import { REPO, type Jogo } from "@/data/jogos";

export type Release = {
  versao: string;
  data: string;
  pagina: string;
  url: string;
  tamanho: number;
  prerelease: boolean;
};

type GhRelease = {
  tag_name: string;
  draft: boolean;
  prerelease: boolean;
  published_at: string;
  html_url: string;
  assets: { name: string; size: number; browser_download_url: string }[];
};

// Busca no GitHub a release mais recente do jogo (pelo prefixo da tag).
// O resultado fica em cache e é atualizado a cada 5 minutos.
// Retorna null se ainda não há release e "erro" se o GitHub não respondeu.
export async function buscarRelease(jogo: Jogo): Promise<Release | null | "erro"> {
  if (!jogo.release) return null;
  const prefixo = jogo.release.prefixoTag;
  try {
    const r = await fetch(`https://api.github.com/repos/${REPO}/releases?per_page=50`, {
      headers: {
        Accept: "application/vnd.github+json",
        "User-Agent": "PortsRoom-site",
        ...(process.env.GITHUB_TOKEN ? { Authorization: `Bearer ${process.env.GITHUB_TOKEN}` } : {})
      },
      next: { revalidate: 300 },
      signal: AbortSignal.timeout(5000)
    });
    if (!r.ok) return "erro";
    const releases = (await r.json()) as GhRelease[];
    for (const rel of releases) {
      if (rel.draft || !rel.tag_name.startsWith(prefixo)) continue;
      const zip = rel.assets.find((a) => a.name.endsWith(".zip"));
      if (!zip) continue;
      return {
        versao: rel.tag_name.slice(prefixo.length),
        data: rel.published_at,
        pagina: rel.html_url,
        url: zip.browser_download_url,
        tamanho: zip.size,
        prerelease: rel.prerelease
      };
    }
    return null;
  } catch {
    return "erro";
  }
}

export function formatarTamanho(bytes: number) {
  return bytes > 1048576 ? `${(bytes / 1048576).toFixed(1)} MB` : `${Math.round(bytes / 1024)} KB`;
}
