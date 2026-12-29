// Two independently authored badges reuse a local ID in the same window.
export default () => (
  <window title="Gradient pixels" w={320} h={240} bg="#ffffff">
    <div style="display:flex;flex-direction:row;width:320px;height:240px">
      <svg width={160} height={240} viewBox="0 0 80 120">
        <defs>
          <linearGradient id="ink">
            <stop offset="0" stop-color="red" />
            <stop offset="1" stop-color="blue" />
          </linearGradient>
        </defs>
        <circle cx={40} cy={60} r={30} fill="url(#ink)" />
      </svg>
      <svg width={160} height={240} viewBox="0 0 80 120">
        <g transform="translate(70 30) rotate(90)">
          <rect width={60} height={60} fill="url(#ink)" />
        </g>
        <defs>
          <linearGradient id="ink">
            <stop offset="0" stop-color="#0f0" />
            <stop offset="1" stop-color="#000" />
          </linearGradient>
        </defs>
      </svg>
    </div>
  </window>
);
