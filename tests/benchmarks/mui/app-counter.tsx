import { useState } from "react";
import { Button, Chip, Typography } from "@mui/material";

const cells: number[] = [];
for (let i = 0; i < 40; i++) {
  cells.push(i);
}

export function App() {
  const [count, setCount] = useState(0);
  const [tick, setTick] = useState(0);
  const phase = tick % 3 === 0 ? "Fresh" : tick % 3 === 1 ? "Aging" : "Old";
  return (
    <div id="counter">
      <Button id="btn-count" variant="contained" onClick={() => setCount(count + 1)}>
        Clicked
      </Button>
      <Typography id="count-view" variant="h4" component="p">
        {count}
      </Typography>
      <Button id="btn-tick" variant="outlined" onClick={() => setTick(tick + 1)}>
        Tick
      </Button>
      <p id="tick-view">{phase}</p>
      <div id="tick-chips">
        {cells.map((i) => (
          <Chip key={i} id={"tick-chip-" + i} label={"Cell " + i + ": " + phase} />
        ))}
      </div>
      <span id="bench-ready" />
    </div>
  );
}
