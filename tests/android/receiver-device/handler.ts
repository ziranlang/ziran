// Exercise the root exports in a packaged image with no Activity or window.
import { schedule } from "ziran/process/schedule";

let started = false;
export function AndroidApplicationService(name: string): string {
    if (started || name !== "org.ziranlang.receiverprobe.ProbeApp") return "error";
    started = true;
    return "ready";
}

let frames = 0;
let resumed = false;
let calls = 0;
let marker = "";
let first = "";
let expired = false;
let released = false;
let fast = false;
let slow = false;

export function AndroidBroadcastService(request: string): string {
    if (!started) return "error";
    const intent = JSON.parse(request);
    const extras = intent.extras;
    const name = intent.component.className;
    const app = "org.ziranlang.receiverprobe";
    calls++;
    if (intent.component.packageName !== app || extras.due.type !== "long" ||
        extras.due.value !== "9223372036854775807" || extras.id.type !== "int" ||
        extras.id.value !== "9" || extras.marker.type !== "string") return "error";
    if (calls === 1 && name === app + ".AlarmReceiver" && intent.action === "FIRE") {
        marker = extras.marker.value;
        console.log(marker + " cold FIRE");
        return "done";
    }
    if (calls === 2 && name === app + ".AlarmReceiver" && intent.action === "CHECK" &&
        marker === extras.marker.value) {
        console.log(marker + " warm CHECK");
        const cancel = schedule(() => { throw new Error("cancelled timer"); }, 1);
        cancel();
        schedule(() => { resumed = true; }, 100);
        frames = 3;
        return "pending";
    }
    if (calls === 3 && name === app + ".HueReceiver" && !intent.action &&
        frames === 0 && marker === extras.marker.value) {
        console.log(marker + " warm Hue");
        return "done";
    }
    if (marker !== extras.marker.value) return "error";
    if (intent.action === "PAIR") {
        if (calls === 4) {
            first = name;
            return "pending";
        }
        if (calls === 5 && name !== first) {
            console.log(marker + " overlapping receivers");
            frames = 2;
            return "pending";
        }
    }
    if (calls === 6 && intent.action === "EXPIRE") {
        expired = true;
        return "pending:6";
    }
    if (calls === 7 && released && intent.action === "RECOVER") {
        console.log(marker + " recovered");
        return "done";
    }
    if (intent.action === "FAST") {
        schedule(() => { fast = true; }, 100);
        return "pending:8";
    }
    if (intent.action === "SLOW") {
        schedule(() => { slow = true; }, 1500);
        return "pending:9";
    }
    return "error";
}

export function AndroidBroadcastResultService(request: string): string {
    if (request === "expire:6") {
        released = true;
        expired = false;
        return "done";
    }
    if (request === "poll:6" && expired) return "pending";
    if (request === "poll:8") return fast ? "done" : "pending";
    if (request === "poll:9") return slow ? "done" : "pending";
    return "error";
}

export function AndroidBroadcastServiceFrame(): boolean {
    if (calls >= 8) return !slow || !fast;
    if (calls === 2 && !resumed) return true;
    if (calls === 4 || expired) return true;
    frames--;
    console.log(marker + " frame " + frames);
    return frames > 0;
}

export function main(): void {
    throw new Error("receiver test should not invoke main");
}
