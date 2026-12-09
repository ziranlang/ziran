import type { LinkEdit, LinkTarget, LinkView } from "../habits/data/records";
import type { LinkRead, LinkReceipt } from "../habits/links/contracts";
import type { LinkProvider } from "../habits/links/providers";
import { practiceSource } from "./account";

function presentation(target: LinkTarget): LinkTarget {
  const view: LinkView =
    target.activity === 2
      ? "repetitions"
      : target.activity === 0 || target.activity === 3
        ? "rounds"
        : "duration";
  return {
    source: target.source,
    id: target.id,
    activity: target.activity,
    mask: target.mask,
    name: target.name,
    name_key: target.name_key,
    icon: target.icon,
    view,
    editable: true
  };
}

/** The Practice provider answers link reads and round edits for one
    account-scoped replica. The owning app exposes it through its installed
    link service; the raw replica stays app-private. */
export function practiceLinkProvider(
  read: () => LinkRead,
  edit: (change: LinkEdit) => LinkReceipt
): LinkProvider {
  return {
    id: "practice",
    source: practiceSource,
    read: () => {
      const result = read();
      const data = result.data;
      if (result.status !== "ok" || data === undefined) {
        return result;
      }
      const targets: LinkTarget[] = [];
      for (let i = 0; i < data.targets.length; i++) {
        targets.push(presentation(data.targets[i]));
      }
      return {
        status: "ok",
        data: { revision: data.revision, targets, days: data.days }
      };
    },
    edit
  };
}
