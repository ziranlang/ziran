import { signal } from "ziran";
import { focus, viewport } from "ziran/ui";
import { dateText } from "../../../modules/time/time";
import { Dialog, DialogActions, DialogBody } from "../../../modules/ui/dialog";
import { MarkdownLineView } from "../../../modules/ui/markdown";
import { diaryDayEntry, diaryPhotoReferences } from "./records";
import type { DiaryPhotoReference } from "./records";
import type { DiaryPhoto } from "./photo";
import { diaryPreviewPage } from "./preview";
import type { PreviewCursor, PreviewPage } from "./preview";
import "./view.css";

type SaveDay = (text: string) => string;
type OpenPhoto = (destination: string) => DiaryPhoto | undefined;
let saveDay: SaveDay | undefined;
let openPhoto: OpenPhoto | undefined;
let photo: DiaryPhoto | undefined;
let saved: DiaryPhotoReference[] = [];
const date = signal(0),
  text = signal(""),
  problem = signal("");
const references = signal<DiaryPhotoReference[]>([]),
  selection = signal(""),
  galleryPage = signal(0);
const preview = signal<PreviewPage | undefined>(undefined);
let previousPages: (PreviewCursor | undefined)[] = [];
let pageIndex = 0;
let pageStart: PreviewCursor | undefined;
let selectionDestination = "";
const gallerySize = 12;

function closePhoto() {
  if (photo !== undefined) {
    photo.close();
    photo = undefined;
  }
  selection.value = "";
  selectionDestination = "";
}

export function diaryPhotoFrame(): boolean {
  return photo === undefined ? false : photo.frame();
}

export function closeDiaryDay() {
  closePhoto();
  saveDay = undefined;
  openPhoto = undefined;
  saved = [];
  references.value = [];
  galleryPage.value = 0;
  preview.value = undefined;
  pageStart = undefined;
  previousPages = [];
  pageIndex = 0;
  date.value = 0;
  text.value = "";
  problem.value = "";
}

export function openDiaryDay(
  day: number,
  document: string,
  save: SaveDay,
  show?: OpenPhoto
): boolean {
  const entry =
    document === "" ? { text: "", photos: [] } : diaryDayEntry(document, day);
  if (entry === undefined) {
    return false;
  }
  closePhoto();
  preview.value = undefined;
  previousPages = [];
  pageIndex = 0;
  pageStart = undefined;
  saveDay = save;
  openPhoto = show;
  saved = entry.photos;
  galleryPage.value = 0;
  text.value = entry.text;
  references.value = show === undefined ? [] : diaryPhotoReferences(entry.text, saved);
  problem.value = "";
  date.value = day;
  return true;
}

function edit(value: string) {
  text.value = value;
  if (openPhoto !== undefined) {
    const items = diaryPhotoReferences(value, saved);
    if (selection.value !== "") {
      let found = false;
      for (let i = 0; i < items.length; i++) {
        if (items[i].destination === selectionDestination) {
          found = true;
          break;
        }
      }
      if (!found) {
        closePhoto();
      }
    }
    references.value = items;
    galleryPage.value = Math.min(galleryPage.value, lastGalleryPage(items.length));
  }
}

function selectPhoto(id: string, destination: string) {
  const selected = selection.value === id;
  closePhoto();
  if (!selected && openPhoto !== undefined) {
    selection.value = id;
    selectionDestination = destination;
    photo = openPhoto(destination);
  }
}

function togglePreview() {
  closePhoto();
  if (preview.value === undefined) {
    preview.value = diaryPreviewPage(text.value, openPhoto !== undefined);
    focus("diary-preview-toggle");
  } else {
    preview.value = undefined;
    previousPages = [];
    pageIndex = 0;
    pageStart = undefined;
    focus("diary-entry-text");
  }
}

function changePreviewPage(forward: boolean) {
  const current = preview.value;
  if (current === undefined) {
    return;
  }
  if (forward) {
    if (current.next === undefined) {
      return;
    }
    previousPages[pageIndex] = pageStart;
    pageIndex++;
    pageStart = current.next;
  } else {
    if (pageIndex === 0) {
      return;
    }
    pageIndex--;
    pageStart = previousPages[pageIndex];
    previousPages[pageIndex] = undefined;
  }
  closePhoto();
  preview.value = diaryPreviewPage(text.value, openPhoto !== undefined, pageStart);
  focus("diary-preview-toggle");
}

function lastGalleryPage(count: number): number {
  return Math.max(0, Math.ceil(count / gallerySize) - 1);
}

function changeGalleryPage(offset: number) {
  closePhoto();
  galleryPage.value = Math.max(
    0,
    Math.min(galleryPage.value + offset, lastGalleryPage(references.value.length))
  );
}

function galleryItems(): DiaryPhotoReference[] {
  const items = references.value;
  const start = galleryPage.value * gallerySize;
  const page: DiaryPhotoReference[] = [];
  for (let i = start; i < Math.min(start + gallerySize, items.length); i++) {
    page.push(items[i]);
  }
  return page;
}

function DiaryPreview(props: {
  page: PreviewPage;
  back: () => string;
  next: () => string;
  unavailable: () => string;
}) {
  return (
    <div id="diary-entry-preview" className="diary-entry-preview">
      {props.page.lines.map((row, i) => (
        <div>
          <MarkdownLineView line={row.line} />
          {row.photos.map((reference, j) => (
            <DiaryPhotoRow
              id={"preview-photo-" + i + "-" + j}
              reference={reference}
              unavailable={props.unavailable}
            />
          ))}
        </div>
      ))}
      <div
        className="diary-preview-pages"
        when={pageIndex > 0 || props.page.next !== undefined}
      >
        <button
          id="diary-preview-back"
          className="mui-text"
          disabled={pageIndex === 0}
          onClick={() => changePreviewPage(false)}
        >
          {props.back()}
        </button>
        <button
          id="diary-preview-next"
          className="mui-text"
          disabled={props.page.next === undefined}
          onClick={() => changePreviewPage(true)}
        >
          {props.next()}
        </button>
      </div>
    </div>
  );
}

function DiaryPhotoRow(props: {
  id: string;
  reference: DiaryPhotoReference;
  unavailable: () => string;
}) {
  const item = props.reference;
  const selected = selection.value === props.id;
  const label = item.name === "" ? item.destination : item.name;
  const status = selected && photo !== undefined ? photo.status() : "failed";
  const image = selected && photo !== undefined ? photo.source() : undefined;
  return (
    <div className="diary-attachment">
      <button
        className="mui-text"
        aria-expanded={selected}
        aria-busy={selected && (status === "fetching" || status === "decoding")}
        onClick={() => selectPhoto(props.id, item.destination)}
      >
        {label}
      </button>
      {image === undefined ? undefined : (
        <img className="diary-attachment-image" src={image} alt={label} />
      )}
      <p when={selected && status === "failed"} role="alert">
        {props.unavailable()}
      </p>
    </div>
  );
}

function submit() {
  if (saveDay === undefined) {
    return;
  }
  const result = saveDay(text.value);
  if (result === "ok") {
    closeDiaryDay();
  } else {
    problem.value = result;
  }
}

export function DiaryDayDialog(props: {
  label: () => string;
  save: () => string;
  cancel: () => string;
  preview: () => string;
  keepEditing: () => string;
  back: () => string;
  next: () => string;
  error: (status: string) => string;
  unavailable?: () => string;
}) {
  return (
    <Dialog
      id="diary-day"
      open={() => date.value !== 0}
      label={props.label}
      width={() => Math.min(640, Math.max(0, viewport().width - 32))}
      onCancel={closeDiaryDay}
      scrollable
    >
      <DialogBody>
        <h2>
          {props.label()} {dateText(date.value)}
        </h2>
        {preview.value === undefined ? (
          <textarea
            id="diary-entry-text"
            className="diary-entry-text"
            aria-label={props.label()}
            value={text.value}
            onInput={edit}
          />
        ) : (
          <DiaryPreview
            page={preview.value}
            back={props.back}
            next={props.next}
            unavailable={props.unavailable ?? (() => props.error("unavailable"))}
          />
        )}
        <button id="diary-preview-toggle" className="mui-text" onClick={togglePreview}>
          {preview.value === undefined ? props.preview() : props.keepEditing()}
        </button>
        {preview.value === undefined ? (
          <div when={references.value.length > 0}>
            {galleryItems().map((reference) => (
              <DiaryPhotoRow
                id={reference.destination}
                reference={reference}
                unavailable={props.unavailable ?? (() => props.error("unavailable"))}
              />
            ))}
            <div
              className="diary-preview-pages"
              when={references.value.length > gallerySize}
            >
              <button
                className="mui-text"
                disabled={galleryPage.value === 0}
                onClick={() => changeGalleryPage(-1)}
              >
                {props.back()}
              </button>
              <button
                className="mui-text"
                disabled={
                  galleryPage.value === lastGalleryPage(references.value.length)
                }
                onClick={() => changeGalleryPage(1)}
              >
                {props.next()}
              </button>
            </div>
          </div>
        ) : undefined}
        <p when={problem.value !== ""} role="alert">
          {props.error(problem.value)}
        </p>
      </DialogBody>
      <DialogActions>
        <button className="mui-text" onClick={closeDiaryDay}>
          {props.cancel()}
        </button>
        <button id="diary-save" className="mui-filled" onClick={submit}>
          {props.save()}
        </button>
      </DialogActions>
    </Dialog>
  );
}
