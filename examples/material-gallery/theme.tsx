import { useState } from "../../modules/react";
import {
  Button,
  FormControlLabel,
  Slider,
  Switch,
  TextField,
  Typography
} from "../../modules/mui/material";

export function ThemePreview() {
  const [name, setName] = useState("Design team");
  const [alerts, setAlerts] = useState(true);
  const [volume, setVolume] = useState(65);
  const [saved, setSaved] = useState(false);
  return (
    <div className="settings">
      <Typography variant="h6">Workspace settings</Typography>
      <TextField
        id="workspace"
        label="Workspace name"
        value={name}
        onChange={(event) => {
          setName(event.target.value);
          setSaved(false);
        }}
      />
      <FormControlLabel
        label="Notifications"
        control={
          <Switch
            checked={alerts}
            onChange={(_, checked) => {
              setAlerts(checked);
              setSaved(false);
            }}
          />
        }
      />
      <div className="cluster wide">
        <Slider
          aria-label="Volume"
          disabled={!alerts}
          value={volume}
          onChange={(_, value) => {
            setVolume(Number(value));
            setSaved(false);
          }}
        />
        <strong>{volume}%</strong>
      </div>
      <div className="cluster">
        <Button
          variant="outlined"
          onClick={() => {
            setName("Design team");
            setAlerts(true);
            setVolume(65);
            setSaved(false);
          }}
        >
          Reset
        </Button>
        <Button variant="contained" disabled={!name} onClick={() => setSaved(true)}>
          {saved ? "Saved" : "Save changes"}
        </Button>
      </div>
    </div>
  );
}
