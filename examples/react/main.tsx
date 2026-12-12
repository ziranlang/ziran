import { component, createRoot, useState } from "../../modules/react";
import { Button, Card, Typography } from "../../modules/mui/material";
import "./brew.css";

function Cup({ tea }: { tea: boolean }) {
  const ink = tea ? "#225b48" : "#673e2c";
  return (
    <svg width={82} height={84} viewBox="0 0 82 84" aria-hidden={true}>
      <circle cx={41} cy={43} r={39} fill={tea ? "#d7e6cf" : "#f3d9bd"} />
      <path
        d="M21 66Q41 72 61 66M16 64H66M57 38H64C76 38 71 54 57 54"
        stroke={ink}
        strokeWidth={3}
        strokeLinecap="round"
        fill="none"
      />
      <path d="M19 34H59V44C59 70 19 70 19 44Z" fill={ink} />
      <path
        d="M31 28C37 22 26 21 32 14M42 27C48 20 37 19 43 10"
        stroke={ink}
        strokeWidth={2.5}
        strokeLinecap="round"
        fill="none"
      />
      {tea ? (
        <path d="M39 55C29 43 43 41 50 40C48 53 45 55 39 55Z" fill="#e8f4dd" />
      ) : (
        <path
          d="M24 41C24 49 26 52 30 54"
          stroke="#f7dfc3"
          strokeWidth={3}
          strokeLinecap="round"
          fill="none"
        />
      )}
    </svg>
  );
}

const Counter = component((props: { name: string }) => {
  const [count, setCount] = useState(0);
  return (
    <Card
      className={props.name === "Tea" ? "brew-option tea" : "brew-option coffee"}
      variant="outlined"
    >
      <Cup tea={props.name === "Tea"} />
      <div className="brew-name">
        <Typography variant="h6" component="h2">
          {props.name}
        </Typography>
        <Typography>Votes: {count}</Typography>
      </div>
      <Button id={props.name} variant="contained" onClick={() => setCount(count + 1)}>
        Vote
      </Button>
    </Card>
  );
});

function App() {
  const [reverse, setReverse] = useState(false);
  const first = reverse ? "Tea" : "Coffee";
  const second = reverse ? "Coffee" : "Tea";
  return (
    <div className="brew-poll">
      <header>
        <p className="brew-kicker">Morning poll</p>
        <Typography variant="h4" component="h1">
          What should we brew?
        </Typography>
      </header>
      <Counter key={first} name={first} />
      <Counter key={second} name={second} />
      <Button id="reverse" variant="text" onClick={() => setReverse(!reverse)}>
        Reverse order
      </Button>
    </div>
  );
}

const render = createRoot(App);
export default (
  <window title="Coffee or tea?" w={420} h={570}>
    <main className="mui brew">{render()}</main>
  </window>
);
