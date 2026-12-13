import { useState } from "react";
import {
  Checkbox,
  FormControlLabel,
  Radio,
  RadioGroup,
  Slider,
  Switch,
  TextField
} from "@mui/material";

export function App() {
  const [name, setName] = useState("");
  const [email, setEmail] = useState("");
  const [done, setDone] = useState(false);
  const [subscribe, setSubscribe] = useState(true);
  const [size, setSize] = useState("m");
  const [volume, setVolume] = useState(50);
  const emailValid = email === "" || email.indexOf("@") > 0;
  return (
    <div id="form">
      <TextField
        id="input-name"
        label="Full name"
        value={name}
        onChange={(event) => setName(event.target.value)}
        helperText={name.length + " characters"}
        fullWidth
      />
      <TextField
        id="input-email"
        label="Email"
        value={email}
        onChange={(event) => setEmail(event.target.value)}
        error={!emailValid}
        helperText={emailValid ? "Looks good" : "Email needs an @"}
        fullWidth
      />
      <FormControlLabel
        id="opt-done"
        control={
          <Checkbox
            checked={done}
            onChange={(event) => setDone(event.target.checked)}
          />
        }
        label="Task complete"
      />
      <FormControlLabel
        id="opt-subscribe"
        control={
          <Switch
            checked={subscribe}
            onChange={(event) => setSubscribe(event.target.checked)}
          />
        }
        label="Subscribe"
      />
      <RadioGroup id="size-group" value={size} onChange={(_, value) => setSize(value)}>
        <FormControlLabel
          value="s"
          control={<Radio id="size-s" value="s" />}
          label="Small"
        />
        <FormControlLabel
          value="m"
          control={<Radio id="size-m" value="m" />}
          label="Medium"
        />
        <FormControlLabel
          value="l"
          control={<Radio id="size-l" value="l" />}
          label="Large"
        />
      </RadioGroup>
      <Slider
        id="input-volume"
        value={volume}
        min={0}
        max={100}
        step={5}
        onChange={(_, value) => setVolume(Number(value))}
      />
      <p id="form-summary">
        {name || "anonymous"} - {email || "no email"} - {done ? "done" : "open"} -{" "}
        {subscribe ? "subscribed" : "unsubscribed"} - size {size} - volume {volume}
      </p>
      <span id="bench-ready" />
    </div>
  );
}
