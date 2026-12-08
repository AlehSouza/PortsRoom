import { STATUS, type Status } from "@/data/jogos";

export function Selo({ status }: { status: Status }) {
  const s = STATUS[status];
  return <span className={`selo selo-${s.classe}`}>{s.rotulo}</span>;
}
