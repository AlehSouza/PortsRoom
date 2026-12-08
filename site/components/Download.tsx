import { REPO, type Jogo } from "@/data/jogos";
import { buscarRelease, formatarTamanho } from "@/lib/release";

// O botão sempre aponta para /baixar/<id>, que acha o .zip na hora do clique.
// Aqui só mostramos versão e tamanho quando a API do GitHub responde.
export async function Download({ jogo }: { jogo: Jogo }) {
  const rel = await buscarRelease(jogo);
  const info = rel && rel !== "erro" ? rel : null;
  const data = info ? new Date(info.data).toLocaleDateString("pt-BR", { timeZone: "America/Sao_Paulo" }) : null;

  return (
    <div className="download">
      <a className="botao" href={`/baixar/${jogo.id}`}>
        ⬇ Baixar para Windows{info ? ` (${formatarTamanho(info.tamanho)})` : ""}
      </a>
      <p className="nota">
        {info ? (
          <>
            Versão {info.versao} · {data}
            {info.prerelease ? " · pré-lançamento" : ""} · <a href={info.pagina}>notas da versão</a>
          </>
        ) : (
          <a href={`https://github.com/${REPO}/releases`}>Ver todas as versões no GitHub</a>
        )}
      </p>
    </div>
  );
}
