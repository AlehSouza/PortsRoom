import type { CSSProperties } from "react";

export function Cartucho(props: { sigla: string; plataforma: string; numero?: number; grande?: boolean; cor?: string }) {
  return (
    <div
      className={`cartucho${props.grande ? " grande" : ""}`}
      style={props.cor ? ({ "--cor": props.cor } as CSSProperties) : undefined}
    >
      {props.numero != null && <span className="slot-num">{String(props.numero).padStart(2, "0")}</span>}
      <span className="sigla">{props.sigla}</span>
      <span className="plat">{props.plataforma}</span>
    </div>
  );
}
