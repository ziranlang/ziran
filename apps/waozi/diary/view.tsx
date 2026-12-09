import { signal } from "ziran";
import { viewport } from "ziran/ui";
import { dateText } from "../../../modules/time/time";
import { Dialog, DialogActions, DialogBody } from "../../../modules/ui/dialog";
import { diaryDayEntry, diaryPhotoReferences } from "./records";
import type { DiaryPhotoReference } from "./records";
import type { DiaryPhoto } from "./photo";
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
  selection = signal("");

function closePhoto() {
  if (photo !== undefined) {
    photo.close();
    photo = undefined;
  }
  selection.value = "";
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
  saveDay = save;
  openPhoto = show;
  saved = entry.photos;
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
        if (items[i].destination === selection.value) {
          found = true;
          break;
        }
      }
      if (!found) {
        closePhoto();
      }
    }
    references.value = items;
  }
}

function selectPhoto(destination: string) {
  const selected = selection.value === destination;
  closePhoto();
  if (!selected && openPhoto !== undefined) {
    selection.value = destination;
    photo = openPhoto(destination);
  }
}

function DiaryPhotoRow(props: {
  reference: DiaryPhotoReference;
  unavailable: () => string;
}) {
  const item = props.reference;
  const selected = selection.value === item.destination;
  const label = item.name === "" ? item.destination : item.name;
  const status = selected && photo !== undefined ? photo.status() : "failed";
  const image = selected && photo !== undefined ? photo.source() : undefined;
  return (
    <div className="diary-attachment">
      <button
        className="mui-text"
        aria-expanded={selected}
        aria-busy={selected && (status === "fetching" || status === "decoding")}
        onClick={() => selectPhoto(item.destination)}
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
        <textarea
          id="diary-entry-text"
          className="diary-entry-text"
          aria-label={props.label()}
          value={text.value}
          onInput={edit}
        />
        {references.value.map((reference) => (
          <DiaryPhotoRow
            reference={reference}
            unavailable={props.unavailable ?? (() => props.error("unavailable"))}
          />
        ))}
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
