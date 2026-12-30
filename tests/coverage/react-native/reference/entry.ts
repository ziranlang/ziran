import { listCases } from "../lists.ts";
import { replacedCases } from "../replaced.ts";
import { plainCases } from "../plain-props.ts";
import { measureCases } from "../measures.ts";
import { measureStage } from "./measures.ts";
import { lookCases } from "../looks.ts";
import { methodCases, scrollers } from "../methods.ts";
import { shapeCases } from "../shapes.ts";
import { feedbackCases } from "../feedback.ts";
import { movingCases } from "../moving.ts";
import { noticeCases } from "../notices.ts";
import { surroundCases } from "../surround.ts";
import { drawn, launch } from "./surround.ts";
import { askOf, phoneCases } from "../phone.ts";
import { structureCases } from "../structure.ts";
import { tapCases } from "../taps.ts";
import { tap } from "./taps.ts";
import { noticePage } from "./notices.ts";
import { logCases } from "../logs.ts";
import { guards, watchLogs } from "./logs.ts";
import { appearCases } from "../appear.ts";
import { appear } from "./appear.ts";
import { move } from "./moving.ts";
import { hold } from "./feedback.ts";
import { readLook } from "./looks.ts";
import { controlCases } from "../controls.ts";
import { mountControl } from "./controls.ts";
import { modalCases } from "../modal.ts";
import { proveIdle } from "./idle.ts";
import { mountDialog, mountList, shapeOf } from "./lists.ts";
import { pictureCases, pictureItems, pictureTree } from "../pictures.ts";
import { transferCases, transfers, transferTree } from "../transfer.ts";
import { panCases, panLog, pans, panTree, type PanLog } from "../pan.ts";
import { cascade, styleControls, styleTag, styledTree } from "../style-cascade.ts";
import { presses, pressTree, pressControls, pressTag, pressID } from "../presses.ts";
import {
  modes,
  retention,
  retentionID,
  retentionTag,
  retentionTree
} from "../retention.ts";
import {
  resolvesTab,
  interaction,
  interactionTree,
  interactionTag,
  interactionID,
  variants
} from "../interaction.ts";
import { editing, editingID, editingTag, editor, editors } from "../editing.ts";
import { navigation, navigationTree, navigationID } from "../navigation.ts";
import { accessibility, readerTree, readers, readerID } from "../accessibility.ts";
import { keyboard, keyboardView } from "../keyboard.ts";
import { failing, pictures, requestTree } from "../image-requests.ts";
import { listeners } from "../responders.ts";
import { controls, eventControl, events, pointerPhases } from "../events.ts";
import {
  targetCases,
  targetControls,
  targetEvents,
  targetID,
  targetTag,
  targetTree
} from "../targets.ts";
import { measure } from "../case.ts";
import { animated } from "../animated.ts";
import { components, elements, tree } from "../elements.ts";
import { hooks, useHooks } from "../hooks.ts";
import { notifications } from "../notifications.ts";
import { platform } from "../platform.ts";
import { services } from "../services.ts";
import { values } from "../values.ts";

declare const require: (name: string) => any;
const native = require("react-native");
const { act, createElement, useContext, useEffect, useState } = require("react");
const { create } = require("react-test-renderer");
const {
  renderElement
} = require("react-native/Libraries/ReactNative/RendererImplementation");

const log: any[] = [];
const renders: any[] = [];
const Main = () => {
  renders.push(useHooks(native, log));
  return null;
};
let root: any;
(globalThis as any).IS_REACT_ACT_ENVIRONMENT = true;
act(() => (root = create(createElement(Main))));
act(() => root.update(createElement(Main, { turn: 2 })));
(globalThis as any).IS_REACT_ACT_ENVIRONMENT = false;

const trees: any = {};
// A surface has a tag that ends in 1.
components.forEach((component, index) => {
  trees[component] = {};
  renderElement({
    element: tree(createElement, native, component, trees[component]),
    rootTag: index * 10 + 1,
    useFabric: true,
    useConcurrentRoot: true
  });
});

readers.forEach((name, index) => {
  for (const alias of [false, true]) {
    renderElement({
      element: readerTree(native, createElement, name, alias),
      rootTag: 4001 + index * 20 + (alias ? 10 : 0),
      useFabric: true,
      useConcurrentRoot: true
    });
  }
});
const targets: any[] = [];
const Navigation = () => {
  const React = require("react");
  const [ready, setReady] = React.useState(false);
  React.useLayoutEffect(() => {
    setReady(true);
  }, []);
  return navigationTree(native, createElement, targets, ready);
};
renderElement({
  element: createElement(Navigation),
  rootTag: 5001,
  useFabric: true,
  useConcurrentRoot: true
});
const scrolls: any = {};
renderElement({
  element: scrollers(native, createElement, scrolls),
  rootTag: 90001,
  useFabric: true,
  useConcurrentRoot: true
});
const keyboardLog: any[] = [];
renderElement({
  element: keyboardView(native, createElement, keyboardLog),
  rootTag: 3001,
  useFabric: true,
  useConcurrentRoot: true
});
(globalThis as any).tellScript = (name: string, event: any) =>
  native.DeviceEventEmitter.emit(name, event);
const responses: any[] = [];
const imageOrigin = "http://127.0.0.1";
const loads: any = {};
renderElement({
  element: requestTree(native, createElement, imageOrigin, loads),
  rootTag: 2001,
  useFabric: true,
  useConcurrentRoot: true
});
for (const name of readers) {
  for (const variant of variants(name)) {
    renderElement({
      element: interactionTree(native, createElement, name, variant),
      rootTag: interactionTag(name, variant),
      useFabric: true,
      useConcurrentRoot: true
    });
  }
}
for (const item of pictureItems) {
  renderElement({
    element: pictureTree(native, createElement, item),
    rootTag: item.tag,
    useFabric: true,
    useConcurrentRoot: true
  });
}
const transferLogs: Record<number, any[]> = {};
for (const test of transfers) {
  transferLogs[test.tag] = [];
  renderElement({
    element: transferTree(native, createElement, test, transferLogs[test.tag]),
    rootTag: test.tag,
    useFabric: true,
    useConcurrentRoot: true
  });
}
const panLogs: Record<number, PanLog> = {};
for (const mode of pans) {
  panLogs[mode.tag] = panLog();
  renderElement({
    element: panTree(native, createElement, mode, panLogs[mode.tag]),
    rootTag: mode.tag,
    useFabric: true,
    useConcurrentRoot: true
  });
}
for (const name of styleControls) {
  renderElement({
    element: styledTree(native, createElement, name),
    rootTag: styleTag(name),
    useFabric: true,
    useConcurrentRoot: true
  });
}
const pressLogs: Record<string, any[]> = {};
for (const name of pressControls) {
  for (const mode of name === "Text"
    ? ["normal", "disabled"]
    : ["normal", "disabled", "delayed"]) {
    const log: any[] = [];
    pressLogs[pressID(name, mode)] = log;
    renderElement({
      element: pressTree(native, createElement, name, mode, log),
      rootTag: pressTag(name, mode),
      useFabric: true,
      useConcurrentRoot: true
    });
  }
}
const retentionLogs: Record<string, any[]> = {};
for (const name of pressControls) {
  for (const mode of modes) {
    const log: any[] = [];
    retentionLogs[retentionID(name, mode)] = log;
    renderElement({
      element: retentionTree(native, createElement, name, mode, log),
      rootTag: retentionTag(name, mode),
      useFabric: true,
      useConcurrentRoot: true
    });
  }
}
const changes: any[] = [];
for (const name of editors) {
  renderElement({
    element: editor(native, createElement, name, changes),
    rootTag: editingTag(name),
    useFabric: true,
    useConcurrentRoot: true
  });
}
const targetLogs: Record<string, any[]> = {};
for (const name of targetControls) {
  targetLogs[name] = [];
  renderElement({
    element: targetTree(native, createElement, name, targetLogs[name]),
    rootTag: targetTag(name),
    useFabric: true,
    useConcurrentRoot: true
  });
}
const eventLog: any[] = [];
controls.forEach((component, index) => {
  renderElement({
    element: eventControl(native, createElement, component, eventLog, responses),
    rootTag: 1001 + index * 10,
    useFabric: true,
    useConcurrentRoot: true
  });
});

measure(
  [
    ...values(native),
    ...animated(native),
    ...keyboard(native, keyboardLog),
    ...platform(native),
    ...services(native, () => trees),
    ...notifications(native),
    ...hooks(native, renders),
    ...elements(() => trees, native),
    ...pictures((name, variant) => {
      const hits = (globalThis as any).imageRequest(2001, imageOrigin, name, variant);
      const log = loads[name];
      if (
        !log ||
        log[0] !== "start" ||
        log.at(-1) !== (failing(variant) ? "error" : "end")
      ) {
        throw Error(`Incomplete image events for ${name}`);
      }
      return hits.length ? [hits, log] : log;
    }),
    ...pictureCases(({ tag, id }) =>
      (globalThis as any).readInteraction(tag, id, false)
    ),
    ...transferCases(({ tag }) => {
      for (const phase of ["Start", "Move", "End"]) {
        (globalThis as any).sendControlEvent(tag, `inner-${tag}`, `topTouch${phase}`);
      }
      return transferLogs[tag];
    }),
    ...panCases(({ tag }) => ({
      log: panLogs[tag],
      close: () => {},
      send: (phase, i) =>
        (globalThis as any).sendControlEvent(
          tag,
          `inner-${tag}`,
          `topTouch${phase[0].toUpperCase()}${phase.slice(1)}`,
          { shift: i * 4 }
        )
    })),
    ...cascade((name, key, id) =>
      (globalThis as any).readCascade(styleTag(name), key, id)
    ),
    ...presses((name, mode) => {
      const id = pressID(name, mode);
      return {
        log: pressLogs[id],
        close: () => {},
        send: (phase) =>
          (globalThis as any).sendControlEvent(
            pressTag(name, mode),
            id,
            `topTouch${phase}`
          )
      };
    }),
    ...retention((name, mode) => {
      const id = retentionID(name, mode);
      return {
        log: retentionLogs[id],
        close: () => {},
        send: (phase, shift) =>
          (globalThis as any).sendControlEvent(
            retentionTag(name, mode),
            id,
            `topTouch${phase}`,
            { shift }
          )
      };
    }),
    ...listCases(native, createElement, mountList, { useState, useEffect }),
    ...controlCases(native, createElement, mountControl),
    ...modalCases(native, createElement, mountDialog),
    ...replacedCases(native, createElement, shapeOf),
    ...plainCases(native, createElement, shapeOf),
    ...measureCases(native, createElement, measureStage),
    ...lookCases(native, createElement, readLook),
    ...methodCases(
      () => scrolls,
      (view) => ({ x: view.scrollLeft, y: view.scrollTop }),
      () => native.Dimensions.get("window").height,
      () => native
    ),
    ...shapeCases(native, imageOrigin),
    ...feedbackCases(native, createElement, hold),
    ...movingCases(native, createElement, move),
    ...noticeCases(native, noticePage),
    ...logCases({ LogBox: native.LogBox, ErrorUtils: guards }, watchLogs),
    ...appearCases(native, createElement, imageOrigin, appear),
    ...surroundCases(native, createElement, () => trees, launch, drawn),
    ...phoneCases(
      native,
      askOf((globalThis as any).phoneServices),
      createElement,
      mountList
    ),
    ...structureCases(native, createElement, mountList, useContext, async (run) => {
      // An error of a component only goes to the console, and leaves the page empty.
      const report = console.error,
        { getViewManagerConfig, getConstants } = native.UIManager;
      // Android tells of a view by its name only where a program asks for the old way.
      Object.assign(native.UIManager, {
        getConstants: () => ({}),
        getViewManagerConfig: (name: string) =>
          !name.startsWith("Nowhere") ? { NativeProps: { nativeID: "String" } } : null
      });
      let said: any;
      console.error = (error: any) => (said ??= error);
      try {
        return await run();
      } catch (error) {
        return String(said?.message ?? error);
      } finally {
        console.error = report;
        Object.assign(native.UIManager, { getViewManagerConfig, getConstants });
      }
    }),
    ...tapCases(tap),
    ...interaction((name, i) =>
      (globalThis as any).readInteraction(
        interactionTag(name, i),
        interactionID(name, i),
        resolvesTab.includes(name)
      )
    ),
    ...editing((name) => {
      changes.length = 0;
      (globalThis as any).sendEditing(editingTag(name), editingID(name), name);
      return changes.slice();
    }),
    ...navigation((name, direction) => {
      const tag = (globalThis as any).readDestination(
        5001,
        navigationID(name),
        "nextFocus" + direction
      );
      if (typeof tag !== "number") {
        throw Error(`Missing destination for ${name} ${direction}`);
      }
      return targets.findIndex((target) => native.findNodeHandle(target) === tag);
    }),
    ...accessibility((name, alias) =>
      (globalThis as any).readAccess(
        4001 + readers.indexOf(name) * 20 + (alias ? 10 : 0),
        readerID(name, alias)
      )
    ),
    ...targetCases((name) => {
      const tag = targetTag(name),
        id = targetID(name);
      const send = (type: string, detail?: any) =>
        (globalThis as any).sendControlEvent(tag, id, "top" + type, detail);
      for (const event of targetEvents[name]) {
        if (event === "Touch") {
          send("TouchStart");
          send("TouchEnd");
        } else if (event === "Layout") {
          send(event, { x: 1, y: 2, width: 3, height: 4 });
        } else if (event === "AccessibilityAction") {
          (globalThis as any).sendAccessAction(tag, id);
        } else {
          send(event);
        }
      }
      return targetLogs[name];
    }),
    ...events(async (component, action) => {
      if (action === "Focus") {
        responses.length = 0;
      }
      if (action === "Responder") {
        for (const name of listeners(component)) {
          if (!responses.some(([called]) => called === name)) {
            throw Error(`Missing ${component}.${name}`);
          }
        }
        return responses.slice();
      }
      eventLog.length = 0;
      if (action === "CancelClick") {
        (globalThis as any).sendControlEvent(1001, "event-View", "topClick");
        if (
          eventLog.length !== 1 ||
          eventLog[0][0] !== "onClickCapture" ||
          !eventLog[0][1]
        ) {
          throw Error("Click was not stopped");
        }
        return eventLog.slice();
      }
      if (action === "Layout") {
        for (const layout of [
          { x: 7, y: 11, width: 96, height: 42 },
          { x: 12, y: 9, width: 103, height: 48 }
        ]) {
          (globalThis as any).sendControlEvent(
            1001 + controls.indexOf(component) * 10,
            `event-${component}`,
            "topLayout",
            layout
          );
          // KeyboardAvoidingView updates its keyboard inset before notifying the app.
          await new Promise<void>((done) => setImmediate(done));
        }
        if (eventLog.length !== 2) {
          throw Error(`Missing upstream layout on ${component}`);
        }
        return eventLog.slice();
      }
      const phases: string[] = (pointerPhases as any)[action] ?? [action];
      for (const phase of phases) {
        (globalThis as any).sendControlEvent(
          1001 + controls.indexOf(component) * 10,
          `event-${component}`,
          `top${phase}`
        );
      }
      // A missing listener must never become a passing empty recording.
      const names = eventLog.map((item) =>
        Array.isArray(item) ? item[0] : item.split(" ")[0]
      );
      if (
        phases.some((phase) => !names.includes(`on${phase}Capture`)) ||
        (!(action === "Click" && ["TextInput", "Pressable"].includes(component)) &&
          phases.some((phase) => !names.includes(`on${phase}`)))
      ) {
        throw Error(`Missing upstream callback on ${component}: ${action}`);
      }
      return eventLog.slice();
    })
  ],
  (line) => console.log(line)
).then(async () => {
  try {
    await proveIdle();
  } catch (error: any) {
    console.log("broken " + error.stack.split("\n").slice(0, 5).join(" "));
  }
  // Flush the last case and completion marker before stopping native timers.
  const process = (globalThis as any).process;
  process.stdout.write("", () => process.exit(0));
});
