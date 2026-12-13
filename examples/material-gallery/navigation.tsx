import { useState } from "../../modules/react";
import {
  BottomNavigation,
  BottomNavigationAction,
  Breadcrumbs,
  Button,
  ClickAwayListener,
  Drawer,
  Icon,
  Link,
  Menu,
  MenuItem,
  MenuList,
  MobileStepper,
  Pagination,
  PaginationItem,
  SpeedDial,
  SpeedDialAction,
  SpeedDialIcon,
  Stack,
  Step,
  StepButton,
  StepConnector,
  StepContent,
  StepIcon,
  StepLabel,
  Stepper,
  SwipeableDrawer,
  Tab,
  Tabs,
  TabScrollButton
} from "../../modules/mui/material";

export function NavigationTabs() {
  const [tab, setTab] = useState(0);
  return (
    <div className="cluster tabs">
      <TabScrollButton
        direction="left"
        disabled={tab === 0}
        onClick={() => setTab(tab - 1)}
      />
      <Tabs value={tab} onChange={(_, value) => setTab(value)}>
        <Tab label="One" />
        <Tab label="Two" />
        <Tab label="Three" />
      </Tabs>
      <TabScrollButton
        direction="right"
        disabled={tab === 2}
        onClick={() => setTab(tab + 1)}
      />
      <output>{["First panel", "Second panel", "Third panel"][tab]}</output>
    </div>
  );
}

export function BottomNavigationBar() {
  const [tab, setTab] = useState(1);
  return (
    <BottomNavigation value={tab} onChange={(_, value) => setTab(value)}>
      <BottomNavigationAction label="Recent" icon={<Icon>◷</Icon>} />
      <BottomNavigationAction label="Favorites" icon={<Icon>♥</Icon>} />
      <BottomNavigationAction label="Nearby" icon={<Icon>◎</Icon>} />
    </BottomNavigation>
  );
}

export function BreadcrumbLinks() {
  const [level, setLevel] = useState(2);
  return (
    <Breadcrumbs separator="›">
      <Link component="button" onClick={() => setLevel(0)}>
        Home
      </Link>
      {level > 0 ? (
        <Link component="button" onClick={() => setLevel(1)}>
          Library
        </Link>
      ) : null}
      {level === 2 ? (
        <span>Albums</span>
      ) : (
        <Link component="button" onClick={() => setLevel(2)}>
          All albums
        </Link>
      )}
    </Breadcrumbs>
  );
}

export function PaginationPages() {
  const [page, setPage] = useState(2);
  return (
    <Stack spacing={1}>
      <Pagination count={5} page={page} onChange={(_, next) => setPage(next)} />
      <div className="cluster">
        Current page <PaginationItem page={page} selected disabled />
      </div>
    </Stack>
  );
}

export function TemporaryDrawers() {
  const [side, setSide] = useState("");
  return (
    <div className="cluster">
      <Button variant="outlined" onClick={() => setSide("left")}>
        Drawer
      </Button>
      <Drawer open={side === "left"} onClose={() => setSide("")}>
        <div className="panel">
          <strong>Folders</strong>
          <p>Inbox</p>
          <p>Archive</p>
          <Button onClick={() => setSide("")}>Close</Button>
        </div>
      </Drawer>
      <Button variant="outlined" onClick={() => setSide("right")}>
        Swipeable
      </Button>
      <SwipeableDrawer
        anchor="right"
        open={side === "right"}
        onOpen={() => setSide("right")}
        onClose={() => setSide("")}
      >
        <div className="panel">
          <strong>Swipe right to close</strong>
          <Button onClick={() => setSide("")}>Close</Button>
        </div>
      </SwipeableDrawer>
    </div>
  );
}

export function DropdownMenu() {
  const [open, setOpen] = useState(false);
  const [order, setOrder] = useState("Newest first");
  return (
    <ClickAwayListener onClickAway={() => setOpen(false)}>
      <div>
        <Button variant="outlined" onClick={() => setOpen(!open)}>
          {order} ▾
        </Button>
        <Menu open={open}>
          <MenuItem
            onClick={() => {
              setOrder("Newest first");
              setOpen(false);
            }}
          >
            Newest first
          </MenuItem>
          <MenuItem
            onClick={() => {
              setOrder("Oldest first");
              setOpen(false);
            }}
          >
            Oldest first
          </MenuItem>
        </Menu>
      </div>
    </ClickAwayListener>
  );
}

export function MenuListActions() {
  const [action, setAction] = useState("Choose an action");
  return (
    <div className="cluster">
      <MenuList>
        <MenuItem onClick={() => setAction("Cut selected")}>Cut</MenuItem>
        <MenuItem onClick={() => setAction("Copy selected")}>Copy</MenuItem>
        <MenuItem disabled>Paste</MenuItem>
      </MenuList>
      <span>{action}</span>
    </div>
  );
}

export function SpeedDialActions() {
  const [action, setAction] = useState("Quick actions");
  return (
    <div className="cluster">
      <SpeedDial direction="right" ariaLabel="Actions" icon={<SpeedDialIcon />}>
        <SpeedDialAction
          title="Favorite"
          icon={<Icon>♥</Icon>}
          onClick={() => setAction("Favorited")}
        />
        <SpeedDialAction
          title="Share"
          icon={<Icon>↗</Icon>}
          onClick={() => setAction("Share selected")}
        />
      </SpeedDial>
      <output>{action}</output>
    </div>
  );
}

export function CheckoutStepper() {
  const [step, setStep] = useState(0);
  return (
    <Stepper
      activeStep={step}
      orientation="vertical"
      nonLinear
      connector={<StepConnector />}
    >
      <Step completed={step > 0}>
        <StepButton onClick={() => setStep(0)}>Delivery</StepButton>
        <StepContent>Choose a delivery date.</StepContent>
      </Step>
      <Step completed={step > 1}>
        <StepButton onClick={() => setStep(1)}>Payment</StepButton>
        <StepContent>Choose a payment method.</StepContent>
      </Step>
      <Step>
        <StepButton onClick={() => setStep(2)}>
          <StepLabel>Review</StepLabel>
        </StepButton>
        <StepContent>Review your order.</StepContent>
      </Step>
    </Stepper>
  );
}

export function MobileSteps() {
  const [step, setStep] = useState(0);
  return (
    <Stack spacing={2}>
      <div className="cluster">
        <StepIcon active icon={step + 1} />
        {["Welcome", "Customize", "Ready"][step]}
      </div>
      <MobileStepper
        position="static"
        steps={3}
        activeStep={step}
        variant="dots"
        backButton={
          <Button disabled={step === 0} onClick={() => setStep(step - 1)}>
            Back
          </Button>
        }
        nextButton={
          <Button onClick={() => setStep((step + 1) % 3)}>
            {step === 2 ? "Reset" : "Next"}
          </Button>
        }
      />
    </Stack>
  );
}
