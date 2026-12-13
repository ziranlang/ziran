import { useState } from "../../modules/react";
import {
  Box,
  Button,
  Container,
  Grid,
  ImageList,
  ImageListItem,
  ImageListItemBar,
  Paper,
  Stack
} from "../../modules/mui/material";

export function ResponsiveGrid() {
  const [left, setLeft] = useState(4);
  return (
    <Container maxWidth="xs" disableGutters>
      <Grid container>
        <Grid size={left}>
          <Box className="tile">{left}</Box>
        </Grid>
        <Grid size={12 - left}>
          <Box className="tile">{12 - left}</Box>
        </Grid>
      </Grid>
      <Button onClick={() => setLeft(left === 4 ? 6 : 4)}>Change columns</Button>
    </Container>
  );
}

export function StackSpacing() {
  const [gap, setGap] = useState(2);
  return (
    <div className="center">
      <Stack direction="row" spacing={gap}>
        <Paper>A</Paper>
        <Paper>B</Paper>
        <Paper>C</Paper>
      </Stack>
      <Button onClick={() => setGap((gap + 1) % 4)}>Spacing · {gap * 8} px</Button>
    </div>
  );
}

export function ImageGallery() {
  return (
    <ImageList cols={3} gap={6}>
      <ImageListItem>
        <img src="/assets/mascot-proposals/01-capybara.png" alt="Capybara" />
        <ImageListItemBar title="Capybara" position="below" />
      </ImageListItem>
      <ImageListItem>
        <img src="/assets/mascot-proposals/04-tree-frog.png" alt="Tree frog" />
        <ImageListItemBar title="Frog" position="below" />
      </ImageListItem>
      <ImageListItem>
        <img src="/assets/mascot-proposals/06-dormouse.png" alt="Dormouse" />
        <ImageListItemBar title="Dormouse" position="below" />
      </ImageListItem>
    </ImageList>
  );
}
