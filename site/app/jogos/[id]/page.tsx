import type { Metadata } from "next";
import type { CSSProperties } from "react";
import Link from "next/link";
import { notFound } from "next/navigation";
import { Suspense } from "react";
import { Cartucho } from "@/components/Cartucho";
import { Download } from "@/components/Download";
import { Selo } from "@/components/Selo";
import { JOGOS } from "@/data/jogos";

export const revalidate = 300;

export function generateStaticParams() {
  return JOGOS.map((j) => ({ id: j.id }));
}

export async function generateMetadata({ params }: { params: Promise<{ id: string }> }): Promise<Metadata> {
  const { id } = await params;
  const jogo = JOGOS.find((j) => j.id === id);
  return jogo ? { title: jogo.titulo, description: jogo.resumo } : {};
}

export default async function PaginaJogo({ params }: { params: Promise<{ id: string }> }) {
  const { id } = await params;
  const jogo = JOGOS.find((j) => j.id === id);
  if (!jogo) notFound();
  const cd = jogo.plataforma === "PlayStation" || jogo.plataforma === "PSP";
  const midia = jogo.plataforma === "PSP" ? "UMD" : "CD";

  return (
    <main className="container" style={{ "--cor": jogo.cor } as CSSProperties}>
      <Link className="voltar" href="/#estante">
        ◀ Voltar à estante
      </Link>

      <section className="jogo-hero">
        <Cartucho sigla={jogo.sigla} plataforma={jogo.plataforma} grande />
        <div>
          <div className="ficha-topo">
            <Selo status={jogo.status} />
            <span className="ano">
              {jogo.plataforma} · {jogo.ano}
              {jogo.genero ? ` · ${jogo.genero}` : ""}
            </span>
          </div>
          <h2>{jogo.titulo}</h2>
          <p>{jogo.descricao}</p>
          <Suspense fallback={<p className="carregando">Procurando a versão mais recente…</p>}>
            <Download jogo={jogo} />
          </Suspense>
        </div>
      </section>

      <section className="aviso" role="note">
        <strong>Nenhum dado do jogo vem no download. </strong>
        {cd ? (
          <>
            O pacote traz só o programa. Você precisa da sua própria imagem do {midia}, feita de um disco que você possui.
            O Port&apos;s Room não fornece nem indica onde conseguir jogos.
          </>
        ) : (
          <>
            O pacote traz só o programa e o extrator. Você precisa da sua própria ROM, extraída de um cartucho que
            você possui. O Port&apos;s Room não fornece nem indica onde conseguir ROMs.
          </>
        )}
      </section>

      <div className="colunas">
        <section className="painel">
          <h3>O que tem nesse port</h3>
          <ul className="lista-check">
            {jogo.recursos.map((r) => (
              <li key={r}>{r}</li>
            ))}
          </ul>
        </section>
        <section className="painel">
          <h3>Requisitos</h3>
          <ul className="lista-check">
            {jogo.requisitos.map((r) => (
              <li key={r}>{r}</li>
            ))}
          </ul>
          {jogo.precisaPython && (
            <p className="nota">
              Por enquanto o Python é necessário uma vez, para gerar os dados do jogo a partir da sua ROM. Depois
              disso o jogo roda sozinho. Uma versão que dispensa o Python está nos planos.
            </p>
          )}
        </section>
      </div>

      <section className="painel">
        <h3>Passo a passo</h3>
        <ol className="passos">
          {jogo.passos.map((p) => (
            <li key={p}>{p}</li>
          ))}
        </ol>
      </section>

      {jogo.romsAceitas && (
        <section className="painel">
          <h3>{cd ? "Discos aceitos" : "ROMs aceitas"}</h3>
          <p className="nota">
            {cd
              ? "O jogo confere o código do disco ao abrir. Outras regiões do jogo são recusadas."
              : "O extrator confere a ROM pelo SHA1 (sem o cabeçalho de 512 bytes). Outras versões ou ROMs modificadas são recusadas."}
          </p>
          <ul className="roms">
            {jogo.romsAceitas.map((r) => (
              <li key={r.sha1}>
                <strong>{r.nome}</strong>
                <span>{r.nota}</span>
                <code>SHA1 {r.sha1}</code>
              </li>
            ))}
          </ul>
        </section>
      )}

      {jogo.controles && (
        <section className="painel">
          <h3>Controles padrão</h3>
          <div className="teclas">
            {jogo.controles.map(([k, a]) => (
              <div key={k}>
                <kbd>{k}</kbd>
                <span>{a}</span>
              </div>
            ))}
          </div>
        </section>
      )}

      {jogo.dicas && (
        <section className="painel">
          <h3>Dicas</h3>
          <ul className="lista-check">
            {jogo.dicas.map((d) => (
              <li key={d}>{d}</li>
            ))}
          </ul>
        </section>
      )}

      {jogo.creditos && <p className="creditos">{jogo.creditos}</p>}
    </main>
  );
}
