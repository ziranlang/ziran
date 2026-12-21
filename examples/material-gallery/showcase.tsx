import "./showcase.css";
import { useState } from "ziran/react";
import {
  Alert,
  Button,
  Card,
  Chip,
  IconButton,
  Rating,
  Slider,
  Stack,
  SvgIcon,
  Tab,
  Table,
  TableBody,
  TableCell,
  TableRow,
  Tabs,
  TextField,
  Tooltip,
  Typography
} from "ziran/mui/material";

export function Showcase() {
  const [tab, setTab] = useState(0);
  const [count, setCount] = useState(0);
  const [name, setName] = useState("Material UI");
  const [saved, setSaved] = useState(false);
  const [paused, setPaused] = useState(true);
  const [volume, setVolume] = useState(65);
  const [score, setScore] = useState(4);
  const cart = (
    <SvgIcon>
      <path d="M2 3h3l1 3h15l-3 9H7L4 5H2ZM9 17a2 2 0 1 0 .01 4A2 2 0 0 0 9 17m8 0a2 2 0 1 0 .01 4A2 2 0 0 0 17 17" />
    </SvgIcon>
  );
  return (
    <div className="showcase">
      <Card variant="outlined" className="sampler">
        <Tabs
          value={tab}
          onChange={(_, value) => setTab(value)}
          aria-label="Components"
        >
          <Tab label="Button" />
          <Tab label="Text field" />
          <Tab label="Table" />
          <Tab label="Alert" />
          <Tab label="Tooltip" />
        </Tabs>
        <div className="sample-body">
          {tab === 0 ? (
            <div className="cart-actions">
              <Button
                variant="text"
                startIcon={cart}
                onClick={() => setCount(count + 1)}
              >
                Add item
              </Button>
              <Button
                variant="contained"
                startIcon={cart}
                onClick={() => setCount(count + 1)}
              >
                Add item
              </Button>
              <Button
                variant="outlined"
                startIcon={cart}
                onClick={() => setCount(count + 1)}
              >
                Add item
              </Button>
              <output aria-live="polite">
                {count === 1 ? "1 item in cart" : count + " items in cart"}
              </output>
            </div>
          ) : tab === 1 ? (
            <TextField
              id="library"
              label="Component library"
              value={name}
              onChange={(event) => setName(event.target.value)}
              helperText={name ? "Using " + name : "Choose a library"}
            />
          ) : tab === 2 ? (
            <Table aria-label="Cart summary">
              <TableBody>
                <TableRow>
                  <TableCell>Library</TableCell>
                  <TableCell>{name}</TableCell>
                </TableRow>
                <TableRow>
                  <TableCell>Items in cart</TableCell>
                  <TableCell>{count}</TableCell>
                </TableRow>
              </TableBody>
            </Table>
          ) : tab === 3 ? (
            <Alert severity={count ? "success" : "info"}>
              {count ? "Your cart is ready." : "Add an item on the Button tab."}
            </Alert>
          ) : (
            <Tooltip title={saved ? "Remove from favorites" : "Add to favorites"}>
              <IconButton onClick={() => setSaved(!saved)}>
                <SvgIcon>
                  <path
                    fill={saved ? "#ed9c16" : "currentColor"}
                    d="M12 2l3 6.6 7 .8-5.1 5 1.2 7.1-6.1-3.4-6.1 3.4 1.2-7.1L2 9.4l7-.8Z"
                  />
                </SvgIcon>
              </IconButton>
            </Tooltip>
          )}
        </div>
      </Card>
      <Card variant="outlined" className="album">
        <svg
          viewBox="0 0 120 120"
          width={120}
          height={120}
          role="img"
          aria-label="Sunset above the mountains"
        >
          <path fill="#ffdca5" d="M0 0h120v120H0z" />
          <circle cx="78" cy="43" r="26" fill="#f68051" />
          <path fill="#7295aa" d="M0 39L28 25 70 73 100 55 120 71V120H0Z" />
          <path fill="#305772" d="M0 55L44 83 94 48 120 38V120H0Z" />
          <path fill="#173451" d="M0 75L44 97 80 88 120 64V120H0Z" />
          <path fill="#acd9e1" d="M39 120Q100 108 54 102T74 86Q28 94 49 104T12 120Z" />
        </svg>
        <Stack spacing={1}>
          <Typography variant="subtitle1">Valley at dusk</Typography>
          <Typography variant="caption">Sounds of nature</Typography>
          <div className="transport">
            <IconButton disabled aria-label="Previous">
              <SvgIcon>
                <path d="M5 5h2v14H5zm14 0L8 12l11 7z" />
              </SvgIcon>
            </IconButton>
            <IconButton
              aria-label={paused ? "Play music" : "Pause music"}
              onClick={() => setPaused(!paused)}
            >
              <SvgIcon>
                <path d={paused ? "M7 4v16l13-8z" : "M6 4h4v16H6zm8 0h4v16h-4z"} />
              </SvgIcon>
            </IconButton>
            <IconButton disabled aria-label="Next">
              <SvgIcon>
                <path d="M17 5h2v14h-2zM5 5v14l11-7z" />
              </SvgIcon>
            </IconButton>
          </div>
        </Stack>
      </Card>
      <Card variant="outlined" className="song-settings">
        <div className="volume-label">
          <Typography variant="subtitle2">Volume</Typography>
          <Chip label={volume + "%"} />
        </div>
        <Slider
          aria-label="Volume"
          value={volume}
          onChange={(_, value) => setVolume(Number(value))}
        />
        <Rating
          name="track-rating"
          value={score}
          onChange={(_, value) => setScore(value ?? 0)}
        />
      </Card>
    </div>
  );
}
