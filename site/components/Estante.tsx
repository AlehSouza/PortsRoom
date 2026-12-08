"use client";

import Link from "next/link";
import { useState, type CSSProperties } from "react";
import { EM_BREVE, JOGOS, STATUS, type Status } from "@/data/jogos";
import { Cartucho } from "./Cartucho";
import { Selo } from "./Selo";

type Filtro = "todos" | Status;
const FILTROS: Filtro[] = ["todos", "disponivel", "beta", "em-andamento", "planejado"];

export function Estante() {
  const [filtro, setFiltro] = useState<Filtro>("todos");
  const jogos = JOGOS.filter((j) => filtro === "todos" || j.status === filtro);
  const vazios = filtro === "todos" ? EM_BREVE : [];

  return (
    <section className="container" id="estante">
      <div className="estante-topo">
        <h2>Estante de cartuchos</h2>
        <div className="filtros" role="group" aria-label="Filtrar por status">
          {FILTROS.map((f) => (
            <button key={f} className={`filtro${f === filtro ? " ativo" : ""}`} onClick={() => setFiltro(f)}>
              {f === "todos" ? "Todos" : STATUS[f].rotulo}
            </button>
          ))}
        </div>
      </div>

      <div className="catalogo">
        {jogos.map((j, i) => (
          <Link key={j.id} className="ficha" href={`/jogos/${j.id}`} style={{ "--cor": j.cor } as CSSProperties}>
            <Cartucho sigla={j.sigla} plataforma={j.plataforma} numero={i + 1} />
            <div className="ficha-info">
              <div className="ficha-topo">
                <Selo status={j.status} />
                <span className="ano">{j.ano}</span>
              </div>
              <h3>{j.titulo}</h3>
              <p>{j.resumo}</p>
              <ul className="tags">
                {j.tags.map((t) => (
                  <li key={t}>{t}</li>
                ))}
              </ul>
              <span className="entrar">▶ Ver e baixar</span>
            </div>
          </Link>
        ))}
        {vazios.map((v, i) => (
          <div key={i} className="ficha vazia" aria-hidden="true">
            <Cartucho sigla="?" plataforma={v.plataforma} numero={jogos.length + i + 1} />
            <div className="ficha-info">
              <h3>{v.texto}</h3>
              <p>Slot livre na estante.</p>
            </div>
          </div>
        ))}
        {jogos.length + vazios.length === 0 && <p className="vazio">Nenhum jogo com esse status ainda.</p>}
      </div>
    </section>
  );
}
