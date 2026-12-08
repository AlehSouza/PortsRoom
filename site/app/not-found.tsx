import Link from "next/link";

export default function NaoEncontrado() {
  return (
    <main className="container">
      <section className="painel" style={{ marginTop: 48 }}>
        <h2>GAME OVER</h2>
        <p>Esse cartucho não está na estante.</p>
        <Link className="botao" href="/">
          ▶ Voltar ao lobby
        </Link>
      </section>
    </main>
  );
}
