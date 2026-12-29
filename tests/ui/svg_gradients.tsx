export default () => (
  <window title="Gradient pixels" w={320} h={240} bg="#ffffff">
    <svg width={320} height={240} viewBox="0 0 320 240">
      <path d="M10 10H310V60H10Z" fill="url(#Ramp)" />
      <path d="M10 80H310" stroke="url(#reverse)" stroke-width={20} fill="none" />
      <defs>
        <linearGradient id="Ramp" gradientUnits="objectBoundingBox">
          <stop offset="-1" stop-color="red" />
          <stop offset="50%" stop-color="#00ff00" />
          <stop offset="0.4" stop-color="rgb(0,0,255)" />
          <stop offset="2" stop-color="#fff" />
        </linearGradient>
        <linearGradient
          id="reverse"
          gradientUnits="userSpaceOnUse"
          x1="260px"
          x2="60px"
        >
          <stop offset="0" stop-color="black" />
          <stop offset="1" stop-color="white" />
        </linearGradient>
        <linearGradient id="fade" x2="0" y2="1">
          <stop offset="0" stop-color="rgba(0,0,0,0.5)" />
          <stop offset="1" stop-color="#000" stop-opacity="0" />
        </linearGradient>
        <linearGradient id="diagonal" y2="100%">
          <stop offset="0" stopColor="#000" />
          <stop offset="1" stopColor="#fff" />
        </linearGradient>
        <rect width={320} height={240} fill="red" />
      </defs>
      <g fill="url(#fade)">
        <rect x={10} y={100} width={100} height={120} />
      </g>
      <rect x={120} y={100} width={190} height={70} fill="url(#diagonal)" />
      <circle
        cx={150}
        cy={200}
        r={20}
        fill="#2468ac"
        stroke="#aabbcc"
        stroke-width={8}
      />
      <rect x={200} y={180} width={100} height={40} fill="url(#missing)" />
    </svg>
  </window>
);
