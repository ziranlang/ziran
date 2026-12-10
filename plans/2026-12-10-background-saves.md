# Background document saves

Owner decision (2026-12-10): saves run in the background, so a Habits done
tap no longer waits for the storage compare-and-write (file write, fsync,
rename, directory fsync) before its first frame. Lane 1 owns the storage
module work; the Habits patch goes through the parent, the coordinator applies
it, and the 10x lane measures before and after on Alpha and the Moto.

## Storage module (modules/storage)

1. `posix.c` (Linux and Android) queues every write, remove and
   compare-and-write as a job holding copied bytes and paths only. One worker
   thread runs the unchanged CAS sequence (directory lock, text or sha256
   check, temporary write, fsync, rename, directory fsync) in strict
   submission order, so each document has one commit in flight and a queue
   behind it.
2. The mutation reply carries a ticket id at once. `status` reports pending,
   done, failed or conflict, which the existing client already polls, so the
   app API keeps its shape and matches the IndexedDB provider:
   - plain writes and removes are visible to reads immediately through an
     overlay until their chain settles;
   - a compare-and-write is not visible until it settles, and a read of a
     document whose CAS is in flight waits for that commit to settle.
3. A stale base settles as the existing conflict and an I/O failure as the
   existing failure, so apps can roll back optimistic state.
4. `discard` drops the not-yet-started commits of one namespace (an account
   switch); they settle as failed. The in-flight commit always finishes.
5. While commits are outstanding, an eventfd is registered with the UI loop
   (`ZxRuntime.wake`), so a settled commit wakes one frame that polls the
   receipt.
6. Flush: the service dispose (window close and normal exit through
   `zx_dispose`) and an `atexit` hook wait for the queue to drain. Android
   flushes on `APP_CMD_PAUSE` through a host service flush hook.

## Verification

- The 116-step real-storage check: identical documents, receipts and outbox.
- ASan, UBSan and TSan.
- A kill-during-write test: the file is always the old or the new version.
- Both ARM builds.

## Habits

Show done immediately and roll back the optimistic change when its receipt
settles as failed or conflict.

## Landed

- Root eef83d1: `ZxRuntime.flush_services` and the Android `onPause` flush.
- ziran/host c056408: `zx_register_service_flush`.
- ziran/storage f453d7f and 7e1b8b0: the background worker, `discard(prefix)`
  and the review record.
- The Habits patch (optimistic done, rollback on a failed receipt, no rereads
  while a receipt is pending) went to the coordinator through the parent.
