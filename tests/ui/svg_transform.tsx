// Moved, turned and scaled shapes and texts. svg_transform_browser.mjs compares the
// picture with the one the browser makes of the same markup.
export default () => (
  <window title="SVG transforms" w={400} h={400} bg="#ffffff">
    <svg width={400} height={400} viewBox="0 0 400 400">
      <g transform="translate(60 40)" stroke="#c03020" stroke-width={2}>
        <line x1={0} y1={0} x2={100} y2={0} />
        <g transform="translate(20,20) rotate(30)">
          <rect x={0} y={0} width={60} height={20} fill="#80c0a0" />
          <path d="M0 30L40 30L20 50Z" fill="#f0c040" />
        </g>
        <circle cx={150} cy={30} r={20} fill="none" transform="scale(1.2, 0.8)" />
        <circle cx={240} cy={30} r={20} fill="#8090f0" transform="skewX(20)" />
        <rect
          x={10}
          y={90}
          width={30}
          height={30}
          fill="none"
          transform="matrix(1 0.2 -0.2 1 20 0)"
        />
        <polygon
          points="0,0 30,0 15,25"
          fill="#a040c0"
          transform="rotate(180, 100, 60)"
        />
      </g>
      <g transform="translate(30, 220)">
        <text x={0} y={0} fill="#204080">
          auto
        </text>
        <text x={60} y={0} fill="#204080" dominant-baseline="hanging">
          hanging
        </text>
        <text
          x={190}
          y={0}
          fill="#204080"
          dominant-baseline="central"
          text-anchor="middle"
        >
          central
        </text>
        <text
          x={340}
          y={0}
          fill="#204080"
          dominant-baseline="text-before-edge"
          text-anchor="end"
        >
          before
        </text>
        <text x={0} y={60} fill="#204080" dominant-baseline="text-after-edge">
          after
        </text>
        <text
          x={120}
          y={80}
          fill="#204080"
          text-anchor="middle"
          transform="rotate(-90, 120, 80)"
        >
          turned
        </text>
        <text x={100} y={40} fill="#204080" transform="scale(1.5)">
          large
        </text>
        <text x={280} y={60} fill="#204080" transform="rotate(20 280 60)">
          slanted
        </text>
      </g>
      <g stroke="#000000">
        <line x1={300} y1={300} x2={390} y2={300} shape-rendering="crispEdges" />
        <line x1={300} y1={310.3} x2={390} y2={310.3} shape-rendering="crispEdges" />
        <line x1={300} y1={320.5} x2={390} y2={320.5} shape-rendering="crispEdges" />
        <line x1={320.67} y1={290} x2={320.67} y2={390} shape-rendering="crispEdges" />
      </g>
    </svg>
  </window>
);
