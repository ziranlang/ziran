import { signal } from "ziran";
import { focus, viewport } from "ziran/ui";
import { dateText } from "../../../modules/time/time";
import { Dialog, DialogActions, DialogBody } from "../../../modules/ui/dialog";
import { MarkdownLineView } from "../../../modules/ui/markdown";
import { diaryEmbedInsertion } from "./gallery";
import type { DiaryGalleryItem } from "./gallery";
import { diaryDayEntry, diaryPhotoReferences } from "./records";
import type { DiaryPhotoReference } from "./records";
import type { DiaryPhoto } from "./photo";
import { diaryPreviewPage } from "./preview";
import type { PreviewCursor, PreviewPage } from "./preview";
import "./view.css";

type SaveResult = string | (() => string);
type SaveDay = (text: string) => SaveResult;
type OpenPhoto = (
  destination: string,
  preview: boolean,
  edge: number
) => DiaryPhoto | undefined;
type ListDayPhotos = (text: string) => DiaryGalleryItem[];
let saveDay: SaveDay | undefined;
let openPhoto: OpenPhoto | undefined;
let listDayPhotos: ListDayPhotos | undefined;
let pendingSave: (() => string) | undefined;
let pendingText = "";
let savedText = "";
let closeAfterSave = false;
let dayOpened = false;
let photo: DiaryPhoto | undefined;
let saved: DiaryPhotoReference[] = [];
const date = signal(0),
  text = signal(""),
  problem = signal(""),
  saving = signal(false);
const references = signal<DiaryPhotoReference[]>([]),
  selection = signal(""),
  galleryPage = signal(0);
const preview = signal<PreviewPage | undefined>(undefined);
const dayGallery = signal<DiaryGalleryItem[] | undefined>(undefined);
let previousPages: (PreviewCursor | undefined)[] = [];
let pageIndex = 0;
let pageStart: PreviewCursor | undefined;
let selectionDestination = "";
let caret = 0;
const gallerySize = 6;
const thumbnailEdge = 240;
let galleryThumbs: (DiaryPhoto | undefined)[] = [];
let nextThumb = 0;

function closePhoto() {
  if (photo !== undefined) {
    photo.close();
    photo = undefined;
  }
  selection.value = "";
  selectionDestination = "";
}

function closeThumbnails() {
  for (let i = 0; i < galleryThumbs.length; i++) {
    const thumb = galleryThumbs[i];
    if (thumb !== undefined) {
      thumb.close();
    }
  }
  galleryThumbs = [];
  nextThumb = 0;
}

function frameThumbnails(): boolean {
  const gallery = dayGallery.value;
  if (gallery === undefined || openPhoto === undefined) {
    return false;
  }
  let changed = false;
  let inProgress = 0;
  for (let i = 0; i < galleryThumbs.length; i++) {
    const thumb = galleryThumbs[i];
    if (thumb !== undefined) {
      changed = thumb.frame() || changed;
      const state = thumb.status();
      if (state === "fetching" || state === "decoding") {
        inProgress++;
      }
    }
  }
  const start = galleryPage.value * gallerySize;
  while (
    inProgress < 2 &&
    nextThumb < gallerySize &&
    start + nextThumb < gallery.length
  ) {
    const item = gallery[start + nextThumb];
    const thumb =
      item.hash === "" ? undefined : openPhoto(item.destination, true, thumbnailEdge);
    galleryThumbs[nextThumb++] = thumb;
    if (thumb !== undefined) {
      inProgress++;
      changed = true;
    }
  }
  return changed;
}

export function diaryPhotoFrame(): boolean {
  const opened = dayOpened;
  dayOpened = false;
  const galleryChanged = frameThumbnails();
  const photoChanged = (photo !== undefined && photo.frame()) || galleryChanged;
  if (pendingSave === undefined) {
    return opened || photoChanged;
  }
  const result = pendingSave();
  if (result === "pending") {
    return opened || photoChanged;
  }
  const completed = pendingText;
  const close = closeAfterSave && text.value === completed;
  pendingSave = undefined;
  pendingText = "";
  saving.value = false;
  closeAfterSave = false;
  applySaveResult(result, close, completed);
  return true;
}

export function closeDiaryDay() {
  dayOpened = false;
  closePhoto();
  closeThumbnails();
  saveDay = undefined;
  openPhoto = undefined;
  listDayPhotos = undefined;
  pendingSave = undefined;
  pendingText = "";
  saving.value = false;
  closeAfterSave = false;
  saved = [];
  savedText = "";
  references.value = [];
  galleryPage.value = 0;
  dayGallery.value = undefined;
  preview.value = undefined;
  pageStart = undefined;
  previousPages = [];
  pageIndex = 0;
  date.value = 0;
  caret = 0;
  text.value = "";
  problem.value = "";
}

export function openDiaryDay(
  day: number,
  document: string,
  save: SaveDay,
  show?: OpenPhoto,
  list?: ListDayPhotos
): boolean {
  if (day === date.value) {
    return day !== 0;
  }
  if (saving.value || (date.value !== 0 && text.value !== savedText)) {
    return false;
  }
  const entry =
    document === "" ? { text: "", photos: [] } : diaryDayEntry(document, day);
  if (entry === undefined) {
    return false;
  }
  closePhoto();
  closeThumbnails();
  preview.value = undefined;
  previousPages = [];
  pageIndex = 0;
  pageStart = undefined;
  saveDay = save;
  openPhoto = show;
  listDayPhotos = list;
  saved = entry.photos;
  galleryPage.value = 0;
  dayGallery.value = undefined;
  savedText = entry.text;
  text.value = entry.text;
  caret = entry.text.length;
  references.value = show === undefined ? [] : diaryPhotoReferences(entry.text, saved);
  problem.value = "";
  date.value = day;
  dayOpened = true;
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
    photo = openPhoto(destination, dayGallery.value !== undefined, 0);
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
    focus("diary-entry-text", caret);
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

function changeGalleryPage(offset: number, count: number) {
  closePhoto();
  closeThumbnails();
  galleryPage.value = Math.max(
    0,
    Math.min(galleryPage.value + offset, lastGalleryPage(count))
  );
}

function toggleGallery() {
  closePhoto();
  closeThumbnails();
  galleryPage.value = 0;
  if (dayGallery.value !== undefined) {
    dayGallery.value = undefined;
    focus("diary-entry-text", caret);
  } else if (listDayPhotos !== undefined) {
    dayGallery.value = listDayPhotos(text.value);
    focus("diary-gallery-toggle");
  }
}

function insertPhoto(item: DiaryGalleryItem) {
  if (
    saving.value ||
    dayGallery.value === undefined ||
    listDayPhotos === undefined ||
    item.hash === ""
  ) {
    return;
  }
  const source = text.value;
  const current = listDayPhotos(source);
  let available = false;
  for (let i = 0; i < current.length; i++) {
    const photo = current[i];
    if (photo.destination === item.destination && photo.hash === item.hash) {
      available = true;
      break;
    }
  }
  if (!available) {
    closePhoto();
    closeThumbnails();
    dayGallery.value = current;
    galleryPage.value = Math.min(galleryPage.value, lastGalleryPage(current.length));
    problem.value = "unavailable";
    return;
  }
  const change = diaryEmbedInsertion(source, caret, item.destination, item.name);
  if (change !== undefined) {
    edit(source.slice(0, change.start) + change.replacement + source.slice(change.end));
    caret = change.cursor;
    toggleGallery();
    persist(false);
  }
}

function DiaryGalleryPages(props: {
  count: number;
  back: () => string;
  next: () => string;
}) {
  return (
    <div className="diary-preview-pages" when={props.count > gallerySize}>
      <button
        className="mui-text"
        disabled={galleryPage.value === 0}
        onClick={() => changeGalleryPage(-1, props.count)}
      >
        {props.back()}
      </button>
      <button
        className="mui-text"
        disabled={galleryPage.value === lastGalleryPage(props.count)}
        onClick={() => changeGalleryPage(1, props.count)}
      >
        {props.next()}
      </button>
    </div>
  );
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
  insert?: () => void;
  insertLabel?: () => string;
  thumbnail?: DiaryPhoto;
}) {
  const item = props.reference;
  const selected = selection.value === props.id;
  const label = item.name === "" ? item.destination : item.name;
  const status = selected && photo !== undefined ? photo.status() : "failed";
  const image = selected && photo !== undefined ? photo.source() : undefined;
  const thumb = props.thumbnail === undefined ? undefined : props.thumbnail.source();
  return (
    <div className="diary-attachment">
      <div className="diary-attachment-actions">
        {thumb === undefined ? undefined : (
          <img className="diary-gallery-thumbnail" src={thumb} alt="" />
        )}
        <button
          className="mui-text"
          aria-expanded={selected}
          aria-busy={selected && (status === "fetching" || status === "decoding")}
          onClick={() => selectPhoto(props.id, item.destination)}
        >
          {label}
        </button>
        {props.insertLabel === undefined ? undefined : (
          <button
            className="mui-text"
            aria-label={props.insertLabel() + " — " + label}
            disabled={props.insert === undefined}
            onClick={() => {
              if (props.insert !== undefined) {
                props.insert();
              }
            }}
          >
            {props.insertLabel()}
          </button>
        )}
      </div>
      {image === undefined ? undefined : (
        <img className="diary-attachment-image" src={image} alt={label} />
      )}
      <p when={selected && status === "failed"} role="alert">
        {props.unavailable()}
      </p>
    </div>
  );
}

function applySaveResult(result: string, close: boolean, completed: string) {
  if (result === "ok") {
    savedText = completed;
  }
  if (result === "ok" && close) {
    closeDiaryDay();
  } else {
    problem.value = result === "ok" ? "" : result;
  }
}

function persist(close: boolean) {
  if (saveDay === undefined || pendingSave !== undefined) {
    return;
  }
  const source = text.value;
  const result = saveDay(source);
  if (typeof result === "string") {
    applySaveResult(result, close, source);
  } else {
    pendingSave = result;
    pendingText = source;
    closeAfterSave = close;
    saving.value = true;
    problem.value = "";
  }
}

function cancel() {
  if (!saving.value) {
    closeDiaryDay();
  }
}

function dayGalleryRows(gallery: DiaryGalleryItem[]): DiaryGalleryItem[] {
  const start = galleryPage.value * gallerySize;
  const rows: DiaryGalleryItem[] = [];
  for (let i = start; i < Math.min(start + gallerySize, gallery.length); i++) {
    rows.push(gallery[i]);
  }
  return rows;
}

function sourcePhotoRows(): DiaryPhotoReference[] {
  const start = galleryPage.value * gallerySize;
  const photos = references.value;
  const rows: DiaryPhotoReference[] = [];
  for (let i = start; i < Math.min(start + gallerySize, photos.length); i++) {
    rows.push(photos[i]);
  }
  return rows;
}

export function DiaryDayDialog(props: {
  label: () => string;
  save: () => string;
  cancel: () => string;
  preview: () => string;
  gallery?: () => string;
  insertPhoto?: () => string;
  emptyGallery?: () => string;
  keepEditing: () => string;
  back: () => string;
  next: () => string;
  error: (status: string) => string;
  unavailable?: () => string;
}) {
  const unavailable = () =>
    props.unavailable === undefined ? props.error("unavailable") : props.unavailable();
  return (
    <Dialog
      id="diary-day"
      open={() => date.value !== 0}
      label={props.label}
      width={() => Math.min(640, Math.max(0, viewport().width - 32))}
      onCancel={cancel}
      scrollable
    >
      <DialogBody>
        <h2>
          {props.label()} {dateText(date.value)}
        </h2>
        <div className="diary-attachment-actions">
          <button
            id="diary-preview-toggle"
            className="mui-text"
            when={dayGallery.value === undefined}
            onClick={togglePreview}
          >
            {preview.value === undefined ? props.preview() : props.keepEditing()}
          </button>
          <button
            id="diary-gallery-toggle"
            className="mui-text"
            when={
              preview.value === undefined &&
              listDayPhotos !== undefined &&
              props.gallery !== undefined
            }
            aria-expanded={dayGallery.value !== undefined}
            onClick={toggleGallery}
          >
            {dayGallery.value !== undefined
              ? props.keepEditing()
              : props.gallery === undefined
                ? ""
                : props.gallery()}
          </button>
        </div>
        {dayGallery.value !== undefined ? (
          <div id="diary-day-gallery">
            <p when={dayGallery.value.length === 0}>
              {props.emptyGallery === undefined ? "" : props.emptyGallery()}
            </p>
            {dayGalleryRows(dayGallery.value).map((item, i) => (
              <DiaryPhotoRow
                id={item.destination}
                reference={item}
                unavailable={unavailable}
                thumbnail={galleryThumbs[i]}
                insert={item.hash === "" ? undefined : () => insertPhoto(item)}
                insertLabel={props.insertPhoto}
              />
            ))}
            <DiaryGalleryPages
              count={dayGallery.value.length}
              back={props.back}
              next={props.next}
            />
          </div>
        ) : preview.value === undefined ? (
          <textarea
            id="diary-entry-text"
            className="diary-entry-text"
            aria-label={props.label()}
            value={text.value}
            onInput={edit}
            onSelectionChange={(event) => {
              caret = event.caret;
            }}
          />
        ) : (
          <DiaryPreview
            page={preview.value}
            back={props.back}
            next={props.next}
            unavailable={unavailable}
          />
        )}
        {preview.value === undefined && dayGallery.value === undefined ? (
          <div when={references.value.length > 0}>
            {sourcePhotoRows().map((reference) => (
              <DiaryPhotoRow
                id={reference.destination}
                reference={reference}
                unavailable={unavailable}
              />
            ))}
            <DiaryGalleryPages
              count={references.value.length}
              back={props.back}
              next={props.next}
            />
          </div>
        ) : undefined}
        <p when={problem.value !== ""} role="alert">
          {problem.value === "unavailable" ? unavailable() : props.error(problem.value)}
        </p>
      </DialogBody>
      <DialogActions>
        <button className="mui-text" disabled={saving.value} onClick={cancel}>
          {props.cancel()}
        </button>
        <button
          id="diary-save"
          className="mui-filled"
          disabled={saving.value}
          aria-busy={saving.value}
          onClick={() => persist(true)}
        >
          {props.save()}
        </button>
      </DialogActions>
    </Dialog>
  );
}
