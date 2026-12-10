import { signal } from "ziran";
import { invokeInstalledContract, listInstalledApps } from "ziran/app/installed";
import type { InstalledApi, InstalledInvocation } from "ziran/app/installed";
import { reply } from "ziran/rpc/reply";
import type { AccountScope } from "ziran/storage/accounts";
import { dateText, today } from "ziran/time/time";
import {
  decodeLinkRead,
  encodeLinkOpen,
  installedLinksContract,
  installedLinksEndpoints
} from "waozi-apps/habits/links";
import type { LinkTarget } from "waozi-apps/habits/links";
import { t } from "./locale";

const diary = "diary";
const refreshInterval = 2000;

export interface DiaryTabSession {
  frame: (time: number) => boolean;
  available: () => boolean;
  busy: () => boolean;
  failed: () => boolean;
  days: () => number[];
  open: (date: number) => void;
}

/** Keep only the day list in the host; the installed app owns every entry. */
export function createDiaryTab(
  selectedScope: () => AccountScope | undefined
): DiaryTabSession {
  const dates = signal<number[] | undefined>(undefined);
  const busy = signal(false),
    failed = signal(false);
  let scope: AccountScope | undefined;
  let app: InstalledApi | undefined, target: LinkTarget | undefined;
  let reading: InstalledInvocation | undefined,
    opening: InstalledInvocation | undefined;
  let nextRead = 0;

  function matchesScope(selected: AccountScope | undefined): boolean {
    const current = scope;
    return (
      selected !== undefined &&
      current !== undefined &&
      selected.owner === current.owner &&
      selected.node === current.node
    );
  }

  function select(): AccountScope | undefined {
    const selected = selectedScope();
    if (matchesScope(selected)) {
      return scope;
    }
    app = undefined;
    target = undefined;
    reading = undefined;
    opening = undefined;
    dates.value = undefined;
    busy.value = false;
    failed.value = false;
    nextRead = 0;
    scope =
      selected === undefined || !selected.owner || !selected.node
        ? undefined
        : { owner: selected.owner, node: selected.node };
    return scope;
  }

  function call(
    provider: InstalledApi,
    account: AccountScope,
    endpoint: string,
    request: string
  ) {
    return invokeInstalledContract(
      provider,
      installedLinksContract.name,
      installedLinksContract.version,
      JSON.stringify({ endpoint, request, scope: account }),
      endpoint === installedLinksEndpoints.openLink
    );
  }

  function open(date: number) {
    const account = select(),
      provider = app,
      link = target;
    if (
      account === undefined ||
      provider === undefined ||
      link === undefined ||
      opening !== undefined
    ) {
      return;
    }
    const request = encodeLinkOpen({
      app: diary,
      source: link.source,
      id: link.id,
      local_date: date
    });
    if (request === undefined) {
      failed.value = true;
      return;
    }
    failed.value = false;
    busy.value = true;
    opening = call(provider, account, installedLinksEndpoints.openLink, request);
  }

  function applyRead(text: string | undefined) {
    const data = decodeLinkRead(text).data;
    const link = data === undefined ? undefined : data.targets[0];
    if (data === undefined || link === undefined || link.view !== "open") {
      target = undefined;
      dates.value = undefined;
      return;
    }
    target = link;
    const previous = dates.value;
    let same = previous !== undefined;
    const next: number[] = [];
    for (let i = data.days.length - 1; i >= 0; i--) {
      const day = data.days[i];
      if (day.source === link.source && day.id === link.id) {
        if (previous === undefined || previous[next.length] !== day.local_date) {
          same = false;
        }
        next.push(day.local_date);
      }
    }
    if (!same || previous === undefined || previous.length !== next.length) {
      dates.value = next;
    }
  }

  function provider(): InstalledApi | undefined {
    const installations = listInstalledApps(
      installedLinksContract.name,
      installedLinksContract.version
    );
    if (installations !== undefined) {
      for (let i = 0; i < installations.length; i++) {
        if (installations[i].id === diary) {
          return installations[i];
        }
      }
    }
    return undefined;
  }

  function frame(time: number): boolean {
    const before = dates.value,
      wasBusy = busy.value,
      hadFailed = failed.value;
    const account = select();
    if (account !== undefined) {
      if (opening !== undefined) {
        const result = opening.poll();
        if (result.state !== "pending") {
          opening = undefined;
          busy.value = false;
          failed.value = reply(result.reply).status !== "ok";
        }
      }
      if (reading === undefined && time >= nextRead) {
        nextRead = time + refreshInterval;
        app = provider();
        if (app === undefined) {
          applyRead(undefined);
        } else {
          reading = call(app, account, installedLinksEndpoints.links, "{}");
        }
      }
      if (reading !== undefined) {
        const result = reading.poll();
        if (result.state !== "pending") {
          reading = undefined;
          applyRead(result.reply);
        }
      }
    }
    return (
      before !== dates.value || wasBusy !== busy.value || hadFailed !== failed.value
    );
  }

  const available = () => matchesScope(selectedScope()) && dates.value !== undefined;
  return {
    frame,
    available,
    busy: () => busy.value,
    failed: () => failed.value,
    days: () => {
      const current = dates.value;
      return current !== undefined && matchesScope(selectedScope()) ? current : [];
    },
    open
  };
}

export function App(props: { session: DiaryTabSession; locale: () => number }) {
  const session = props.session,
    locale = props.locale();
  return (
    <section onFrame={session.frame}>
      <p when={!session.available() || session.failed()} role="status">
        {t(locale, "links_unavailable")}
      </p>
      <div when={session.available()} aria-busy={session.busy()}>
        <button
          className="mui-button"
          disabled={session.busy()}
          onClick={() => session.open(today())}
        >
          {t(locale, "today_label")}
        </button>
        <ul>
          {session.days().map((date) => (
            <li key={String(date)}>
              <button
                className="mui-text"
                disabled={session.busy()}
                onClick={() => session.open(date)}
              >
                {dateText(date)}
              </button>
            </li>
          ))}
        </ul>
      </div>
    </section>
  );
}
