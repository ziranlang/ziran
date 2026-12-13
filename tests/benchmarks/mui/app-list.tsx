import { useState } from "react";
import { Button, Chip, List, ListItem, ListItemText } from "@mui/material";

const catalog: { id: number; name: string; rank: number; done: boolean }[] = [];
for (let i = 0; i < 480; i++) {
  catalog.push({
    id: i,
    name: "Item " + (i + 1),
    rank: (i * 7) % 480,
    done: i % 3 === 0
  });
}

export function App() {
  const [visible, setVisible] = useState(60);
  const [rotation, setRotation] = useState(0);
  const [reversed, setReversed] = useState(false);
  const [hideDone, setHideDone] = useState(false);
  const statusText = (offset: number) =>
    offset % 3 === 0 ? "Fresh" : offset % 3 === 1 ? "Aging" : "Old";
  let rows = catalog.slice(0, visible);
  if (reversed) {
    rows = rows.slice().reverse();
  }
  if (hideDone) {
    rows = rows.filter((item) => !item.done);
  }
  return (
    <div id="list-app">
      <div id="list-toolbar">
        <Button id="btn-240" variant="outlined" onClick={() => setVisible(240)}>
          Show 240
        </Button>
        <Button id="btn-480" variant="outlined" onClick={() => setVisible(480)}>
          Show 480
        </Button>
        <Button
          id="btn-rotate"
          variant="contained"
          onClick={() => setRotation(rotation + 1)}
        >
          Rotate statuses
        </Button>
        <Button
          id="btn-reverse"
          variant="outlined"
          onClick={() => setReversed(!reversed)}
        >
          Reverse order
        </Button>
        <Button
          id="btn-filter"
          variant="outlined"
          onClick={() => setHideDone(!hideDone)}
        >
          Toggle done filter
        </Button>
      </div>
      <List id="data-list">
        {rows.map((item) => (
          <ListItem key={item.id} id={"row-" + item.id}>
            <ListItemText
              primary={item.name}
              secondary={"rank " + item.rank + " - " + statusText(item.id + rotation)}
            />
            <Chip
              id={"status-" + item.id}
              label={statusText(item.id + rotation)}
              size="small"
            />
          </ListItem>
        ))}
      </List>
      <p id="list-summary">{rows.length} rows shown</p>
      <span id="bench-ready" />
    </div>
  );
}
