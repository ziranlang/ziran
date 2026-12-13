// Android backend driver for the platform parity programs. The probe APK is
// built from the same portable ZX image the other backends run, installed on
// the device resolved from the Harmony device registry, started once, and its
// Files-workspace report is pulled with run-as. Nothing here starts a
// background service; the activity is force-stopped and uninstalled again.

import { execFile, execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";

const repositoryRoot = path.resolve(import.meta.dirname, "../../..");

export interface AndroidRun {
  lines: string[];
  status: "pass" | "fail" | "unresolved";
  reason?: string;
}

export interface AndroidOptions {
  image: string;
  scratch: string;
  serial: string;
  packageName: string;
  namespace: string;
  port: number;
  timeoutMs: number;
}

function adb(serial: string, args: string[], timeoutMs: number): Promise<string> {
  return new Promise((resolve, reject) => {
    execFile(
      "adb",
      ["-s", serial, ...args],
      {
        encoding: "utf8",
        timeout: timeoutMs,
        maxBuffer: 4 * 1024 * 1024,
        killSignal: "SIGKILL"
      },
      (error, stdout, stderr) => {
        if (error) {
          reject(error instanceof Error ? error : Error(String(error) || stderr));
        } else {
          resolve(stdout);
        }
      }
    );
  });
}

function buildProbeApk(options: AndroidOptions): string {
  const name = path.basename(options.image, ".zx");
  const build = path.join(options.scratch, `android-build-${name}`);
  const apk = path.join(options.scratch, `${name}.apk`);
  fs.mkdirSync(build, { recursive: true });
  execFileSync(
    "sh",
    [path.join(repositoryRoot, "android", "build.sh"), "build", options.image],
    {
      cwd: repositoryRoot,
      encoding: "utf8",
      timeout: options.timeoutMs,
      maxBuffer: 4 * 1024 * 1024,
      env: {
        ...process.env,
        ZIRAN_ANDROID_BUILD: build,
        ZIRAN_ANDROID_APK: apk,
        ZIRAN_ANDROID_PACKAGE: options.packageName,
        ZIRAN_ANDROID_MANIFEST: path.join(import.meta.dirname, "AndroidManifest.xml")
      }
    }
  );

  return apk;
}

export async function runOnAndroid(options: AndroidOptions): Promise<AndroidRun> {
  let apk: string;

  try {
    apk = buildProbeApk(options);
  } catch (error) {
    return {
      lines: [],
      status: "unresolved",
      reason: `probe APK build failed: ${short(String(error))}`
    };
  }

  try {
    await adb(
      options.serial,
      ["reverse", `tcp:${options.port}`, `tcp:${options.port}`],
      20000
    );
    await adb(options.serial, ["install", "-r", "-t", apk], options.timeoutMs);
    await adb(
      options.serial,
      ["shell", "am", "force-stop", options.packageName],
      20000
    );
    await adb(
      options.serial,
      ["shell", "am", "start", "-n", `${options.packageName}/com.ziran.app.ZxActivity`],
      30000
    );

    const glob = `files/ziran/files/${options.namespace}/work-*/report.txt`;
    const deadline = Date.now() + options.timeoutMs;
    let report = "";

    while (Date.now() < deadline) {
      const attempt = await adb(
        options.serial,
        [
          "shell",
          `run-as ${options.packageName} sh -c 'cat ${glob} 2>/dev/null || true'`
        ],
        20000
      );

      if (attempt.includes("DONE")) {
        report = attempt;

        break;
      }

      await new Promise((resolve) => setTimeout(resolve, 2000));
    }

    if (!report.includes("DONE")) {
      return {
        lines: [],
        status: "unresolved",
        reason: "probe report never reached DONE before the deadline"
      };
    }

    return { lines: report.split("\n").filter(isCaseLine), status: "pass" };
  } catch (error) {
    return {
      lines: [],
      status: "unresolved",
      reason: `device step failed: ${short(String(error))}`
    };
  } finally {
    try {
      await adb(
        options.serial,
        ["shell", "am", "force-stop", options.packageName],
        20000
      );
    } catch {
      // The report outcome above already records the failure.
    }

    try {
      await adb(options.serial, ["reverse", "--remove", `tcp:${options.port}`], 20000);
    } catch {
      // The report outcome above already records the failure.
    }

    try {
      await adb(options.serial, ["uninstall", options.packageName], 60000);
    } catch {
      // Leaving the probe installed is safer than masking a device failure.
    }
  }
}

function isCaseLine(line: string): boolean {
  return line.startsWith("CASE ") || line === "DONE";
}

function short(text: string): string {
  return text.replaceAll("\n", " ").slice(0, 300);
}
