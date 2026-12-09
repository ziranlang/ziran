import { signal } from "ziran";
import { generate, publicKey, sign, verify } from "../../../modules/mldsa44/keys";
import { readRecovery } from "../../../modules/mesh/recovery";
import type { AccountKeys } from "../../../modules/mesh/keys";
import { documents } from "../../../modules/storage/documents";
import type { AccountScope } from "../../../modules/storage/accounts";
import { profileStore } from "../entity/profile/store";
import { accountSync } from "../../../modules/mesh/inbe-sync";
import type { AccountSync } from "../../../modules/mesh/inbe-sync";
import { createLinkService } from "../habits/links/service";
import type { LinkRead, LinkServiceSession } from "../habits/links/service";
import { acceptsDiary, diaryAccount, diaryId, diarySource } from "./account";
import { diaryLinkProvider } from "./links";
import { closeDiaryDay, diaryPhotoFrame } from "./view";

interface SelectedDiary extends LinkServiceSession {
  accountDocument: string;
  servicePending: () => boolean;
  sync: AccountSync;
  release: () => void;
}

export function startDiary() {
  const identity = documents("entity"),
    storage = documents("diary");
  const keyProvider = { generate, publicKey, sign, verify };
  const status = signal("pending"),
    dates = signal<number[]>([]),
    error = signal("");
  let active: SelectedDiary | undefined;
  let checkedDocument: string | undefined, checkedKeys: AccountKeys | undefined;
  let revision = "";

  // Entity writes account.key atomically. Validate the exact selected bytes
  // once per selection and reread the current preferred node from its profile.

  function selectAccount(text: string): AccountKeys | undefined {
    if (text !== checkedDocument) {
      const result = readRecovery(text, keyProvider);
      checkedDocument = text;
      checkedKeys = result.ok ? result.recovery.keys : undefined;
    }
    return checkedKeys;
  }

  function select() {
    if (!identity.ready() || !storage.ready()) {
      checkedDocument = undefined;
      checkedKeys = undefined;
      clear(identity.failed() || storage.failed() ? "failed" : "pending");
      return;
    }
    const selection = identity.read("account.key");
    if (!selection.ok || selection.missing) {
      checkedDocument = undefined;
      checkedKeys = undefined;
      clear(selection.ok ? "guest" : "failed");
      return;
    }
    const keys = selectAccount(selection.text);
    if (keys === undefined) {
      clear("failed");
      return;
    }
    const owner = keys.accountId;
    const profile = profileStore(identity, owner).read();
    const node = profile.ok ? profile.value.nodes[profile.value.preferred] : "";
    if (node === undefined || node === "") {
      clear("failed");
      return;
    }
    const previous = active;
    if (
      previous !== undefined &&
      previous.accountDocument === selection.text &&
      previous.scope.owner === owner &&
      previous.scope.node === node
    ) {
      return;
    }
    clear("pending");
    connect({ owner, node }, selection.text, keys);
  }

  function clear(next: string) {
    const previous = active;
    if (previous !== undefined) {
      active = undefined;
      previous.sync.stop();
      closeDiaryDay();
      previous.release();
      dates.value = [];
      error.value = "";
      revision = "";
    }
    status.value = next;
  }

  function connect(scope: AccountScope, accountDocument: string, keys: AccountKeys) {
    const journal = diaryAccount(storage, scope, keys.privateKey);
    let failed = false,
      reading = false,
      uploading = false,
      initialSync = true;
    const current = () => active !== undefined && active.provider === provider;
    const provider = diaryLinkProvider(
      journal,
      current,
      refresh,
      () => {
        uploading = true;
        sync.request();
      },
      () => sync.session()
    );
    function read(): LinkRead {
      const result = journal.read();
      return failed && result.data === undefined ? { status: "failed" } : result;
    }
    provider.read = () => {
      const result = read();
      if (!reading && (initialSync || result.status === "unavailable")) {
        reading = true;
        sync.request();
      }
      return result;
    };
    function refresh() {
      const result = read(),
        data = result.data;
      status.value = data === undefined ? result.status : "ok";
      if (data !== undefined && revision !== data.revision) {
        revision = data.revision;
        const next: number[] = [];
        for (let i = data.days.length - 1; i >= 0; i--) {
          next.push(data.days[i].local_date);
        }
        dates.value = next;
      }
    }
    const sync = accountSync(
      scope.node,
      keys,
      identity,
      journal.store,
      current,
      (failure) => {
        failed = failure;
        reading = false;
        if (!failure) {
          initialSync = false;
        }
        const outbox = journal.store.uploads(1);
        if (outbox.status === "ok") {
          uploading = outbox.writes.length > 0;
        }
        refresh();
      },
      { accepts: acceptsDiary, open: journal.openRecord }
    );
    active = {
      scope,
      provider,
      sync,
      accountDocument,
      servicePending: () => reading || uploading,
      release: journal.release
    };
  }

  const service = createLinkService("diary", () => {
    select();
    return active;
  });

  function serviceFrame(): boolean {
    select();
    const current = active;
    if (current === undefined || !current.servicePending()) {
      return false;
    }
    current.sync.frame();
    return current.servicePending();
  }

  function open(day: number) {
    select();
    const open = active === undefined ? undefined : active.provider.open;
    error.value =
      open === undefined
        ? "unavailable"
        : open({
            app: "diary",
            source: diarySource,
            id: diaryId,
            local_date: day
          });
  }

  function frame(): boolean {
    const before = status.value,
      days = dates.value,
      issue = error.value;
    select();
    const current = active;
    if (current !== undefined) {
      current.sync.frame();
    }
    const changed = diaryPhotoFrame();
    return (
      changed ||
      before !== status.value ||
      days !== dates.value ||
      issue !== error.value
    );
  }

  return { status, dates, error, frame, open, service, serviceFrame };
}
