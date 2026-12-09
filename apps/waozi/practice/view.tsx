import "../../../modules/mui";
import { focus, signal } from "ziran/ui";
import { systemTheme } from "../../../modules/mui/system";
import { clockText, dateText, localMinute } from "../../../modules/time/time";
import { durationText } from "../../../modules/time/duration";
import { filled } from "../../../modules/text/format";
import { AccountSection } from "../entity/account/section";
import { integer } from "../../../modules/text/ascii";
import type { LinkDay, LinkTarget, LinkView } from "../habits/links/service";
import { activeAccount, editSession, snapshot, syncStatus, writeStatus } from "./state";
import "./practice.css";

export const appearance = systemTheme();

const activityNames = [
  "Wim Hof breathing",
  "Meditation",
  "Sun salutation",
  "Patterns",
  "Tai chi",
  "Astral projection",
  "Workout"
];

interface RoundDraft {
  session: string;
  round: number;
  text: string;
}

const draft = signal<RoundDraft | undefined>(undefined);

function activityName(activity: number): string {
  return activity >= 0 && activity < activityNames.length
    ? activityNames[activity]
    : String(activity);
}

function roundSeconds(text: string): number {
  const value = integer(text);
  return text.length <= 3 && value > 0 ? value : NaN;
}

function targetFor(day: LinkDay): LinkTarget | undefined {
  const data = snapshot.value.data;
  if (data === undefined) {
    return undefined;
  }
  for (let i = 0; i < data.targets.length; i++) {
    if (data.targets[i].activity === day.activity) {
      return data.targets[i];
    }
  }
  return undefined;
}

function viewOf(target: LinkTarget): LinkView {
  return target.view === undefined ? "rounds" : target.view;
}

function summary(day: LinkDay): string {
  const target = targetFor(day);
  if (target === undefined) {
    return "";
  }
  const view = viewOf(target);
  if (view === "repetitions") {
    const repetitions =
      day.details.repetitions > 0
        ? day.details.repetitions
        : day.rounds.length > 0
          ? day.rounds[0]
          : 1;
    return filled("%d repetitions", repetitions);
  }
  if (view === "duration") {
    let seconds = day.details.duration_seconds;
    if (seconds <= 0) {
      for (let i = 0; i < day.rounds.length; i++) {
        seconds += day.rounds[i];
      }
    }
    return durationText(seconds);
  }
  return filled("%d rounds", day.rounds.length);
}

function details(day: LinkDay): string {
  return day.details.version === 1 && day.details.title !== "" ? day.details.title : "";
}

function groups(): { target: LinkTarget; days: LinkDay[] }[] {
  const data = snapshot.value.data;
  if (data === undefined) {
    return [];
  }
  const result: { target: LinkTarget; days: LinkDay[] }[] = [];
  for (let i = 0; i < data.targets.length; i++) {
    const target = data.targets[i],
      days: LinkDay[] = [];
    for (let j = 0; j < data.days.length; j++) {
      if (data.days[j].activity === target.activity) {
        days.push(data.days[j]);
      }
    }
    if (days.length > 0) {
      result.push({ target, days });
    }
  }
  return result;
}

function beginRound(day: LinkDay, round: number): void {
  draft.value = {
    session: day.id,
    round,
    text: String(day.rounds[round])
  };
  focus("practice-round-" + day.id + "-" + String(round));
}

function setDraftText(value: string): boolean {
  const editing = draft.value;
  if (editing === undefined || value.length > 3) {
    return true;
  }
  for (let i = 0; i < value.length; i++) {
    const digit = value.charCodeAt(i) - 48;
    if (digit < 0 || digit > 9) {
      return true;
    }
  }
  draft.value = { session: editing.session, round: editing.round, text: value };
  return true;
}

function apply(day: LinkDay, rounds: number[], deleted: boolean): void {
  const data = snapshot.value.data,
    target = targetFor(day);
  if (data === undefined || target === undefined) {
    return;
  }
  editSession({
    base: data.revision,
    id: target.id,
    session_id: day.id,
    rounds,
    deleted
  });
}

function saveRound(day: LinkDay): void {
  const editing = draft.value;
  if (editing === undefined || editing.session !== day.id) {
    return;
  }
  const seconds = roundSeconds(editing.text);
  if (seconds !== seconds) {
    return;
  }
  const rounds: number[] = [];
  for (let i = 0; i < day.rounds.length; i++) {
    rounds.push(i === editing.round ? seconds : day.rounds[i]);
  }
  apply(day, rounds, false);
  draft.value = undefined;
}

function deleteRound(day: LinkDay, round: number): void {
  const rounds: number[] = [];
  for (let i = 0; i < day.rounds.length; i++) {
    if (i !== round) {
      rounds.push(day.rounds[i]);
    }
  }
  apply(day, rounds, rounds.length === 0);
  draft.value = undefined;
}

function deleteSession(day: LinkDay): void {
  apply(day, [], true);
  draft.value = undefined;
}

function accountLine(): string {
  const account = activeAccount.value;
  return account === undefined ? "Practice is unavailable for guests." : account.node;
}

function statusText(): string {
  const status = writeStatus.value;
  if (status === "conflict") {
    return "The session changed elsewhere; review it and edit again.";
  }
  if (status === "unavailable") {
    return "Saving the session.";
  }
  if (status !== "ok") {
    return "Saving failed.";
  }
  if (syncStatus.value === "failed") {
    return "Sync failed; retrying.";
  }
  return "";
}

function editing(day: LinkDay, round: number): boolean {
  const editing = draft.value;
  return editing !== undefined && editing.session === day.id && editing.round === round;
}

function editingAny(): boolean {
  return draft.value !== undefined;
}

export function App(props: { frame: () => boolean; locale: () => number }) {
  return (
    <main
      className={appearance.className() + " practice"}
      style={appearance.style()}
      onFrame={(time) => {
        const themeChanged = appearance.frame(time);
        const dataChanged = props.frame();
        return themeChanged || dataChanged;
      }}
    >
      <h1>Practice</h1>
      <AccountSection locale={props.locale} />
      <p className="practice-account">{accountLine()}</p>
      <p className="practice-alert" role="alert" when={statusText() !== ""}>
        {statusText()}
      </p>
      <p
        className="practice-muted"
        when={
          snapshot.value.status !== "ok" ||
          snapshot.value.data === undefined ||
          snapshot.value.data.days.length === 0
        }
      >
        {snapshot.value.status === "failed"
          ? "Practice sessions are unavailable for the selected account."
          : "No synced practice sessions yet."}
      </p>
      {groups().map((group) => (
        <section className="practice-group" key={group.target.id}>
          <h2>{activityName(group.target.activity)}</h2>
          {group.days.map((day) => (
            <section
              className="practice-session"
              id={"practice-session-" + day.id}
              key={day.id}
            >
              <div className="practice-heading">
                <p>
                  {dateText(day.local_date) +
                    " " +
                    clockText(localMinute(day.started_at) - 1)}
                </p>
                <p className="practice-summary">{summary(day)}</p>
                <button
                  id={"practice-delete-session-" + day.id}
                  className="mui-text"
                  when={!editingAny()}
                  onClick={() => deleteSession(day)}
                >
                  Delete
                </button>
              </div>
              <p className="practice-details" when={details(day) !== ""}>
                {details(day)}
              </p>
              <div when={viewOf(group.target) === "rounds" && day.rounds.length > 0}>
                {day.rounds.map((seconds, index) => (
                  <div
                    className="practice-round"
                    id={"practice-round-" + day.id + "-" + String(index)}
                    key={String(index)}
                  >
                    <p>{filled("Round %d", index + 1)}</p>
                    <p className="practice-summary" when={!editing(day, index)}>
                      {filled("%d s", seconds)}
                    </p>
                    <div className="practice-actions" when={!editing(day, index)}>
                      <button
                        id={"practice-edit-round-" + day.id + "-" + String(index)}
                        className="mui-text"
                        when={!editingAny()}
                        onClick={() => beginRound(day, index)}
                      >
                        Edit
                      </button>
                      <button
                        id={"practice-delete-round-" + day.id + "-" + String(index)}
                        className="mui-text"
                        when={!editingAny()}
                        onClick={() => deleteRound(day, index)}
                      >
                        Delete
                      </button>
                    </div>
                    <div className="practice-editor" when={editing(day, index)}>
                      <input
                        className="field"
                        type="text"
                        inputMode="numeric"
                        maxLength={3}
                        aria-label={filled("Round %d", index + 1)}
                        value={draft.value === undefined ? "" : draft.value.text}
                        onInput={setDraftText}
                        onKeyDown={(event) => {
                          if (event.key === "Escape") {
                            draft.value = undefined;
                            return true;
                          }
                          if (event.key === "Enter") {
                            saveRound(day);
                            return true;
                          }
                          return false;
                        }}
                      />
                      <button
                        id={"practice-save-round-" + day.id + "-" + String(index)}
                        className="mui-filled"
                        disabled={
                          draft.value === undefined ||
                          roundSeconds(draft.value.text) !==
                            roundSeconds(draft.value.text)
                        }
                        onClick={() => saveRound(day)}
                      >
                        Save
                      </button>
                      <button
                        className="mui-text"
                        onClick={() => {
                          draft.value = undefined;
                        }}
                      >
                        Cancel
                      </button>
                    </div>
                  </div>
                ))}
              </div>
            </section>
          ))}
        </section>
      ))}
    </main>
  );
}
