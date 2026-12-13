import { useState } from "../../../modules/react";
import {
  Button,
  Card,
  Checkbox,
  Dialog,
  DialogActions,
  DialogContent,
  DialogTitle,
  FormControlLabel,
  TextField,
  Typography
} from "../../../modules/mui/material";

// The saved profile and the open editor deliberately have separate lifetimes.
export function Profile() {
  const [name, saveName] = useState("Mira");
  const [updates, saveUpdates] = useState(false);
  const [revision, saveRevision] = useState(0);
  const [draft, edit] = useState("");
  const [optedIn, optIn] = useState(false);
  const [open, show] = useState(false);
  const [error, warn] = useState("");

  function begin() {
    edit(name);
    optIn(updates);
    warn("");
    show(true);
  }

  function submit() {
    if (draft.trim().length < 3) {
      warn("Enter at least three characters");
      return;
    }
    saveName(draft.trim());
    saveUpdates(optedIn);
    saveRevision(revision + 1);
    show(false);
  }

  return (
    <Card>
      <Typography component="h1" variant="h5">
        Profile
      </Typography>
      <p id="summary">{name + (updates ? " · Weekly updates" : " · No updates")}</p>
      <Button id="edit" onClick={begin}>
        Edit profile
      </Button>
      <p id="receipt" role="status" aria-live="polite">
        {revision ? "Saved version " + revision : "No changes saved"}
      </p>
      <Dialog
        open={open}
        transitionDuration={0}
        aria-labelledby="title"
        onClose={() => show(false)}
      >
        <DialogTitle id="title">Edit profile</DialogTitle>
        <form method="dialog" noValidate onSubmit={submit}>
          <DialogContent>
            <TextField
              id="name"
              required
              autoFocus
              label="Display name"
              value={draft}
              onChange={(event) => {
                edit(event.target.value);
                warn("");
              }}
              error={Boolean(error)}
              helperText={error || "Shown on your profile"}
            />
            <FormControlLabel
              label="Weekly updates"
              control={
                <Checkbox
                  checked={optedIn}
                  onChange={(_event, checked) => optIn(checked)}
                />
              }
            />
          </DialogContent>
          <DialogActions>
            <Button id="cancel" type="button" onClick={() => show(false)}>
              Cancel
            </Button>
            <Button id="save" type="submit">
              Save
            </Button>
          </DialogActions>
        </form>
      </Dialog>
    </Card>
  );
}
