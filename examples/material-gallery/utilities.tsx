import { useState } from "../../modules/react";
import {
  Button,
  ClickAwayListener,
  Collapse,
  CssBaseline,
  Fade,
  GlobalStyles,
  Grow,
  InitColorSchemeScript,
  Modal,
  NoSsr,
  Popover,
  Popper,
  Portal,
  ScopedCssBaseline,
  Slide,
  TextareaAutosize,
  Zoom
} from "../../modules/mui/material";

export function TextareaAutosizing() {
  return (
    <TextareaAutosize
      aria-label="Notes"
      minRows={2}
      maxRows={5}
      placeholder="Write a few lines…"
    />
  );
}

export function Transitions() {
  const [show, setShow] = useState(true);
  return (
    <div className="center">
      <div className="cluster motion">
        <Fade in={show}>
          <span>Fade</span>
        </Fade>
        <Grow in={show}>
          <span>Grow</span>
        </Grow>
        <Slide in={show} direction="up">
          <span>Slide</span>
        </Slide>
        <Zoom in={show}>
          <span>Zoom</span>
        </Zoom>
      </div>
      <Collapse in={show}>
        <span>Collapse</span>
      </Collapse>
      <Button onClick={() => setShow(!show)}>{show ? "Hide" : "Show"}</Button>
    </div>
  );
}

export function ModalPanel() {
  const [open, setOpen] = useState(false);
  return (
    <div>
      <Button variant="outlined" onClick={() => setOpen(true)}>
        Open modal
      </Button>
      <Modal open={open} onClose={() => setOpen(false)}>
        <div className="panel">
          <strong>Keyboard shortcut</strong>
          <p>Press Escape to dismiss.</p>
          <Button onClick={() => setOpen(false)}>Close</Button>
        </div>
      </Modal>
    </div>
  );
}

export function PopoverAndPopper() {
  const [active, setActive] = useState("");
  return (
    <ClickAwayListener onClickAway={() => setActive("")}>
      <div className="cluster">
        <Button
          variant="outlined"
          onClick={() => setActive(active === "popover" ? "" : "popover")}
        >
          Popover
        </Button>
        <Popover open={active === "popover"}>
          <div className="note">Click outside to close</div>
        </Popover>
        <Button
          variant="outlined"
          id="anchor"
          onClick={() => setActive(active === "popper" ? "" : "popper")}
        >
          Popper
        </Button>
        <Popper open={active === "popper"} anchorEl="anchor" placement="bottom">
          <div className="note">Anchored here</div>
        </Popper>
      </div>
    </ClickAwayListener>
  );
}

export function PortalDestination() {
  const [outside, setOutside] = useState(true);
  return (
    <div className="center">
      <Button onClick={() => setOutside(!outside)}>
        {outside ? "Move inside" : "Move to body"}
      </Button>
      <Portal disablePortal={!outside}>
        <div className="note destination">
          {outside ? "At document body" : "Inside the parent"}
        </div>
      </Portal>
    </div>
  );
}

export function ClientRendering() {
  const [accent, setAccent] = useState(true);
  return (
    <ScopedCssBaseline>
      <CssBaseline />
      <InitColorSchemeScript defaultMode="system" />
      <GlobalStyles
        styles={{
          ".paint": { color: accent ? "#1976d2" : "#ab47bc", fontWeight: 700 }
        }}
      />
      <NoSsr defer>
        <span className="paint">Rendered in the browser</span>
      </NoSsr>
      <Button onClick={() => setAccent(!accent)}>Change color</Button>
    </ScopedCssBaseline>
  );
}
