import { component, createRoot, useState } from "../../modules/react";
import { Button, Card, Stack, Typography } from "../../modules/mui/material";

const Counter = component((props: { name: string }) => {
  const [count, setCount] = useState(0);
  return (
    <Card variant="outlined">
      <Stack spacing={2}>
        <Typography variant="h6" component="h2">
          {props.name}
        </Typography>
        <Typography>Votes: {count}</Typography>
        <Button id={props.name} variant="contained" onClick={() => setCount(count + 1)}>
          Vote
        </Button>
      </Stack>
    </Card>
  );
});

function App() {
  const [reverse, setReverse] = useState(false);
  const first = reverse ? "Tea" : "Coffee";
  const second = reverse ? "Coffee" : "Tea";
  return (
    <Stack spacing={2}>
      <Typography variant="h5" component="h1">
        What should we brew?
      </Typography>
      <Counter key={first} name={first} />
      <Counter key={second} name={second} />
      <Button id="reverse" variant="outlined" onClick={() => setReverse(!reverse)}>
        Reverse order
      </Button>
    </Stack>
  );
}

const render = createRoot(App);
export default (
  <window title="Coffee or tea?" w={420} h={520}>
    <main className="mui" padding={24}>
      {render()}
    </main>
  </window>
);
