import type { Metadata } from "next";
import Link from "next/link";
import { Press_Start_2P, VT323 } from "next/font/google";
import { REPO } from "@/data/jogos";
import "./globals.css";

const pixel = Press_Start_2P({ weight: "400", subsets: ["latin"], variable: "--font-pixel", display: "swap" });
const terminal = VT323({ weight: "400", subsets: ["latin"], variable: "--font-terminal", display: "swap" });

export const metadata: Metadata = {
  title: { default: "Port's Room · Sala de retrogames nativos para Windows", template: "%s · Port's Room" },
  description:
    "Lobby de ports nativos de jogos clássicos para Windows, sem emulação: traduções melhores, gráficos aprimorados e fps travados."
};

export default function RootLayout({ children }: { children: React.ReactNode }) {
  return (
    <html lang="pt-BR" className={`${pixel.variable} ${terminal.variable}`}>
      <body>
        <div className="crt" aria-hidden="true" />
        <header className="topo">
          <div className="container topo-linha">
            <Link className="logo" href="/">
              PORT&apos;S <span>ROOM</span>
            </Link>
            <nav>
              <Link href="/#estante">Estante</Link>
              <Link href="/#como-funciona">Como funciona</Link>
              <a href={`https://github.com/${REPO}`}>GitHub</a>
            </nav>
          </div>
        </header>
        {children}
        <footer className="rodape">
          <div className="container">
            <p>
              Port&apos;s Room é um projeto de fãs, sem fins lucrativos e sem relação com os detentores das marcas
              citadas. Não distribuímos ROMs nem dados de jogos.
            </p>
            <p>
              <a href={`https://github.com/${REPO}`}>Código no GitHub</a> ·{" "}
              <a href={`https://github.com/${REPO}/issues`}>Reportar um problema</a>
            </p>
          </div>
        </footer>
      </body>
    </html>
  );
}
