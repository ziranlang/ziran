import { useState } from "../../modules/react";
import {
  Autocomplete,
  Button,
  ButtonBase,
  ButtonGroup,
  Checkbox,
  Fab,
  FilledInput,
  FormControl,
  FormControlLabel,
  FormGroup,
  FormHelperText,
  FormLabel,
  IconButton,
  Input,
  InputAdornment,
  InputBase,
  InputLabel,
  MenuItem,
  NativeSelect,
  OutlinedInput,
  Radio,
  RadioGroup,
  Rating,
  Select,
  Slider,
  SvgIcon,
  Switch,
  TextField,
  ToggleButton,
  ToggleButtonGroup
} from "../../modules/mui/material";

export function ButtonVariants() {
  const [message, setMessage] = useState("");
  return (
    <div className="cluster">
      <Button onClick={() => setMessage("Text clicked")}>Text</Button>
      <Button variant="contained" onClick={() => setMessage("Contained clicked")}>
        Contained
      </Button>
      <Button variant="outlined" onClick={() => setMessage("Outlined clicked")}>
        Outlined
      </Button>
      <output>{message}</output>
    </div>
  );
}

export function RatingStars() {
  const [score, setScore] = useState(4);
  return (
    <div className="cluster">
      <Rating
        name="experience"
        value={score}
        onChange={(_, value) => setScore(value ?? 0)}
      />
      <strong>{score} / 5</strong>
    </div>
  );
}

export function Switches() {
  const [alerts, setAlerts] = useState(true);
  return (
    <FormGroup>
      <FormControlLabel
        label="Notifications"
        control={
          <Switch checked={alerts} onChange={(_, checked) => setAlerts(checked)} />
        }
      />
      <FormControlLabel label="Play a sound" control={<Switch disabled={!alerts} />} />
    </FormGroup>
  );
}

export function SliderControl() {
  const [volume, setVolume] = useState(65);
  return (
    <div className="cluster wide">
      <SvgIcon titleAccess="Volume">
        <path d="M3 9v6h4l5 4V5L7 9zm11-1v8a4.5 4.5 0 0 0 0-8m0-4v2a6.5 6.5 0 0 1 0 12v2a8.5 8.5 0 0 0 0-16" />
      </SvgIcon>
      <Slider
        aria-label="Volume"
        value={volume}
        onChange={(_, value) => setVolume(Number(value))}
      />
      <strong>{volume}%</strong>
    </div>
  );
}

export function TextFieldInput() {
  const [name, setName] = useState("Ada");
  return (
    <TextField
      id="name"
      label="Display name"
      value={name}
      onChange={(event) => setName(event.target.value)}
      helperText={name ? "Hello, " + name + "!" : "Enter your name"}
    />
  );
}

export function ToggleButtons() {
  const [period, setPeriod] = useState("week");
  return (
    <ToggleButtonGroup
      exclusive
      value={period}
      onChange={(_, value) => {
        if (value) {
          setPeriod(value);
        }
      }}
    >
      <ToggleButton value="day">Day</ToggleButton>
      <ToggleButton value="week">Week</ToggleButton>
      <ToggleButton value="month">Month</ToggleButton>
    </ToggleButtonGroup>
  );
}

export function AutocompleteCities() {
  return (
    <Autocomplete
      id="city"
      options={["Asunción", "Barcelona", "Berlin", "London", "Paris", "Porto", "Tokyo"]}
      renderInput={(params) => (
        <TextField {...params} label="City" placeholder="Try Paris or Porto" />
      )}
    />
  );
}

export function Checkboxes() {
  const [first, setFirst] = useState(true);
  const [second, setSecond] = useState(false);
  return (
    <FormGroup>
      <FormControlLabel
        label="Select all"
        control={
          <Checkbox
            checked={first && second}
            indeterminate={first !== second}
            onChange={(_, value) => {
              setFirst(value);
              setSecond(value);
            }}
          />
        }
      />
      <div className="cluster">
        <FormControlLabel
          label="Photos"
          control={
            <Checkbox checked={first} onChange={(_, value) => setFirst(value)} />
          }
        />
        <FormControlLabel
          label="Videos"
          control={
            <Checkbox checked={second} onChange={(_, value) => setSecond(value)} />
          }
        />
      </div>
    </FormGroup>
  );
}

export function RadioButtons() {
  const [speed, setSpeed] = useState("express");
  return (
    <FormControl>
      <FormLabel>Delivery</FormLabel>
      <RadioGroup
        row
        name="delivery"
        value={speed}
        onChange={(_, value) => setSpeed(value)}
      >
        <FormControlLabel label="Standard" control={<Radio value="standard" />} />
        <FormControlLabel label="Express" control={<Radio value="express" />} />
      </RadioGroup>
      <FormHelperText>
        {speed === "express" ? "Arrives tomorrow" : "Arrives in 3–5 days"}
      </FormHelperText>
    </FormControl>
  );
}

export function SelectMenus() {
  const [size, setSize] = useState("M");
  return (
    <div className="cluster">
      <Select aria-label="Size" value={size} onChange={(e) => setSize(e.target.value)}>
        <MenuItem value="S">Small</MenuItem>
        <MenuItem value="M">Medium</MenuItem>
        <MenuItem value="L">Large</MenuItem>
      </Select>
      <NativeSelect
        aria-label="Native size"
        value={size}
        onChange={(e) => setSize(e.target.value)}
      >
        <option value="S">S</option>
        <option value="M">M</option>
        <option value="L">L</option>
      </NativeSelect>
    </div>
  );
}

export function ButtonGroups() {
  const [count, setCount] = useState(1);
  return (
    <div className="cluster">
      <ButtonGroup>
        <Button
          variant="outlined"
          disabled={count === 0}
          onClick={() => setCount(count - 1)}
        >
          −
        </Button>
        <Button variant="outlined" onClick={() => setCount(1)}>
          Reset
        </Button>
        <Button variant="outlined" onClick={() => setCount(count + 1)}>
          +
        </Button>
      </ButtonGroup>
      <strong>{count}</strong>
    </div>
  );
}

export function FloatingActionButton() {
  const [count, setCount] = useState(0);
  return (
    <div className="cluster">
      <Fab aria-label="Add" onClick={() => setCount(count + 1)}>
        +
      </Fab>
      <Fab variant="extended" onClick={() => setCount(count + 1)}>
        + Add item
      </Fab>
      <output>{count} added</output>
    </div>
  );
}

export function IconButtons() {
  const [saved, setSaved] = useState(false);
  return (
    <div className="cluster">
      <IconButton aria-label="Favorite" onClick={() => setSaved(!saved)}>
        <SvgIcon>
          <path
            fill={saved ? "#e33264" : "currentColor"}
            d="M12 21 3 12C-3 5 6-2 12 5c6-7 15 0 9 7Z"
          />
        </SvgIcon>
      </IconButton>
      <ButtonBase onClick={() => setSaved(!saved)}>
        {saved ? "Remove favorite" : "Add to favorites"}
      </ButtonBase>
    </div>
  );
}

export function InputVariants() {
  return (
    <div className="fields">
      <InputBase aria-label="Base" placeholder="Base" />
      <Input aria-label="Standard" placeholder="Standard" />
      <FilledInput aria-label="Filled" placeholder="Filled" />
      <OutlinedInput aria-label="Outlined" placeholder="Outlined" />
    </div>
  );
}

export function InputAdornments() {
  return (
    <FormControl>
      <InputLabel htmlFor="distance">Distance</InputLabel>
      <Input
        id="distance"
        type="number"
        defaultValue="42"
        endAdornment={<InputAdornment position="end">km</InputAdornment>}
      />
    </FormControl>
  );
}
