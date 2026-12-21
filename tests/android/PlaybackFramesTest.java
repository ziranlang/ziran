package com.ziran.app;

import java.util.ArrayDeque;
import java.util.Comparator;
import java.util.PriorityQueue;

public final class PlaybackFramesTest implements ZxPlaybackFrames.Host {
    private static final class Pending {
        final Runnable command;
        final long due;
        Pending(Runnable command, long due) {
            this.command = command;
            this.due = due;
        }
    }
    private final PriorityQueue<Pending> pending =
        new PriorityQueue<>(Comparator.comparingLong(p -> p.due));
    private final ArrayDeque<Runnable> runtime = new ArrayDeque<>(),
                                       ui = new ArrayDeque<>();
    private final ZxPlaybackFrames clock = new ZxPlaybackFrames(this);
    private long now = 1000, frameTime;
    private int frames, delay, queryCost, queries;
    private Runnable duringFrame;

    public long now() {
        return now;
    }
    public void postRuntime(Runnable command) {
        runtime.add(command);
    }
    public void postUi(Runnable command) {
        ui.add(command);
    }
    public void postAtTime(Runnable command, long due) {
        pending.add(new Pending(command, due));
    }
    public void remove(Runnable command) {
        pending.removeIf(p -> p.command == command);
    }
    public void frame(long time) {
        frames++;
        frameTime = time;
        if (duringFrame != null)
            duringFrame.run();
    }
    public int deadline() {
        queries++;
        now += queryCost;
        return delay;
    }
    private void dispatch() {
        Pending p = pending.remove();
        now = Math.max(now, p.due);
        p.command.run();
    }
    private void finish() {
        runtime.remove().run();
        while (!ui.isEmpty())
            ui.remove().run();
    }
    private void queued() {
        clock.update(true);
        dispatch();
        check(runtime.size() == 1, "one runtime frame");
    }
    private static void check(boolean condition, String message) {
        if (!condition)
            throw new AssertionError(message);
    }
    private static void scenario(String name) {
        PlaybackFramesTest t = new PlaybackFramesTest();
        switch (name) {
            case "steady":
                t.clock.update(true);
                for (int i = 0; i < 200; i++) {
                    check(t.pending.size() == 1, "single Handler owner");
                    t.dispatch();
                    t.finish();
                    check(t.frames == i + 1, "requested practice stays active");
                    check(t.pending.peek().due == t.now + 50,
                        "unknown work retains 50ms cadence");
                }
                break;
            case "ended":
            case "detached":
            case "restored":
                t.queued();
                t.clock.update(false);
                t.finish();
                check(t.frames == 0 && t.pending.isEmpty(), "cancel dispatched work");
                break;
            case "restarted":
                t.queued();
                t.clock.update(false);
                t.clock.update(true);
                t.finish();
                check(t.frames == 0 && t.pending.size() == 1,
                    "old generation cannot enter new session");
                t.dispatch();
                t.finish();
                check(t.frames == 1, "new session runs");
                break;
            case "inflight":
                t.queued();
                for (int i = 0; i < 100; i++)
                    t.clock.update(true);
                check(t.pending.isEmpty() && t.runtime.size() == 1,
                    "one outstanding frame");
                t.finish();
                check(t.pending.size() == 1, "completion rearms once");
                break;
            case "timestamp":
                t.queued();
                t.now += 200;
                t.finish();
                check(t.frameTime == t.now, "sample time on runtime entry");
                break;
            case "deadline":
                t.queued();
                t.delay = 10;
                t.queryCost = 3;
                long due = t.now + 10;
                t.finish();
                check(
                    t.pending.peek().due == due, "query cost does not extend deadline");
                t.dispatch();
                due = t.now + 10;
                t.runtime.remove().run();
                t.now += 20;
                t.ui.remove().run();
                check(t.pending.peek().due == t.now && due < t.now,
                    "late UI completion posts immediately");
                t.dispatch();
                t.queryCost = 0;
                t.finish();
                check(t.pending.peek().due == t.now + 10,
                    "explicit 10ms deadline preserved");
                break;
            case "sleep-wake":
                t.queued();
                t.delay = -1;
                t.finish();
                check(t.pending.isEmpty(), "no work means no polling");
                t.clock.wake();
                check(t.pending.size() == 1 && t.pending.peek().due == t.now,
                    "native readiness wakes idle clock");
                t.dispatch();
                t.finish();
                t.clock.update(false);
                t.clock.wake();
                check(t.pending.isEmpty(), "readiness cannot restart ended playback");
                break;
            case "preempt":
                t.queued();
                t.delay = 1000;
                t.finish();
                t.clock.wake();
                t.clock.wake();
                check(t.pending.size() == 1 && t.pending.peek().due == t.now,
                    "wake replaces later deadline");
                break;
            case "wake-inflight":
                t.queued();
                t.delay = -1;
                t.runtime.remove().run();
                t.clock.wake();
                check(t.pending.isEmpty(), "wake waits for outstanding completion");
                t.ui.remove().run();
                check(t.pending.size() == 1, "wake survives runtime-to-UI rendezvous");
                break;
            case "stale-completion":
                t.queued();
                t.runtime.remove().run();
                t.clock.update(false);
                t.clock.update(true);
                t.dispatch();
                t.ui.remove().run();
                check(t.pending.isEmpty(),
                    "old completion cannot replace new in-flight owner");
                t.finish();
                check(t.frames == 2 && t.pending.size() == 1,
                    "new owner completes normally");
                break;
            case "stale-handler":
                t.clock.update(true);
                Runnable old = t.pending.peek().command;
                t.clock.update(false);
                t.clock.update(true);
                old.run();
                check(t.runtime.isEmpty() && t.pending.size() == 1,
                    "stale Handler cannot steal new owner");
                break;
            case "end-during-frame":
                t.queued();
                t.duringFrame = () -> t.clock.update(false);
                t.finish();
                check(t.queries == 0 && t.pending.isEmpty(),
                    "guest session end prevents rearm");
                break;
            default:
                throw new AssertionError(name);
        }
        System.out.println("PASS " + name);
    }
    public static void main(String[] args) {
        for (String name : args)
            scenario(name);
    }
}
