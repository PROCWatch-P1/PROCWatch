const W = 600;
const H = 200;
const LEFT = 56;
const BOTTOM = 24;

export default function Chart({ title, unit, points }) {
  const max = Math.max(...points.map((p) => p.value), 1) * 1.1;
  const first = points[0].time;
  const span = points[points.length - 1].time - first || 1;
  const x = (t) => LEFT + ((t - first) / span) * (W - LEFT - 8);
  const y = (v) => 8 + (1 - v / max) * (H - BOTTOM - 8);
  const clock = (t) => new Date(t).toLocaleTimeString();

  return (
    <figure className="card">
      <figcaption>
        {title} ({unit}) over time
      </figcaption>
      <svg viewBox={`0 0 ${W} ${H}`} role="img" aria-label={`${title} in ${unit} against time`}>
        {[0, max / 2, max].map((v) => (
          <g key={v}>
            <line className="grid" x1={LEFT} x2={W - 8} y1={y(v)} y2={y(v)} />
            <text x={LEFT - 6} y={y(v) + 4} textAnchor="end">
              {v.toFixed(v < 10 ? 1 : 0)}
            </text>
          </g>
        ))}
        <polyline className="line" points={points.map((p) => `${x(p.time)},${y(p.value)}`).join(" ")} />
        {points.map((p) => (
          <circle key={p.time} cx={x(p.time)} cy={y(p.value)} r="2.5">
            <title>{`${clock(p.time)}: ${p.value.toFixed(1)} ${unit}`}</title>
          </circle>
        ))}
        <text x={LEFT} y={H - 6}>
          {clock(first)}
        </text>
        <text x={W - 8} y={H - 6} textAnchor="end">
          {clock(first + span)}
        </text>
      </svg>
    </figure>
  );
}
