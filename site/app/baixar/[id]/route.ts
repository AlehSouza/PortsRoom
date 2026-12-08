import { NextResponse } from "next/server";
import { JOGOS, REPO } from "@/data/jogos";
import { buscarRelease } from "@/lib/release";

// /baixar/<id> sempre leva ao .zip mais recente do jogo.
// Resolve na hora do clique (não no build), então funciona mesmo que a release
// tenha sido publicada depois do deploy.
export const dynamic = "force-dynamic";

export async function GET(_req: Request, { params }: { params: Promise<{ id: string }> }) {
  const { id } = await params;
  const jogo = JOGOS.find((j) => j.id === id);
  if (!jogo?.release) return NextResponse.redirect(`https://github.com/${REPO}/releases`, 307);

  const rel = await buscarRelease(jogo);
  if (rel && rel !== "erro") return NextResponse.redirect(rel.url, 307);

  // Plano B: link direto do GitHub para o arquivo da release mais recente do repositório.
  if (rel === "erro") {
    return NextResponse.redirect(`https://github.com/${REPO}/releases/latest/download/${jogo.release.arquivo}`, 307);
  }
  // Ainda não há release desse jogo.
  return NextResponse.redirect(`https://github.com/${REPO}/releases`, 307);
}
