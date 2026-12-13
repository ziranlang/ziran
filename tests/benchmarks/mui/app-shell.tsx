import { useState } from "react";
import {
  Accordion,
  AccordionDetails,
  AccordionSummary,
  Button,
  Card,
  CardContent,
  Dialog,
  DialogActions,
  DialogContent,
  DialogTitle,
  List,
  ListItem,
  ListItemText,
  Paper,
  Switch,
  Tab,
  Tabs,
  TextField,
  Typography
} from "@mui/material";

const members: { id: number; name: string; role: string }[] = [];
for (let i = 0; i < 8; i++) {
  members.push({
    id: i,
    name: "Member " + (i + 1),
    role: i % 2 === 0 ? "Editor" : "Viewer"
  });
}

export function App() {
  const [tab, setTab] = useState(0);
  const [dialogOpen, setDialogOpen] = useState(false);
  const [guideOpen, setGuideOpen] = useState(false);
  const [alerts, setAlerts] = useState(true);
  const [autosave, setAutosave] = useState(false);
  return (
    <div id="shell-app">
      <Tabs id="shell-tabs" value={tab} onChange={(_, value) => setTab(value)}>
        <Tab id="tab-overview" label="Overview" />
        <Tab id="tab-members" label="Members" />
        <Tab id="tab-settings" label="Settings" />
      </Tabs>
      <Paper id="panel">
        <p id="panel-view">
          {tab === 0
            ? "Overview panel"
            : tab === 1
              ? "Members panel"
              : "Settings panel"}
        </p>
        {tab === 0 ? (
          <div id="panel-content">
            <Card variant="outlined">
              <CardContent>
                <Typography variant="h6" component="h2">
                  Throughput
                </Typography>
                <p id="throughput-view">1,204 tasks per week</p>
              </CardContent>
            </Card>
            <Card variant="outlined">
              <CardContent>
                <Typography variant="h6" component="h2">
                  Quality
                </Typography>
                <p id="quality-view">96% acceptance</p>
              </CardContent>
            </Card>
            <Card variant="outlined">
              <CardContent>
                <Typography variant="h6" component="h2">
                  Backlog
                </Typography>
                <p id="backlog-view">37 open tasks</p>
              </CardContent>
            </Card>
          </div>
        ) : tab === 1 ? (
          <List id="member-list">
            {members.map((member) => (
              <ListItem key={member.id} id={"member-" + member.id}>
                <ListItemText primary={member.name} secondary={member.role} />
              </ListItem>
            ))}
          </List>
        ) : (
          <div id="panel-content">
            <Typography variant="h6" component="h2">
              Preferences
            </Typography>
            <p id="alerts-view">{alerts ? "Alerts on" : "Alerts off"}</p>
            <Switch
              id="alerts-switch"
              checked={alerts}
              onChange={(event) => setAlerts(event.target.checked)}
            />
            <p id="autosave-view">{autosave ? "Autosave on" : "Autosave off"}</p>
            <Switch
              id="autosave-switch"
              checked={autosave}
              onChange={(event) => setAutosave(event.target.checked)}
            />
          </div>
        )}
      </Paper>
      <Button
        id="btn-open-dialog"
        variant="contained"
        onClick={() => setDialogOpen(true)}
      >
        Open dialog
      </Button>
      <Button
        id="btn-toggle-guide"
        variant="text"
        onClick={() => setGuideOpen(!guideOpen)}
      >
        Toggle guide
      </Button>
      <Accordion
        id="shell-guide"
        expanded={guideOpen}
        onChange={(_, value) => setGuideOpen(value)}
      >
        <AccordionSummary id="guide-summary">Field guide</AccordionSummary>
        <AccordionDetails>
          <p id="guide-text">{guideOpen ? "Guide expanded" : "Guide hidden"}</p>
        </AccordionDetails>
      </Accordion>
      <Dialog id="shell-dialog" open={dialogOpen} onClose={() => setDialogOpen(false)}>
        <DialogTitle id="dialog-title">Invite member</DialogTitle>
        <DialogContent>
          <TextField id="dialog-name" label="Name" fullWidth />
          <TextField id="dialog-email" label="Email" fullWidth />
        </DialogContent>
        <DialogActions>
          <Button id="btn-cancel" onClick={() => setDialogOpen(false)}>
            Cancel
          </Button>
          <Button
            id="btn-confirm"
            variant="contained"
            onClick={() => setDialogOpen(false)}
          >
            Invite
          </Button>
        </DialogActions>
      </Dialog>
      <span id="bench-ready" />
    </div>
  );
}
