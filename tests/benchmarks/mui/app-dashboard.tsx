import { useState } from "react";
import {
  Accordion,
  AccordionDetails,
  AccordionSummary,
  AppBar,
  Button,
  Checkbox,
  Chip,
  CircularProgress,
  Divider,
  FormControlLabel,
  Grid,
  LinearProgress,
  List,
  ListItem,
  ListItemIcon,
  ListItemText,
  Paper,
  Radio,
  RadioGroup,
  Slider,
  Switch,
  Tab,
  Table,
  TableBody,
  TableCell,
  TableRow,
  Tabs,
  TextField,
  Toolbar,
  Typography
} from "@mui/material";

const activity: { id: number; title: string; detail: string; fresh: boolean }[] = [];
for (let i = 0; i < 100; i++) {
  activity.push({
    id: i,
    title: "Event " + (i + 1),
    detail:
      (i % 2 === 0 ? "Sync completed" : "Draft edited") + " - " + i * 3 + " min ago",
    fresh: i % 4 !== 3
  });
}

const metrics = [
  { name: "Deploys", value: "128", share: "96%" },
  { name: "Reviews", value: "372", share: "88%" },
  { name: "Incidents", value: "3", share: "12%" },
  { name: "Uptime", value: "99.95%", share: "100%" },
  { name: "Answers", value: "1,204", share: "71%" },
  { name: "Returns", value: "18", share: "4%" }
];

export function App() {
  const [name, setName] = useState("Ada Lovelace");
  const [email, setEmail] = useState("ada@example.org");
  const [weekly, setWeekly] = useState(true);
  const [digest, setDigest] = useState(false);
  const [compact, setCompact] = useState(true);
  const [plan, setPlan] = useState("plus");
  const [volume, setVolume] = useState(45);
  const [tab, setTab] = useState(0);
  const [guideOpen, setGuideOpen] = useState(false);
  const progress = 62;

  return (
    <div id="dashboard">
      <AppBar position="static">
        <Toolbar>
          <Typography variant="h6" component="h1" id="app-title">
            Studio dashboard
          </Typography>
          <Chip id="version-chip" label="v2.1" />
        </Toolbar>
      </AppBar>
      <Grid container spacing={2} id="dashboard-body">
        <Grid size={6}>
          <Paper id="profile-card">
            <Typography variant="h6" component="h2">
              Profile
            </Typography>
            <TextField
              id="profile-name"
              label="Name"
              value={name}
              onChange={(event) => setName(event.target.value)}
              fullWidth
            />
            <TextField
              id="profile-email"
              label="Email"
              value={email}
              onChange={(event) => setEmail(event.target.value)}
              fullWidth
            />
            <FormControlLabel
              id="opt-weekly"
              control={
                <Checkbox
                  checked={weekly}
                  onChange={(event) => setWeekly(event.target.checked)}
                />
              }
              label="Weekly summary"
            />
            <FormControlLabel
              id="opt-digest"
              control={
                <Checkbox
                  checked={digest}
                  onChange={(event) => setDigest(event.target.checked)}
                />
              }
              label="Daily digest"
            />
            <FormControlLabel
              id="opt-compact"
              control={
                <Switch
                  checked={compact}
                  onChange={(event) => setCompact(event.target.checked)}
                />
              }
              label="Compact layout"
            />
            <RadioGroup
              id="plan-group"
              value={plan}
              onChange={(_, value) => setPlan(value)}
            >
              <FormControlLabel
                value="free"
                control={<Radio id="plan-free" value="free" />}
                label="Free"
              />
              <FormControlLabel
                value="plus"
                control={<Radio id="plan-plus" value="plus" />}
                label="Plus"
              />
              <FormControlLabel
                value="pro"
                control={<Radio id="plan-pro" value="pro" />}
                label="Pro"
              />
            </RadioGroup>
            <Slider
              id="dashboard-volume"
              value={volume}
              min={0}
              max={100}
              step={5}
              onChange={(_, value) => setVolume(Number(value))}
            />
            <Button id="save-profile" variant="contained">
              Save profile
            </Button>
            <Button id="reset-profile" variant="text">
              Reset
            </Button>
          </Paper>
        </Grid>
        <Grid size={6}>
          <Paper id="activity-card">
            <Typography variant="h6" component="h2">
              Recent activity
            </Typography>
            <LinearProgress
              id="activity-progress"
              variant="determinate"
              value={progress}
            />
            <List id="activity-list">
              {activity.map((item) => (
                <ListItem key={item.id} id={"activity-" + item.id}>
                  <ListItemIcon>
                    <span className={item.fresh ? "dot fresh" : "dot stale"} />
                  </ListItemIcon>
                  <ListItemText primary={item.title} secondary={item.detail} />
                  <Chip label={item.fresh ? "Fresh" : "Stale"} size="small" />
                </ListItem>
              ))}
            </List>
          </Paper>
        </Grid>
      </Grid>
      <Paper id="metrics-card">
        <Tabs id="metrics-tabs" value={tab} onChange={(_, value) => setTab(value)}>
          <Tab id="metrics-week" label="Week" />
          <Tab id="metrics-month" label="Month" />
          <Tab id="metrics-year" label="Year" />
        </Tabs>
        <p id="metrics-view">
          {tab === 0 ? "Weekly totals" : tab === 1 ? "Monthly totals" : "Yearly totals"}
        </p>
        <Table id="metrics-table">
          <TableBody>
            {metrics.map((row) => (
              <TableRow key={row.name}>
                <TableCell>{row.name}</TableCell>
                <TableCell>{row.value}</TableCell>
                <TableCell>{row.share}</TableCell>
              </TableRow>
            ))}
          </TableBody>
        </Table>
        <CircularProgress id="metrics-spinner" variant="determinate" value={progress} />
        <Accordion
          id="guide"
          expanded={guideOpen}
          onChange={(_, value) => setGuideOpen(value)}
        >
          <AccordionSummary id="guide-summary">Setup guide</AccordionSummary>
          <AccordionDetails>
            <p id="guide-text">{guideOpen ? "Guide expanded" : "Guide hidden"}</p>
          </AccordionDetails>
        </Accordion>
        <Divider />
        <span id="bench-ready" />
      </Paper>
    </div>
  );
}
