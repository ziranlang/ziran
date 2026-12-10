import { readData, signal } from "ziran";
import { languageCodes, languageDirections } from "ziran/i18n/languages";
import { systemTheme } from "ziran/mui/system";
import { dateText, today } from "ziran/time/time";
import { AccountSection, startStandaloneAccounts } from "waozi-apps/entity/profile";
import "ziran/mui/palette.css";
import "ziran/mui/foundation.css";
import "ziran/mui/typography.css";
import "ziran/mui/controls.css";
import "ziran/mui/selection.css";
import "ziran/mui/surfaces.css";
import "ziran/mui/navigation.css";
import "ziran/mui/layout.css";
import "ziran/mui/progress.css";
import "ziran/mui/accordion.css";
import "ziran/mui/platform.css";
import { t } from "./locale";
import { DiaryEditor } from "./editor";
import { startDiary } from "./standalone";

const diary = startDiary();
const language = signal(0),
  style = signal("visibility:hidden"),
  themeClass = signal("mui");
let frameUi: ((time: number) => boolean) | undefined;

function startUi() {
  const appearance = systemTheme();
  const frameAccounts = startStandaloneAccounts();
  language.value = readData("entity", "language", 0);
  style.value = appearance.style();
  themeClass.value = appearance.className();
  return (time: number) => {
    const themeChanged = appearance.frame(time);
    if (themeChanged) {
      style.value = appearance.style();
      themeClass.value = appearance.className();
    }
    const accountChanged = frameAccounts();
    return themeChanged || accountChanged;
  };
}

export function DiaryService(request: string): string {
  return diary.service(request);
}

export function DiaryServiceFrame(): boolean {
  return diary.serviceFrame();
}

function frame(time: number): boolean {
  const ui = frameUi;
  let uiChanged = true;
  if (ui === undefined) {
    frameUi = startUi();
  } else {
    uiChanged = ui(time);
  }
  const diaryChanged = diary.frame();
  return uiChanged || diaryChanged;
}

function Diary() {
  const locale = language.value;
  return (
    <main
      className={themeClass.value}
      style={style.value + ";padding:16px"}
      lang={languageCodes[locale]}
      dir={languageDirections[locale]}
      onFrame={frame}
    >
      <h1>{t(locale, "habit_link_diary")}</h1>
      <AccountSection locale={() => language.value} />
      <p
        role="status"
        when={
          diary.status.value === "failed" ||
          (diary.error.value !== "" && diary.error.value !== "ok")
        }
      >
        {t(locale, "links_unavailable")}
      </p>
      <div when={diary.status.value === "ok"}>
        <button
          id="diary-open-today"
          className="mui-button"
          onClick={() => diary.open(today())}
        >
          {t(locale, "today_label")}
        </button>
        <ul>
          {diary.dates.value.map((date) => (
            <li key={String(date)}>
              <button className="mui-text" onClick={() => diary.open(date)}>
                {dateText(date)}
              </button>
            </li>
          ))}
        </ul>
      </div>
      <DiaryEditor locale={() => language.value} />
    </main>
  );
}

export default (
  <window title="Diary" w={760} h={780}>
    <Diary />
  </window>
);
