import { markdownNext } from "../../../modules/text/markdown";
import type {
  MarkdownCursor,
  MarkdownLine,
  MarkdownSpan
} from "../../../modules/text/markdown";
import { diaryPhotoReferences } from "./records";
import type { DiaryPhotoReference } from "./records";

export type PreviewCursor = {
  source: MarkdownCursor | undefined;
  current: MarkdownLine | undefined;
  span: number;
  character: number;
};

export type PreviewLine = { line: MarkdownLine; photos: DiaryPhotoReference[] };

export type PreviewPage = {
  lines: PreviewLine[];
  next: PreviewCursor | undefined;
};

function nextPart(text: string, start: number, room: number): number {
  let end = Math.min(text.length, start + room);
  if (end < text.length) {
    const last = text.charCodeAt(end - 1);
    if (last >= 0xd800 && last <= 0xdbff) {
      end--;
    }
  }
  return end;
}

// Limit scene nodes and painted text independently of the draft size. Long
// lines continue with their original formatting on the next page.
export function diaryPreviewPage(
  text: string,
  showPhotos: boolean,
  start?: PreviewCursor
): PreviewPage {
  const lines: PreviewLine[] = [];
  let source = start === undefined ? undefined : start.source;
  let current = start === undefined ? undefined : start.current;
  let span = start === undefined ? 0 : start.span;
  let character = start === undefined ? 0 : start.character;
  let characters = 640;
  let runs = 96;
  let photosLeft = 8;
  while (lines.length < 20 && characters >= 2 && runs > 0 && photosLeft > 0) {
    const step =
      current === undefined
        ? markdownNext(text, source)
        : { line: current, next: source };
    const line = step.line;
    current = line;
    source = step.next;
    const continuation = span !== 0 || character !== 0;
    const spans: MarkdownSpan[] = [];
    const photos: DiaryPhotoReference[] = [];
    while (span < line.spans.length && characters >= 2 && runs > 0 && photosLeft > 0) {
      const part = line.spans[span];
      if (showPhotos && part.image === true) {
        const found = diaryPhotoReferences(part.text, []);
        if (found.length === 1) {
          photos.push(found[0]);
          span++;
          photosLeft--;
          continue;
        }
      }
      const end = nextPart(part.text, character, characters);
      spans.push({ text: part.text.slice(character, end), style: part.style });
      characters -= end - character;
      runs--;
      if (end < part.text.length) {
        character = end;
        break;
      }
      character = 0;
      span++;
    }
    lines.push({
      line: {
        text: "",
        kind: continuation && line.kind !== "code" ? "paragraph" : line.kind,
        level: line.level,
        marker: continuation ? "" : line.marker,
        spans
      },
      photos
    });
    if (span === line.spans.length) {
      if (source === undefined) {
        return { lines, next: undefined };
      }
      current = undefined;
      span = 0;
    }
  }
  return { lines, next: { source, current, span, character } };
}
