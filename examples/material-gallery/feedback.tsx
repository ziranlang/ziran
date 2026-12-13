import { useState } from "../../modules/react";
import {
  Alert,
  AlertTitle,
  Backdrop,
  Button,
  CircularProgress,
  Dialog,
  DialogActions,
  DialogContent,
  DialogContentText,
  DialogTitle,
  LinearProgress,
  Skeleton,
  Slider,
  Snackbar,
  SnackbarContent,
  Stack
} from "../../modules/mui/material";

export function Alerts() {
  const [success, setSuccess] = useState(true);
  return (
    <Stack spacing={1}>
      <Alert severity={success ? "success" : "warning"}>
        <div>
          <AlertTitle>{success ? "Saved" : "Offline"}</AlertTitle>
          {success ? "Your changes are up to date." : "Changes are stored locally."}
        </div>
      </Alert>
      <Button onClick={() => setSuccess(!success)}>
        {success ? "Go offline" : "Reconnect"}
      </Button>
    </Stack>
  );
}

export function ProgressIndicators() {
  const [value, setValue] = useState(60);
  return (
    <div className="cluster wide">
      <CircularProgress variant="determinate" value={value} />
      <Stack spacing={1} className="stretch">
        <LinearProgress variant="determinate" value={value} />
        <Slider
          aria-label="Progress"
          value={value}
          onChange={(_, n) => setValue(Number(n))}
        />
      </Stack>
      <strong>{value}%</strong>
    </div>
  );
}

export function DialogWindow() {
  const [open, setOpen] = useState(false);
  const [saved, setSaved] = useState(false);
  return (
    <div>
      <Button variant="outlined" onClick={() => setOpen(true)}>
        {saved ? "Saved · Open again" : "Open dialog"}
      </Button>
      <Dialog open={open} aria-labelledby="title" onClose={() => setOpen(false)}>
        <DialogTitle id="title">Save changes?</DialogTitle>
        <DialogContent>
          <DialogContentText>You can edit this draft later.</DialogContentText>
        </DialogContent>
        <DialogActions>
          <Button onClick={() => setOpen(false)}>Cancel</Button>
          <Button
            onClick={() => {
              setSaved(true);
              setOpen(false);
            }}
          >
            Save
          </Button>
        </DialogActions>
      </Dialog>
    </div>
  );
}

export function SnackbarMessage() {
  const [archived, setArchived] = useState(false);
  return (
    <div>
      <Button variant="outlined" disabled={archived} onClick={() => setArchived(true)}>
        Archive message
      </Button>
      <Snackbar
        open={archived}
        anchorOrigin={{ horizontal: "center", vertical: "bottom" }}
      >
        <SnackbarContent
          message="Archived"
          action={<Button onClick={() => setArchived(false)}>Undo</Button>}
        />
      </Snackbar>
    </div>
  );
}

export function LoadingSkeleton() {
  const [loading, setLoading] = useState(true);
  return (
    <Stack spacing={1}>
      {loading ? (
        <div className="cluster">
          <Skeleton variant="circular" width={40} height={40} />
          <div>
            <Skeleton width={132} height={18} />
            <Skeleton width={92} height={18} />
          </div>
        </div>
      ) : (
        <strong>All messages loaded</strong>
      )}
      <Button onClick={() => setLoading(!loading)}>
        {loading ? "Finish loading" : "Show skeleton"}
      </Button>
    </Stack>
  );
}

export function BackdropOverlay() {
  const [open, setOpen] = useState(false);
  return (
    <div>
      <Button variant="outlined" onClick={() => setOpen(!open)}>
        Show backdrop
      </Button>
      <Backdrop open={open} onClick={() => setOpen(false)}>
        <CircularProgress />
        <span>Click to dismiss</span>
      </Backdrop>
    </div>
  );
}
