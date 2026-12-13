import { useState } from "../../modules/react";
import {
  Accordion,
  AccordionActions,
  AccordionDetails,
  AccordionSummary,
  AppBar,
  Button,
  Card,
  CardActionArea,
  CardActions,
  CardContent,
  CardHeader,
  CardMedia,
  IconButton,
  Paper,
  Stack,
  SvgIcon,
  Toolbar,
  Typography
} from "../../modules/mui/material";

export function AccordionPanels() {
  const [open, setOpen] = useState(true);
  const [weekly, setWeekly] = useState(false);
  return (
    <Accordion expanded={open} onChange={(_, value) => setOpen(value)}>
      <AccordionSummary expandIcon={<span>⌄</span>}>Email updates</AccordionSummary>
      <AccordionDetails>
        {weekly ? "A digest every Monday." : "A summary every morning."}
      </AccordionDetails>
      <AccordionActions>
        <Button onClick={() => setWeekly(!weekly)}>
          {weekly ? "Switch to daily" : "Switch to weekly"}
        </Button>
      </AccordionActions>
    </Accordion>
  );
}

export function MediaCard() {
  const [saved, setSaved] = useState(false);
  const [details, setDetails] = useState(false);
  return (
    <Card variant="outlined">
      <CardHeader title="Kingfisher" subheader="Birds of the river" />
      <CardActionArea onClick={() => setDetails(!details)}>
        <CardMedia
          component="img"
          image="/assets/mascot-proposals/02-kingfisher.png"
          alt="Illustrated kingfisher"
        />
        <CardContent>
          {details
            ? "Watch for a splash as it dives for fish."
            : "Tap for a field note"}
        </CardContent>
      </CardActionArea>
      <CardActions>
        <Button onClick={() => setSaved(!saved)}>{saved ? "Saved ✓" : "Save"}</Button>
      </CardActions>
    </Card>
  );
}

export function AppBarMenu() {
  const [inbox, setInbox] = useState(true);
  return (
    <AppBar position="static">
      <Toolbar>
        <IconButton aria-label="Switch mailbox" onClick={() => setInbox(!inbox)}>
          <SvgIcon>
            <path d="M3 5h18v2H3zm0 6h18v2H3zm0 6h18v2H3z" />
          </SvgIcon>
        </IconButton>
        <Typography variant="h6" className="stretch">
          {inbox ? "Inbox" : "Drafts"}
        </Typography>
        <Button color="inherit" onClick={() => setInbox(!inbox)}>
          {inbox ? "Drafts" : "Inbox"}
        </Button>
      </Toolbar>
    </AppBar>
  );
}

export function PaperElevation() {
  return (
    <Stack direction="row" spacing={2}>
      <Paper elevation={1}>1</Paper>
      <Paper elevation={4}>4</Paper>
      <Paper elevation={8}>8</Paper>
    </Stack>
  );
}
