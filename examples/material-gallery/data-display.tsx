import { useState } from "../../modules/react";
import {
  Avatar,
  AvatarGroup,
  Badge,
  Button,
  Chip,
  Divider,
  Icon,
  IconButton,
  List,
  ListItem,
  ListItemAvatar,
  ListItemButton,
  ListItemIcon,
  ListItemSecondaryAction,
  ListItemText,
  ListSubheader,
  Stack,
  SvgIcon,
  Switch,
  Table,
  TableBody,
  TableCell,
  TableContainer,
  TableFooter,
  TableHead,
  TablePagination,
  TablePaginationActions,
  TableRow,
  TableSortLabel,
  Tooltip,
  Typography
} from "../../modules/mui/material";

export function Avatars() {
  const [compact, setCompact] = useState(true);
  return (
    <div className="cluster">
      <AvatarGroup max={compact ? 4 : 5}>
        <Avatar className="violet">JD</Avatar>
        <Avatar className="coral">M</Avatar>
        <Avatar className="teal">AK</Avatar>
        <Avatar className="blue">T</Avatar>
        <Avatar className="violet">N</Avatar>
      </AvatarGroup>
      <Button onClick={() => setCompact(!compact)}>
        {compact ? "Show all" : "Less"}
      </Button>
    </div>
  );
}

export function NotificationBadge() {
  const [messages, setMessages] = useState(3);
  return (
    <div className="cluster">
      <Badge badgeContent={messages} max={9}>
        <SvgIcon titleAccess="Mail">
          <path d="M2 4h20v16H2zm2 2v1l8 5 8-5V6l-8 4.8Z" />
        </SvgIcon>
      </Badge>
      <Button onClick={() => setMessages(messages + 1)}>Add</Button>
      <Button disabled={messages === 0} onClick={() => setMessages(0)}>
        Clear
      </Button>
    </div>
  );
}

export function Chips() {
  return (
    <div className="cluster">
      <Chip label="Design" color="secondary" />
      <Chip label="In review" color="primary" />
      <Chip label="Approved" color="success" />
    </div>
  );
}

export function Lists() {
  const [online, setOnline] = useState(true);
  return (
    <List>
      <ListSubheader>Team</ListSubheader>
      <ListItem>
        <ListItemAvatar>
          <Avatar className="violet">AL</Avatar>
        </ListItemAvatar>
        <ListItemText primary="Alex Lin" secondary={online ? "Available" : "Away"} />
        <ListItemSecondaryAction>
          <Switch
            aria-label="Available"
            checked={online}
            onChange={(_, value) => setOnline(value)}
          />
        </ListItemSecondaryAction>
      </ListItem>
      <Divider />
      <ListItem>
        <ListItemButton component="button" onClick={() => setOnline(!online)}>
          <ListItemIcon>
            <Icon>↻</Icon>
          </ListItemIcon>
          Change status
        </ListItemButton>
      </ListItem>
    </List>
  );
}

export function Tooltips() {
  const [starred, setStarred] = useState(false);
  return (
    <Tooltip title={starred ? "Remove star" : "Add star"}>
      <IconButton onClick={() => setStarred(!starred)}>
        <SvgIcon>
          <path
            fill={starred ? "#f59e0b" : "currentColor"}
            d="M12 2l3 6.6 7 .8-5.1 5 1.2 7.1-6.1-3.4-6.1 3.4 1.2-7.1L2 9.4l7-.8Z"
          />
        </SvgIcon>
      </IconButton>
    </Tooltip>
  );
}

export function TypographyScale() {
  return (
    <Stack spacing={1}>
      <Typography variant="h4" component="h2">
        Heading
      </Typography>
      <Typography variant="body1">Body text for longer reading.</Typography>
      <Typography variant="caption">Caption · 12 px</Typography>
    </Stack>
  );
}

export function DataTable() {
  const [descending, setDescending] = useState(false);
  const [page, setPage] = useState(0);
  const sizes = descending ? [64, 32, 16, 8] : [8, 16, 32, 64];
  return (
    <TableContainer>
      <Table aria-label="Storage plans">
        <TableHead>
          <TableRow>
            <TableCell>Plan</TableCell>
            <TableCell align="right" sortDirection={descending ? "desc" : "asc"}>
              <TableSortLabel
                active
                direction={descending ? "desc" : "asc"}
                onClick={() => setDescending(!descending)}
              >
                Storage
              </TableSortLabel>
            </TableCell>
          </TableRow>
        </TableHead>
        <TableBody>
          {sizes.slice(page * 2, page * 2 + 2).map((size) => (
            <TableRow hover>
              <TableCell>
                {size === 8
                  ? "Free"
                  : size === 16
                    ? "Basic"
                    : size === 32
                      ? "Plus"
                      : "Pro"}
              </TableCell>
              <TableCell align="right">{size} GB</TableCell>
            </TableRow>
          ))}
        </TableBody>
        <TableFooter>
          <TableRow>
            <TableCell colSpan={2}>
              <TablePagination
                component="div"
                count={4}
                rowsPerPage={2}
                page={page}
                onPageChange={(_, next) => setPage(next)}
              />
            </TableCell>
          </TableRow>
        </TableFooter>
      </Table>
    </TableContainer>
  );
}

export function TablePaginationControls() {
  const [page, setPage] = useState(0);
  return (
    <div className="cluster">
      <span>Page {page + 1} of 4</span>
      <TablePaginationActions
        page={page}
        rowsPerPage={5}
        count={20}
        onPageChange={(_, next) => setPage(next)}
      />
    </div>
  );
}
