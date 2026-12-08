import { Estante } from "@/components/Estante";
import { JOGOS } from "@/data/jogos";

export default function Home() {
  const n = JOGOS.length;
  return (
    <main>
      <section className="hero">
        <div className="container">
          <p className="insert-coin">INSERT COIN</p>
          <h1>
            Bem-vindo à sala de <span>retrogames</span>
          </h1>
          <p className="hero-texto">
            Clássicos dos consoles antigos rodando <strong>nativos no Windows</strong>, sem emulador. Cada port traz
            tradução caprichada, gráficos melhorados, fps travado e um menu de configurações.
          </p>
          <div className="hero-acoes">
            <a className="botao" href="#estante">
              ▶ Escolher um jogo
            </a>
            <span className="contador">
              {n} {n === 1 ? "jogo" : "jogos"} na estante
            </span>
          </div>
        </div>
      </section>

      <Estante />

      <section className="container" id="como-funciona">
        <h2>Como funciona</h2>
        <div className="cards-3">
          <div className="painel">
            <span className="num">1</span>
            <h3>Port, não emulação</h3>
            <p>
              O jogo é reimplementado ou recompilado como programa nativo de Windows. Nada de núcleo de emulador
              rodando por baixo.
            </p>
          </div>
          <div className="painel">
            <span className="num">2</span>
            <h3>Traga sua ROM</h3>
            <p>
              O download traz só o programa. Os gráficos, sons e textos saem da ROM do <strong>seu</strong> cartucho,
              gerados na sua máquina.
            </p>
          </div>
          <div className="painel">
            <span className="num">3</span>
            <h3>Jogue do seu jeito</h3>
            <p>
              Menu de configurações, fps travado em 60 ou 30, widescreen, controles de Xbox e PlayStation e saves em
              qualquer lugar.
            </p>
          </div>
        </div>
      </section>
    </main>
  );
}
