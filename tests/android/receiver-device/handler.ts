// Exercise the root exports in a packaged image with no Activity or window.
let frames = 0;
let calls = 0;
let marker = "";

export function AndroidBroadcastService(request: string): string {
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
        frames = 3;
        return "pending";
    }
    if (calls === 3 && name === app + ".HueReceiver" && !intent.action &&
        frames === 0 && marker === extras.marker.value) {
        console.log(marker + " warm Hue");
        return "done";
    }
    return "error";
}

export function AndroidBroadcastServiceFrame(): boolean {
    frames--;
    console.log(marker + " frame " + frames);
    return frames > 0;
}

export function main(): void {
    throw new Error("receiver test should not invoke main");
}
