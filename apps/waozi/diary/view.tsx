import { signal } from "ziran";
import { viewport } from "ziran/ui";
import { dateText } from "../../../modules/time/time";
import { Dialog, DialogActions, DialogBody } from "../../../modules/ui/dialog";
import { diaryEntryText } from "./records";
import "./view.css";

type SaveDay = (text: string) => string;
let saveDay: SaveDay | undefined;
const date = signal(0),
  text = signal(""),
  problem = signal("");

export function closeDiaryDay() {
  saveDay = undefined;
  date.value = 0;
  text.value = "";
  problem.value = "";
}

export function openDiaryDay(day: number, document: string, save: SaveDay): boolean {
  const value = document === "" ? "" : diaryEntryText(document, day);
  if (value === undefined) {
    return false;
  }
  saveDay = save;
  text.value = value;
  problem.value = "";
  date.value = day;
  return true;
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
          onInput={(value) => {
            text.value = value;
          }}
        />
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
