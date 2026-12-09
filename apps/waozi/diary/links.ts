import type { PhotoDownload } from "./attachments";
import type { DiaryGalleryItem } from "./gallery";
import { startDiaryPhoto } from "./photo";
import { openDiaryDay } from "./view";
import { diaryId, diarySource } from "./account";
import type { DiaryWrite } from "./account";
import type { BoundSession } from "../../../modules/mesh/login";
import type { Status } from "../../../modules/rpc/reply";
import type { LinkOpen } from "../habits/data/records";
import type { LinkRead } from "../habits/links/contracts";
import type { LinkProvider } from "../habits/links/providers";

export interface DiaryLink {
  read: () => LinkRead;
  day: (date: number) => { status: Status; document: string };
  save: (date: number, base: string, text: string) => DiaryWrite;
  dayPhotos?: (date: number, text: string) => DiaryGalleryItem[];
  photoDownload?: (destination: string, preview: boolean) => PhotoDownload | undefined;
}

export function diaryLinkProvider(
  journal: DiaryLink,
  current: () => boolean,
  changed: () => void,
  request: () => void,
  session?: () => BoundSession | undefined
): LinkProvider {
  function open(link: LinkOpen): Status {
    if (!current()) {
      return "unavailable";
    }
    if (link.source !== diarySource || link.id !== diaryId) {
      return "invalid";
    }
    const saved = journal.day(link.local_date);
    if (saved.status !== "ok" && saved.status !== "missing") {
      return saved.status;
    }
    let base = saved.document;
    const download = journal.photoDownload;
    const list = journal.dayPhotos;
    const openPhoto =
      download === undefined || session === undefined
        ? undefined
        : (destination: string, preview: boolean, edge: number) => {
            const plan = current() ? download(destination, preview) : undefined;
            return plan === undefined || (edge > 0 && plan.size > 5 * 1024 * 1024)
              ? undefined
              : startDiaryPhoto(plan, session, current, edge);
          };
    function savedResult(status: Status | "pending"): Status | "pending" {
      if (status === "ok") {
        base = journal.day(link.local_date).document;
        changed();
        request();
      }
      return status;
    }
    const opened = openDiaryDay(
      link.local_date,
      saved.document,
      (text) => {
        if (!current()) {
          return "unavailable";
        }
        const result = journal.save(link.local_date, base, text);
        if (typeof result === "string") {
          return savedResult(result as Status);
        }
        const poll = result as () => Status | "pending";
        return () => savedResult(poll());
      },
      openPhoto,
      openPhoto === undefined || list === undefined
        ? undefined
        : (text) => (current() ? list(link.local_date, text) : [])
    );
    return opened ? "ok" : "failed";
  }

  return { id: "diary", source: diarySource, read: journal.read, open };
}
