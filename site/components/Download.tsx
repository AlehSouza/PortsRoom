import { REPO, type Jogo } from "@/data/jogos";
import { buscarRelease, formatarTamanho } from "@/lib/release";

export async function Download({ jogo }: { jogo: Jogo }) {
  const rel = await buscarRelease(jogo);

  if (rel === "erro") {
    return (
      <div className="download">
        <a className="botao" href={`https://github.com/${REPO}/releases`}>
          ⬇ Ver downloads no GitHub
        </a>
        <p className="nota">
          Não deu para consultar a versão mais recente agora. Procure a release que começa com{" "}
          {jogo.release?.prefixoTag}.
        </p>
      </div>
    );
  }

  if (!rel) {
    return (
      <div className="download">
        <button className="botao" disabled>
          Download em breve
        </button>
        <p className="nota">A primeira versão pública ainda não foi publicada. Volte daqui a pouco.</p>
      </div>
    );
  }

  const data = new Date(rel.data).toLocaleDateString("pt-BR", { timeZone: "America/Sao_Paulo" });
  return (
    <div className="download">
      <a className="botao" href={rel.url}>
        ⬇ Baixar para Windows ({formatarTamanho(rel.tamanho)})
      </a>
      <p className="nota">
        Versão {rel.versao} · {data}
        {rel.prerelease ? " · pré-lançamento" : ""} · <a href={rel.pagina}>notas da versão</a>
      </p>
    </div>
  );
}
