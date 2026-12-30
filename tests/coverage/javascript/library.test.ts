import assert from "node:assert/strict";
import fs from "node:fs";
import test from "node:test";
import {
  useCExecutor,
  usesPage,
  webBindings,
  requireDocument
} from "../../../src/platform/web/execution.ts";
import { Memory } from "../../../src/platform/web/typed.ts";
import { execFileSync } from "node:child_process";
import os from "node:os";
import path from "node:path";
import { gpuBrowser, libraryProbes } from "./library.ts";

test("only runtime fixtures with a JavaScript inventory entry are selected", () => {
  const probes = libraryProbes(Number.MAX_SAFE_INTEGER);
  const inventory = JSON.parse(
    fs.readFileSync(new URL("inventory.json", import.meta.url), "utf8")
  );
  const definitions = new Set(inventory.features.map(({ id }: { id: string }) => id));
  const ids = new Set<string>();
  assert.deepEqual(probes.rejections, []);
  assert.deepEqual(probes.contracts, []);
  for (const p of probes.programs) {
    assert.ok(
      p.feature.startsWith("library/") && definitions.has(p.feature),
      p.feature
    );
    assert.ok(!ids.has(p.id), p.id);
    assert.ok(!p.tsx && !p.dependency, p.id);
    ids.add(p.id);
  }
  assert.ok(new Set(probes.programs.map((p) => p.feature)).size >= 8687);
  assert.deepEqual(libraryProbes(2).programs, probes.programs.slice(0, 2));
});

test("exact selection separates library, console and Test262 cases", () => {
  const selected = new Set([
    "api/array-map",
    "api/run-HTMLDivElement",
    "api/run-HTMLLinkElement.relList",
    "api/run-StorageEventInit.oldValue",
    "api/run-HTMLDialogElement.requestClose",
    "api/run-CanvasImageData.putImageData",
    "api/run-WebGLRenderingContext",
    "api/run-WebGLRenderingContextBase.TRIANGLES",
    "api/run-WebGL2RenderingContext.TRIANGLES",
    "api/run-WebGL2RenderingContextBase.TIMEOUT_IGNORED",
    "api/run-CSSPositionTryDescriptors.inset-block-start",
    "api/run-CSSPositionTryDescriptors.insetBlockStart",
    "api/run-CSSPageDescriptors.size",
    "api/run-CSSKeyframesRule.findRule",
    "api/run-CSSImportRule.styleSheet",
    "api/run-CSS.Q",
    "api/run-CSSUnitValue.value",
    "api/run-DOMException.DATA_CLONE_ERR",
    "api/run-DOMException.code",
    "console/log",
    "api/type-Array.map"
  ]);
  const probes = libraryProbes(1, selected);
  assert.deepEqual(
    probes.programs.map((p) => [p.id, Boolean(p.browser)]),
    [
      ["array-map", false],
      ["run-HTMLDivElement", true],
      ["run-HTMLLinkElement.relList", true],
      ["run-StorageEventInit.oldValue", true],
      ["run-HTMLDialogElement.requestClose", true],
      ["run-CanvasImageData.putImageData", true],
      ["run-WebGLRenderingContext", true],
      ["run-WebGLRenderingContextBase.TRIANGLES", true],
      ["run-WebGL2RenderingContext.TRIANGLES", true],
      ["run-WebGL2RenderingContextBase.TIMEOUT_IGNORED", true],
      ["run-CSSPositionTryDescriptors.inset-block-start", true],
      ["run-CSSPositionTryDescriptors.insetBlockStart", true],
      ["run-CSSPageDescriptors.size", true],
      ["run-CSSKeyframesRule.findRule", true],
      ["run-CSSImportRule.styleSheet", true],
      ["run-CSS.Q", true],
      ["run-CSSUnitValue.value", true],
      ["run-DOMException.DATA_CLONE_ERR", true],
      ["run-DOMException.code", true]
    ]
  );
  assert.deepEqual(libraryProbes(1, new Set(["test/fixture.js"])).programs, []);
});

test("event members, initializer snapshots and listener maps run in Chromium", () => {
  const cases = [
    "Touch.target",
    "TouchInit.force",
    "TouchList.[Symbol.iterator]",
    "TouchEvent.targetTouches",
    "TouchEventInit.changedTouches",
    "TextEvent.initTextEvent",
    "KeyboardEvent.initKeyboardEvent",
    "UIEvent.which",
    "WheelEvent.DOM_DELTA_PAGE",
    "BeforeUnloadEvent.returnValue",
    "PointerEventInit.azimuthAngle",
    "PointerEvent.getPredictedEvents",
    "PointerEventInit.predictedEvents",
    "InputEvent.getTargetRanges",
    "InputEventInit.targetRanges",
    "CommandEvent.source",
    "ContentVisibilityAutoStateChangeEventInit.skipped",
    "PromiseRejectionEvent.promise",
    "TrackEventInit.track",
    "PageRevealEventInit.viewTransition",
    "PageSwapEvent.activation",
    "TextTrackEventMap.cuechange",
    "TextTrackCue.onexit",
    "ElementEventMap.fullscreenerror",
    "HTMLMediaElement.onwaitingforkey"
  ];
  const ids = cases.map(
    (name) => "api/run-" + name.replace("[Symbol.iterator]", "Symbol.iterator")
  );
  const { programs } = libraryProbes(1, new Set(ids));
  assert.deepEqual(
    programs.map((p) => [p.feature, p.browser]),
    cases.map((name) => ["library/" + name, true])
  );
});

function checkBrowserSelection(names: string[]) {
  const selected = new Set(
    names.map((key) => `api/run-${key.replace("[Symbol.iterator]", "Symbol.iterator")}`)
  );
  const { programs } = libraryProbes(1, selected);
  assert.deepEqual(
    programs.map((p) => [p.feature, p.browser]),
    names.map((key) => [`library/${key}`, true])
  );
  return programs;
}

test("global event handlers are checked independently of element handlers", () => {
  const names = ["onclick", "onpageshow", "onwebkitanimationstart", "onwheel"];
  const programs = checkBrowserSelection(names);
  for (const [index, p] of programs.entries()) {
    assert.ok(p.source.includes(`globalThis.${names[index]}=`));
  }
});

test("page globals, nested frames and caret positions select Chromium", () => {
  const names = [
    "window",
    "frames",
    "scrollBy",
    "Window.scrollBy",
    "CaretPosition.offset",
    "Document.caretRangeFromPoint"
  ];
  checkBrowserSelection(names);
});

test("page memory checks include limits and shared buffer growth", () => {
  const names = [
    "WebAssembly.Memory.buffer",
    "WebAssembly.Memory.grow",
    "WebAssembly.MemoryDescriptor.maximum",
    "WebAssembly.MemoryDescriptor.shared"
  ];
  checkBrowserSelection(names);
});

test("image decoding, loading and retained display objects use Chromium", () => {
  const names = [
    "complete",
    "currentSrc",
    "naturalWidth",
    "naturalHeight",
    "decode",
    "loading"
  ].map((key) => `HTMLImageElement.${key}`);
  names.push("screen", "visualViewport");
  checkBrowserSelection(names);
});

test("offline audio checks include buffer copies, suspended renders and completion", () => {
  checkBrowserSelection([
    "AudioBuffer.copyFromChannel",
    "AudioBuffer.copyToChannel",
    "OfflineAudioCompletionEventInit.renderedBuffer",
    "OfflineAudioContext.startRendering",
    "OfflineAudioContext.suspend",
    "BaseAudioContext.createBuffer",
    "OfflineAudioContextEventMap.complete"
  ]);
});

test("live table collections and section mutations select Chromium", () => {
  checkBrowserSelection([
    "HTMLTableElement.tBodies",
    "HTMLTableElement.createTHead",
    "HTMLTableElement.rows",
    "HTMLTableSectionElement.insertRow",
    "HTMLTableRowElement.deleteCell",
    "HTMLTableCellElement.cellIndex"
  ]);
});

test("streams, worker messages, errors and form iterators select Chromium", () => {
  checkBrowserSelection([
    "EventSource.close",
    "EventSourceInit.withCredentials",
    "EventSource.readyState",
    "EventSourceEventMap.message",
    "EventSource.onerror",
    "AbortSignal.timeout",
    "Worker.postMessage",
    "WorkerOptions.type",
    "Worker.terminate",
    "AbstractWorker.onerror",
    "AbstractWorkerEventMap.error",
    "FormDataIterator.[Symbol.iterator]",
    "URLSearchParamsIterator.[Symbol.iterator]"
  ]);
});

test("document writing, reflected colors and form submission select Chromium", () => {
  checkBrowserSelection([
    "Document.open",
    "Document.write",
    "Document.writeln",
    "Document.close",
    "Document.linkColor",
    "Document.queryCommandSupported",
    "DocumentOrShadowRoot.activeElement",
    "DocumentOrShadowRoot.styleSheets",
    "ParentNode.moveBefore",
    "HTMLFormElement.requestSubmit"
  ]);
});

test("document state, hit testing, frames and bitmap snapshots select Chromium", () => {
  checkBrowserSelection([
    "Document.cookie",
    "Document.exitFullscreen",
    "Element.requestFullscreen",
    "DocumentOrShadowRoot.adoptedStyleSheets",
    "DocumentOrShadowRoot.elementFromPoint",
    "DocumentOrShadowRoot.elementsFromPoint",
    "HTMLFrameElement.contentDocument",
    "HTMLFrameElement.contentWindow",
    "WindowOrWorkerGlobalScope.createImageBitmap"
  ]);
});

test("link edits, image placement and document commands select Chromium", () => {
  checkBrowserSelection([
    "HTMLHyperlinkElementUtils.username",
    "HTMLHyperlinkElementUtils.password",
    "HTMLMediaElement.load",
    "HTMLImageElement.x",
    "HTMLImageElement.y",
    "HTMLFrameElement.src",
    "Document.queryCommandValue"
  ]);
});

test("window scheduling, message delivery and worker options select Chromium", () => {
  checkBrowserSelection([
    "atob",
    "structuredClone",
    "queueMicrotask",
    "requestAnimationFrame",
    "cancelIdleCallback",
    "reportError",
    "originAgentCluster",
    "Window.requestIdleCallback",
    "Window.postMessage",
    "IdleDeadline.timeRemaining",
    "WindowPostMessageOptions.targetOrigin",
    "WorkerOptions.credentials"
  ]);
});

test("custom elements, live validity and custom state callbacks select Chromium", () => {
  checkBrowserSelection([
    "CustomElementRegistry.define",
    "CustomElementRegistry.whenDefined",
    "CustomElementRegistry.initialize",
    "ShadowRootInit.customElementRegistry",
    "ElementDefinitionOptions.extends",
    "HTMLElement.attachInternals",
    "CustomStateSet.forEach",
    "ElementInternals.setFormValue",
    "ElementInternals.reportValidity",
    "ValidityState.tooLong",
    "ValidityStateFlags.valueMissing"
  ]);
});

test("static query results and live document and form collections select Chromium", () => {
  checkBrowserSelection([
    "NodeListOf.forEach",
    "NodeListOf.[Symbol.iterator]",
    "RadioNodeList.value",
    "Document.all",
    "HTMLAllCollection.namedItem",
    "HTMLAllCollection.[Symbol.iterator]",
    "RadioNodeList.prototype",
    "HTMLAllCollection.prototype",
    "DOMStringList.prototype"
  ]);
});

test("typed CSS arithmetic, iterable collections and property maps use Chromium", () => {
  const cases = [
    "CSSNumericValue.toSum",
    "CSSNumericType.percentHint",
    "CSSMathProduct.values",
    "CSSNumericArray.[Symbol.iterator]",
    "CSSUnparsedValue.forEach",
    "CSSTransformValue.toMatrix",
    "StylePropertyMap.append",
    "StylePropertyMapReadOnlyIterator.[Symbol.iterator]"
  ];
  const ids = cases.map(
    (name) => "api/run-" + name.replace("[Symbol.iterator]", "Symbol.iterator")
  );
  const { programs } = libraryProbes(1, new Set(ids));
  assert.deepEqual(
    programs.map((p) => p.feature),
    cases.map((name) => "library/" + name)
  );
  assert.ok(programs.every((p) => p.browser));
});

test("geometry and SVG cases preserve feature IDs and emitted file names", () => {
  const names = [
    "DOMMatrix.d",
    "DOMMatrixReadOnly.d",
    "DOMMatrix2DInit.d",
    "DOMPointReadOnly.matrixTransform",
    "SVGLength.convertToSpecifiedUnits",
    "SVGTransformList.consolidate",
    "SVGFEBlendElement.SVG_FEBLEND_MODE_COLOR",
    "SVGFEGaussianBlurElement.setStdDeviation",
    "SVGGeometryElement.removeEventListener"
  ];
  const ids = names.map(
    (name) => "api/run-" + name + (name.endsWith(".d") ? "-value" : "")
  );
  const { programs } = libraryProbes(1, new Set(ids));
  assert.deepEqual(
    new Set(programs.map((p) => p.feature)),
    new Set(names.map((name) => "library/" + name))
  );
  for (const program of programs) {
    assert.ok(program.browser);
    assert.ok(!program.id.endsWith(".d"));
  }
});

test("document operations select the browser even without an html.document import", () => {
  for (const id of [54, 55, 87, 88]) {
    const bindings = webBindings();
    bindings.builtins.add(id);
    assert.equal(usesPage(bindings), true);
    assert.equal(useCExecutor(bindings), false);
    if (id === 87 || id === 88) {
      bindings.memory.add(Memory.Bytes);
      assert.equal(useCExecutor(bindings), false);
      bindings.bytes = true;
      assert.equal(useCExecutor(bindings), true);
      assert.throws(
        () =>
          requireDocument(
            { strings: [], modules: [], functions: [], root: 0, entry: 0, view: -1 },
            bindings
          ),
        /parses a document, but BYTES/
      );
    }
  }
  const plain = webBindings();
  plain.builtins.add(56);
  assert.equal(usesPage(plain), false);
  assert.equal(useCExecutor(plain), true);
});

test("XPath node results use the browser reference for each access mode", () => {
  checkBrowserSelection([
    "XPathResult",
    "XPathResult.prototype",
    "XPathResult.UNORDERED_NODE_ITERATOR_TYPE",
    "XPathResult.ORDERED_NODE_ITERATOR_TYPE",
    "XPathResult.UNORDERED_NODE_SNAPSHOT_TYPE",
    "XPathResult.ORDERED_NODE_SNAPSHOT_TYPE",
    "XPathResult.ANY_UNORDERED_NODE_TYPE",
    "XPathResult.FIRST_ORDERED_NODE_TYPE",
    "XPathResult.iterateNext",
    "XPathResult.invalidIteratorState",
    "XPathResult.snapshotItem",
    "XPathResult.snapshotLength",
    "XPathResult.singleNodeValue"
  ]);
});

test("XPath evaluators compile and reuse expressions against the browser reference", () => {
  checkBrowserSelection([
    "XPathEvaluator",
    "XPathEvaluator.prototype",
    "XPathEvaluatorBase.createExpression",
    "XPathEvaluatorBase.createNSResolver",
    "XPathExpression",
    "XPathExpression.prototype",
    "XPathExpression.evaluate"
  ]);
});

test("meter, progress, output and area collections select live DOM checks", () => {
  checkBrowserSelection([
    "HTMLMeterElement.min",
    "HTMLMeterElement.max",
    "HTMLMeterElement.value",
    "HTMLMeterElement.low",
    "HTMLMeterElement.high",
    "HTMLMeterElement.optimum",
    "HTMLProgressElement.max",
    "HTMLProgressElement.value",
    "HTMLProgressElement.position",
    "HTMLMeterElement.labels",
    "HTMLProgressElement.labels",
    "HTMLOutputElement.value",
    "HTMLOutputElement.defaultValue",
    "HTMLOutputElement.htmlFor",
    "HTMLMapElement.areas"
  ]);
});

test("editing, element text and script attributes select browser checks", () => {
  checkBrowserSelection([
    "ElementContentEditable.contentEditable",
    "ElementContentEditable.isContentEditable",
    "ElementContentEditable.enterKeyHint",
    "ElementContentEditable.inputMode",
    "HTMLAnchorElement.text",
    "HTMLScriptElement.text",
    "HTMLTitleElement.text",
    "PopoverTargetAttributes.popoverTargetAction",
    "PopoverTargetAttributes.popoverTargetElement",
    "HTMLLinkElement.disabled",
    "HTMLStyleElement.disabled",
    "HTMLInputElement.width",
    "HTMLInputElement.height",
    "HTMLBodyElement.background",
    "HTMLObjectElement.codeBase",
    "HTMLImageElement.lowsrc",
    "HTMLScriptElement.async",
    "HTMLScriptElement.supports"
  ]);
});

test("WebAssembly globals, tables and BigInt indices select page cases", () => {
  checkBrowserSelection([
    "WebAssembly.Global",
    "WebAssembly.Global.prototype",
    "WebAssembly.Global.value",
    "WebAssembly.Global.valueOf",
    "WebAssembly.GlobalDescriptor.mutable",
    "WebAssembly.GlobalDescriptor.value",
    "WebAssembly.ValueTypeMap.i32",
    "WebAssembly.ValueTypeMap.f32",
    "WebAssembly.ValueTypeMap.f64",
    "WebAssembly.ValueTypeMap.i64",
    "WebAssembly.ValueTypeMap.externref",
    "WebAssembly.ValueTypeMap.anyfunc",
    "WebAssembly.Table",
    "WebAssembly.Table.prototype",
    "WebAssembly.Table.length",
    "WebAssembly.Table.get",
    "WebAssembly.Table.set",
    "WebAssembly.Table.grow",
    "WebAssembly.TableDescriptor.element",
    "WebAssembly.TableDescriptor.initial",
    "WebAssembly.TableDescriptor.maximum",
    "WebAssembly.Memory.prototype",
    "WebAssembly.TableDescriptor.address",
    "WebAssembly.MemoryDescriptor.address"
  ]);
});

test("specialized event constructors, prototypes and initializer fields select page cases", () => {
  checkBrowserSelection([
    "WebGLContextEvent",
    "WebGLContextEvent.prototype",
    "WebGLContextEvent.statusMessage",
    "WebGLContextEventInit.statusMessage",
    "AnimationPlaybackEvent",
    "AnimationPlaybackEvent.prototype",
    "AnimationPlaybackEvent.currentTime",
    "AnimationPlaybackEventInit.currentTime",
    "AnimationPlaybackEvent.timelineTime",
    "AnimationPlaybackEventInit.timelineTime",
    "IDBVersionChangeEvent",
    "IDBVersionChangeEvent.prototype",
    "IDBVersionChangeEvent.oldVersion",
    "IDBVersionChangeEventInit.oldVersion",
    "IDBVersionChangeEvent.newVersion",
    "IDBVersionChangeEventInit.newVersion",
    "BlobEvent",
    "BlobEvent.prototype",
    "BlobEvent.data",
    "BlobEventInit.data",
    "BlobEvent.timecode",
    "BlobEventInit.timecode",
    "AudioProcessingEvent",
    "AudioProcessingEvent.prototype",
    "AudioProcessingEvent.inputBuffer",
    "AudioProcessingEventInit.inputBuffer",
    "AudioProcessingEvent.outputBuffer",
    "AudioProcessingEventInit.outputBuffer",
    "AudioProcessingEvent.playbackTime",
    "AudioProcessingEventInit.playbackTime",
    "MediaEncryptedEvent",
    "MediaEncryptedEvent.prototype",
    "MediaEncryptedEvent.initDataType",
    "MediaEncryptedEventInit.initDataType",
    "MediaEncryptedEvent.initData",
    "MediaEncryptedEventInit.initData",
    "RTCDTMFToneChangeEvent",
    "RTCDTMFToneChangeEvent.prototype",
    "RTCDTMFToneChangeEvent.tone",
    "RTCDTMFToneChangeEventInit.tone",
    "RTCPeerConnectionIceErrorEvent",
    "RTCPeerConnectionIceErrorEvent.prototype",
    "RTCPeerConnectionIceErrorEvent.address",
    "RTCPeerConnectionIceErrorEventInit.address",
    "RTCPeerConnectionIceErrorEvent.port",
    "RTCPeerConnectionIceErrorEventInit.port",
    "RTCPeerConnectionIceErrorEvent.url",
    "RTCPeerConnectionIceErrorEventInit.url",
    "RTCPeerConnectionIceErrorEvent.errorCode",
    "RTCPeerConnectionIceErrorEventInit.errorCode",
    "RTCPeerConnectionIceErrorEvent.errorText",
    "RTCPeerConnectionIceErrorEventInit.errorText",
    "SpeechRecognitionErrorEvent",
    "SpeechRecognitionErrorEvent.prototype",
    "SpeechRecognitionErrorEvent.error",
    "SpeechRecognitionErrorEventInit.error",
    "SpeechRecognitionErrorEvent.message",
    "SpeechRecognitionErrorEventInit.message",
    "TaskPriorityChangeEvent",
    "TaskPriorityChangeEvent.prototype",
    "TaskPriorityChangeEvent.previousPriority",
    "TaskPriorityChangeEventInit.previousPriority"
  ]);
});

test("WebAssembly errors, exception tags and payloads select page cases", () => {
  checkBrowserSelection([
    "WebAssembly.CompileError",
    "WebAssembly.CompileError.prototype",
    "WebAssembly.LinkError",
    "WebAssembly.LinkError.prototype",
    "WebAssembly.RuntimeError",
    "WebAssembly.RuntimeError.prototype",
    "WebAssembly.Tag",
    "WebAssembly.Tag.prototype",
    "WebAssembly.TagType.parameters",
    "WebAssembly.JSTag",
    "WebAssembly.Exception",
    "WebAssembly.Exception.prototype",
    "WebAssembly.Exception.is",
    "WebAssembly.Exception.getArg",
    "WebAssembly.Exception.stack",
    "WebAssembly.ExceptionOptions.traceStack"
  ]);
});

test("FileReader byte, text and event cases select page programs", () => {
  checkBrowserSelection([
    "FileReader",
    "FileReader.prototype",
    "FileReader.EMPTY",
    "FileReader.LOADING",
    "FileReader.DONE",
    "FileReader.readyState",
    "FileReader.result",
    "FileReader.error",
    "FileReader.abort",
    "FileReader.addEventListener",
    "FileReader.removeEventListener",
    "FileReader.onloadstart",
    "FileReaderEventMap.loadstart",
    "FileReader.onprogress",
    "FileReaderEventMap.progress",
    "FileReader.onload",
    "FileReaderEventMap.load",
    "FileReader.onloadend",
    "FileReaderEventMap.loadend",
    "FileReader.onabort",
    "FileReaderEventMap.abort",
    "FileReader.readAsArrayBuffer",
    "FileReader.readAsBinaryString",
    "FileReader.readAsDataURL",
    "FileReader.readAsText",
    "FileReader.onerror",
    "FileReaderEventMap.error"
  ]);
});

test("performance observers select independent page programs", () => {
  checkBrowserSelection([
    "PerformanceObserver",
    "PerformanceObserver.prototype",
    "PerformanceObserver.observe",
    "PerformanceObserver.disconnect",
    "PerformanceObserver.takeRecords",
    "PerformanceObserver.supportedEntryTypes",
    "PerformanceObserverEntryList",
    "PerformanceObserverEntryList.prototype",
    "PerformanceObserverEntryList.getEntries",
    "PerformanceObserverEntryList.getEntriesByName",
    "PerformanceObserverEntryList.getEntriesByType",
    "PerformanceObserverInit.buffered",
    "PerformanceObserverInit.entryTypes",
    "PerformanceObserverInit.type"
  ]);
});

test("WebRTC signaling values select separate browser programs", () => {
  checkBrowserSelection([
    "RTCIceCandidate",
    "RTCIceCandidate.prototype",
    "RTCIceCandidate.candidate",
    "RTCIceCandidate.sdpMid",
    "RTCIceCandidate.sdpMLineIndex",
    "RTCIceCandidate.usernameFragment",
    "RTCIceCandidate.address",
    "RTCIceCandidate.component",
    "RTCIceCandidate.foundation",
    "RTCIceCandidate.port",
    "RTCIceCandidate.priority",
    "RTCIceCandidate.protocol",
    "RTCIceCandidate.relatedAddress",
    "RTCIceCandidate.relatedPort",
    "RTCIceCandidate.tcpType",
    "RTCIceCandidate.type",
    "RTCIceCandidate.toJSON",
    "RTCIceCandidateInit.candidate",
    "RTCIceCandidateInit.sdpMid",
    "RTCIceCandidateInit.sdpMLineIndex",
    "RTCIceCandidateInit.usernameFragment",
    "RTCPeerConnectionIceEvent",
    "RTCPeerConnectionIceEvent.prototype",
    "RTCPeerConnectionIceEvent.candidate",
    "RTCPeerConnectionIceEventInit.candidate",
    "RTCSessionDescription",
    "RTCSessionDescription.prototype",
    "RTCSessionDescription.type",
    "RTCSessionDescription.sdp",
    "RTCSessionDescription.toJSON",
    "RTCSessionDescriptionInit.sdp",
    "RTCSessionDescriptionInit.type"
  ]);
});

test("WebRTC exceptions and error events use browser observations", () => {
  checkBrowserSelection([
    "RTCError",
    "RTCError.prototype",
    "RTCError.errorDetail",
    "RTCError.receivedAlert",
    "RTCError.sctpCauseCode",
    "RTCError.sdpLineNumber",
    "RTCError.sentAlert",
    "RTCErrorInit.errorDetail",
    "RTCErrorInit.httpRequestStatusCode",
    "RTCErrorInit.receivedAlert",
    "RTCErrorInit.sctpCauseCode",
    "RTCErrorInit.sdpLineNumber",
    "RTCErrorInit.sentAlert",
    "RTCErrorEvent",
    "RTCErrorEvent.prototype",
    "RTCErrorEvent.error",
    "RTCErrorEventInit.error"
  ]);
});

test("frame state and listener lifetimes select independent page programs", () => {
  const programs = checkBrowserSelection([
    "navigation",
    "Window.navigation",
    "Navigation.canGoBack",
    "Navigation.canGoForward",
    "WindowLocalStorage.localStorage",
    "WindowSessionStorage.sessionStorage",
    "StorageEvent.storageArea",
    "Navigation.onnavigate",
    "NavigationEventMap.navigate",
    "Navigation.removeEventListener",
    "HTMLMediaElement.onencrypted",
    "HTMLVideoElementEventMap.enterpictureinpicture",
    "Performance.onresourcetimingbufferfull",
    "Performance.addEventListener"
  ]);
  for (const probe of programs.slice(4, 6)) {
    assert.match(probe.source, /setAttribute\('sandbox',''\)/);
  }
  assert.match(programs[8].source, /once:true/);
  assert.match(programs[9].source, /removeEventListener/);
});

test("window constructors, current context and sandboxed dialog methods select Chromium", () => {
  const probes = checkBrowserSelection([
    "Image",
    "Option",
    "opener",
    "open",
    "Window.alert",
    "Window.confirm",
    "Window.prompt",
    "Window.stop",
    "stop"
  ]);
  assert.match(probes[0].source, /new window.Image/);
  assert.match(probes[1].source, /defaultSelected/);
  assert.match(probes[3].source, /_self/);
  for (const probe of probes.slice(4, 7)) {
    assert.match(probe.source, /sandbox/);
    assert.doesNotMatch(probe.source, /allow-modals/);
  }
});

test("Sanitizer configuration is checked through both get() and parsed markup", () => {
  const probes = checkBrowserSelection([
    "Sanitizer",
    "Sanitizer.get",
    "SanitizerConfig.elements",
    "SanitizerConfig.removeElements",
    "SanitizerConfig.attributes",
    "SanitizerConfig.removeAttributes",
    "SanitizerConfig.comments",
    "SanitizerElementNamespace.name",
    "SanitizerElementNamespace.namespace",
    "SanitizerAttributeNamespace.name",
    "SanitizerAttributeNamespace.namespace"
  ]);
  for (const probe of probes.slice(2, 7)) {
    assert.match(probe.source, /setHTMLUnsafe/);
    assert.match(probe.source, /s\.get\(\)/);
    assert.match(probe.source, /el\.innerHTML/);
  }
  for (const probe of probes.slice(7)) {
    assert.match(probe.source, /changed/);
  }
});

test("SVG link, script and style properties reflect changes in both directions", () => {
  const probes = checkBrowserSelection([
    "SVGAElement.download",
    "SVGAElement.hreflang",
    "SVGAElement.ping",
    "SVGAElement.referrerPolicy",
    "SVGAElement.rel",
    "SVGAElement.type",
    "SVGScriptElement.type",
    "SVGStyleElement.type",
    "SVGStyleElement.media",
    "SVGStyleElement.title"
  ]);
  for (const probe of probes) {
    assert.match(probe.source, /createElementNS/);
    assert.match(probe.source, /getAttribute.*removeAttribute.*setAttribute/s);
  }
});

test("WebSocket failures compare event delivery and connection states with Chromium", () => {
  const probes = checkBrowserSelection(
    [
      "url",
      "readyState",
      "protocol",
      "extensions",
      "send",
      "onerror",
      "onclose",
      "addEventListener",
      "removeEventListener"
    ].map((name) => "WebSocket." + name)
  );
  for (const probe of probes) {
    assert.match(probe.source, /127\.0\.0\.1:0\//);
    assert.match(probe.source, /await new Promise/);
  }
  assert.match(probes[4].source, /s.send/);
  assert.match(probes[8].source, /removeEventListener/);
});

test("WebSocket payloads, closing and typed events select independent browser cases", () => {
  const probes = checkBrowserSelection([
    "WebSocket.binaryType",
    "WebSocket.bufferedAmount",
    "WebSocket.close",
    "WebSocket.onopen",
    "WebSocket.onmessage",
    "WebSocketEventMap.close",
    "WebSocketEventMap.error",
    "WebSocketEventMap.open",
    "WebSocketEventMap.message"
  ]);
  assert.match(probes[0].source, /invalid/);
  assert.match(probes[1].source, /subarray/);
  assert.match(probes[2].source, /repeat\(62\)/);
  for (const probe of probes.slice(5)) {
    assert.match(probe.source, /e.target===s/);
  }
});

test("bitmap option conversion, touch capacity and global fetch select Chromium", () => {
  const programs = checkBrowserSelection([
    "Navigator.maxTouchPoints",
    "ImageBitmapOptions.colorSpaceConversion",
    "ImageBitmapOptions.premultiplyAlpha",
    "fetch"
  ]);
  assert.match(programs[0].source, /contentWindow/);
  for (const program of programs.slice(1, 3)) {
    assert.match(program.source, /getImageData/);
    assert.match(program.source, /invalid/);
  }
  assert.match(programs[3].source, /controller.abort/);
});

test("request copies, settings and body transfers select Chromium", () => {
  const programs = checkBrowserSelection([
    "Request",
    "Request.prototype",
    "Request.url",
    "Request.destination",
    ...[
      "cache",
      "credentials",
      "integrity",
      "keepalive",
      "method",
      "mode",
      "redirect",
      "referrer",
      "referrerPolicy"
    ].flatMap((key) => ["Request." + key, "RequestInit." + key]),
    "Request.headers",
    "RequestInit.headers",
    "Request.signal",
    "RequestInit.signal",
    "Request.clone",
    "RequestInit.body",
    "RequestInit.priority"
  ]);
  assert.match(programs[0].source, /await fetch/);
  assert.match(programs[26].source, /bodyUsed/);
  assert.match(programs[27].source, /arrayBuffer/);
  assert.match(programs[25].source, /abort\('done'\)/);
});

test("canvas corners compare path geometry and errors with Chromium", () => {
  const [arc, rect] = checkBrowserSelection([
    "CanvasPath.arcTo",
    "CanvasPath.roundRect"
  ]);
  assert.match(arc.source, /path.arcTo/);
  assert.match(arc.source, /isPointInStroke/);
  assert.match(rect.source, /path.roundRect/);
  assert.match(rect.source, /isPointInPath/);
});

test("canvas transfers and detached bitmap dimensions select Chromium", () => {
  const programs = checkBrowserSelection([
    "OffscreenCanvas.getContext",
    "OffscreenCanvas.transferToImageBitmap",
    "OffscreenCanvas.width",
    "OffscreenCanvas.height",
    "OffscreenCanvasRenderingContext2D.canvas",
    "ImageBitmapRenderingContext.canvas",
    "ImageBitmapRenderingContext.transferFromImageBitmap",
    "ImageBitmap.close",
    "ImageBitmap.width",
    "ImageBitmap.height",
    "createImageBitmap",
    "ImageData",
    "ImageData.prototype",
    "Path2D",
    "Path2D.prototype",
    "Path2D.addPath",
    "CanvasText.fillText",
    "CanvasText.strokeText"
  ]);
  assert.match(programs[6].source, /transferFromImageBitmap\(null\)/);
  assert.match(programs[10].source, /await createImageBitmap/);
});

test("offline destination nodes expose channel settings and context identity", () => {
  checkBrowserSelection([
    "AudioNode",
    "AudioNode.prototype",
    "AudioNode.channelCount",
    "AudioNode.channelCountMode",
    "AudioNode.channelInterpretation",
    "AudioNode.context",
    "AudioNode.numberOfInputs",
    "AudioNode.numberOfOutputs"
  ]);
});

test("canvas focus and text bounds run in Chromium", () => {
  checkBrowserSelection([
    "CanvasUserInterface.drawFocusIfNeeded",
    "TextMetrics.actualBoundingBoxAscent",
    "TextMetrics.actualBoundingBoxDescent",
    "TextMetrics.actualBoundingBoxLeft",
    "TextMetrics.actualBoundingBoxRight",
    "TextMetrics.fontBoundingBoxAscent",
    "TextMetrics.fontBoundingBoxDescent",
    "TextMetrics.alphabeticBaseline",
    "TextMetrics.hangingBaseline",
    "TextMetrics.ideographicBaseline"
  ]);
});

test("offscreen canvas handlers, inherited events and storage checks use Chromium", () => {
  checkBrowserSelection([
    "StorageEventInit.storageArea",
    "OffscreenCanvas.oncontextlost",
    "OffscreenCanvasEventMap.contextlost",
    "OffscreenCanvas.oncontextrestored",
    "OffscreenCanvasEventMap.contextrestored",
    "OffscreenCanvas.addEventListener",
    "OffscreenCanvas.removeEventListener",
    "OffscreenCanvas",
    "OffscreenCanvas.prototype"
  ]);
});

test("canvas objects expose their own interfaces and reject direct construction", () => {
  checkBrowserSelection([
    "CanvasRenderingContext2D",
    "CanvasRenderingContext2D.prototype",
    "OffscreenCanvasRenderingContext2D",
    "OffscreenCanvasRenderingContext2D.prototype",
    "ImageBitmapRenderingContext",
    "ImageBitmapRenderingContext.prototype",
    "ImageBitmap",
    "ImageBitmap.prototype",
    "TextMetrics",
    "TextMetrics.prototype"
  ]);
});

test("bitmap resize and orientation cases compare pixels and promise failures", () => {
  const cases = checkBrowserSelection([
    "ImageBitmapOptions.resizeWidth",
    "ImageBitmapOptions.resizeHeight",
    "ImageBitmapOptions.imageOrientation",
    "ImageBitmapOptions.resizeQuality"
  ]);
  assert.match(cases[0].source, /Reflect.apply/);
  assert.match(cases[2].source, /flipY/);
  assert.match(cases[3].source, /getImageData/);
});

test("WebSocket construction errors and state constants use browser observations", () => {
  checkBrowserSelection([
    "WebSocket",
    "WebSocket.prototype",
    "WebSocket.CONNECTING",
    "WebSocket.OPEN",
    "WebSocket.CLOSING",
    "WebSocket.CLOSED"
  ]);
});

test("XMLHttpRequest checks cover each inventory member in a fresh browser program", () => {
  const inventory = JSON.parse(
    fs.readFileSync(new URL("inventory.json", import.meta.url), "utf8")
  );
  const names = inventory.features
    .map(({ id }: { id: string }) => id)
    .filter((id: string) => id.startsWith("library/XMLHttpRequest"));
  const selected = new Set<string>(names.map((id: string) => `api/run-${id.slice(8)}`));
  const { programs } = libraryProbes(1, selected);
  assert.equal(programs.length, 51);
  assert.deepEqual(programs.map((p) => p.feature).sort(), names.sort());
  for (const program of programs) {
    assert.ok(program.browser);
    assert.match(program.source, /new X\(\)/);
    assert.doesNotMatch(program.source, /https?:\/\//);
  }
  const source = (key: string) =>
    programs.find((p) => p.feature === `library/XMLHttpRequest${key}`)!.source;
  assert.match(source(".responseXML"), /documentElement/);
  assert.match(source(".readyState"), /await done/);
  assert.match(source(".abort"), /x.send\(\);x.abort\(\)/);
  assert.match(source("EventTargetEventMap.timeout"), /once:true/);
  assert.match(source("Upload.removeEventListener"), /removeEventListener/);
});

test("Navigator realms, activation and viewer lists use separate browser programs", () => {
  const inventory = JSON.parse(
    fs.readFileSync(new URL("inventory.json", import.meta.url), "utf8")
  );
  const names: string[] = inventory.features
    .map(({ id }: { id: string }) => id.slice(8))
    .filter((name: string) =>
      /^(Navigator(?:\.prototype|\.userActivation|\.doNotTrack)?$|Navigator(ID|Language|AutomationInformation|Cookies|OnLine|ConcurrentHardware|Plugins)\.|(UserActivation|PluginArray|MimeTypeArray)(\.|$))/.test(
        name
      )
    );
  const selected = new Set(
    names.map((key) => `api/run-${key.replace("[Symbol.iterator]", "Symbol.iterator")}`)
  );
  const { programs } = libraryProbes(1, selected);
  assert.equal(programs.length, 40);
  assert.deepEqual(
    programs.map((p) => p.feature).sort(),
    names.map((n) => `library/${n}`).sort()
  );
  for (const program of programs) {
    assert.ok(program.browser);
    assert.match(program.source, /contentWindow/);
  }
  const source = (key: string) =>
    programs.find((p) => p.feature === `library/${key}`)!.source;
  assert.match(source("NavigatorLanguage.languages"), /Object.isFrozen/);
  assert.match(source("UserActivation.isActive"), /button.click/);
  assert.match(source("PluginArray.namedItem"), /toString/);
  assert.match(source("MimeTypeArray.[Symbol.iterator]"), /next\(\).done/);
});

test("navigation timing covers both clocks, loaded frames and the resource prototype", () => {
  const inventory = JSON.parse(
    fs.readFileSync(new URL("inventory.json", import.meta.url), "utf8")
  );
  const names: string[] = inventory.features
    .map(({ id }: { id: string }) => id)
    .filter((id: string) =>
      /^library\/Performance(?:(?:Timing|Navigation|ResourceTiming|ServerTiming|NavigationTiming)(?:\.|$)|\.(?:timing|navigation)$)/.test(
        id
      )
    );
  const selected = new Set(names.map((id) => `api/run-${id.slice(8)}`));
  const { programs } = libraryProbes(1, selected);
  assert.equal(programs.length, 76);
  assert.deepEqual(programs.map((p) => p.feature).sort(), names.sort());
  for (const program of programs) {
    assert.ok(program.browser);
  }
  const source = (key: string) =>
    programs.find((p) => p.feature === `library/Performance${key}`)!.source;
  assert.match(source("Timing.navigationStart"), /new window.PerformanceMark/);
  assert.match(source("Timing.redirectStart"), /p.measure/);
  assert.match(source("Timing.loadEventEnd"), /DOMContentLoaded/);
  assert.match(source("NavigationTiming.domInteractive"), /await ready/);
  assert.match(source("ServerTiming.duration"), /read.call/);
  assert.match(source("ResourceTiming.toJSON"), /serialize.call/);
  assert.match(source("Navigation.TYPE_RESERVED"), /Reflect.set/);
});

test("each WebGL entry has a browser program, including object and draw operations", () => {
  const { features } = JSON.parse(
    fs.readFileSync(new URL("inventory.json", import.meta.url), "utf8")
  );
  const programs = new Map(libraryProbes(Infinity).programs.map((p) => [p.feature, p]));
  for (const { id } of features) {
    if (id.startsWith("library/WebGL")) {
      assert.ok(programs.get(id)?.browser, id);
    }
  }
  const source = (feature: string) => programs.get("library/WebGL" + feature)!.source;
  assert.match(source("Buffer.prototype"), /Object.getPrototypeOf\(a\)/);
  assert.match(source("RenderingContextBase.drawArrays"), /gl\.readPixels/);
  assert.match(source("2RenderingContextBase.getBufferSubData"), /values\.join/);
  assert.match(source("ContextAttributes.powerPreference"), /low-power/);
});

test("WebGL rendering checks exercise the drawing buffer on a real page", () => {
  const names = [
    "WebGLRenderingContextBase.canvas",
    "WebGLRenderingContextBase.scissor",
    "WebGLRenderingContextBase.drawingBufferWidth",
    "WebGLRenderingContextOverloads.readPixels",
    "WebGL2RenderingContextOverloads.readPixels",
    "WebGLContextAttributes.premultipliedAlpha"
  ];
  const { programs } = libraryProbes(
    1,
    new Set(names.map((name) => `api/run-${name}`))
  );
  assert.deepEqual(
    programs.map((p) => p.feature).sort(),
    names.map((n) => `library/${n}`).sort()
  );
  for (const program of programs) {
    assert.ok(program.browser);
    assert.match(program.source, /\.getContext\('webgl2?'/);
    assert.equal(program.expected, undefined);
  }
  const source = (name: string) =>
    programs.find((p) => p.feature === `library/${name}`)!.source;
  assert.match(source("WebGLRenderingContextBase.scissor"), /gl\.readPixels/);
  assert.match(
    source("WebGLRenderingContextOverloads.readPixels"),
    /INVALID_OPERATION/
  );
  assert.match(source("WebGL2RenderingContextOverloads.readPixels"), /buf,3\)/);
  assert.match(source("WebGLContextAttributes.premultipliedAlpha"), /ctx\.drawImage/);
});

test("WebGL keeps independent front and back stencil state", () => {
  const members = ["stencilFuncSeparate", "stencilOpSeparate", "stencilMaskSeparate"];
  const { programs } = libraryProbes(
    1,
    new Set(members.map((k) => `api/run-WebGLRenderingContextBase.${k}`))
  );
  assert.equal(programs.length, 3);
  for (const program of programs) {
    assert.ok(program.browser);
    assert.match(program.source, /gl\.STENCIL_BACK_/);
    assert.match(program.source, /gl\.FRONT/);
    assert.match(program.source, /gl\.BACK/);
  }
});

test("WebGL shader precision checks use values returned by the driver", () => {
  const names = [
    "WebGLRenderingContextBase.getShaderPrecisionFormat",
    "WebGLShaderPrecisionFormat",
    ...["prototype", "rangeMin", "rangeMax", "precision"].map(
      (name) => "WebGLShaderPrecisionFormat." + name
    )
  ];
  const { programs } = libraryProbes(
    1,
    new Set(names.map((name) => `api/run-${name}`))
  );
  assert.deepEqual(
    programs.map((p) => p.feature).sort(),
    names.map((name) => `library/${name}`).sort()
  );
  for (const p of programs) {
    assert.ok(p.browser);
    assert.equal(p.expected, undefined);
    assert.match(p.source, /gl\.getShaderPrecisionFormat\(/);
  }
});

test("animations and font loading compare distinct browser observations", () => {
  const names = [
    "Animation.commitStyles",
    "KeyframeEffect.setKeyframes",
    "OptionalEffectTiming.direction",
    "ComputedEffectTiming.progress",
    "FontFace.loaded",
    "FontFaceDescriptors.weight",
    "FontFaceSet.load",
    "FontFaceSetLoadEventInit.fontfaces"
  ];
  const ids = new Set(names.map((name) => `api/run-${name}`));
  const { programs } = libraryProbes(1, ids);
  assert.equal(programs.length, ids.size);
  for (const program of programs) {
    assert.ok(ids.delete(`api/${program.id}`));
    assert.equal(program.feature, `library/${program.id.slice(4)}`);
    assert.ok(program.browser);
    assert.equal(program.expected, undefined);
    assert.match(program.source, /print\(/);
  }
});

test("offline audio graphs compare rendered samples and scheduled events", () => {
  const programs = checkBrowserSelection([
    "AudioNode.connect",
    "AudioNode.disconnect",
    "AudioParam.linearRampToValueAtTime",
    "AudioParam.cancelAndHoldAtTime",
    "AudioScheduledSourceNode.onended",
    "AudioScheduledSourceNodeEventMap.ended",
    "AudioBufferSourceNode.start",
    "PeriodicWaveConstraints.disableNormalization"
  ]);
  for (const program of programs) {
    assert.match(program.source, /new window\.OfflineAudioContext/);
    assert.match(program.source, /await c\.startRendering\(\)/);
    assert.match(
      program.source,
      /n\.connect\(c\.destination\)|gain\.connect\(c\.destination\)/
    );
    assert.match(program.source, /await done|b\.getChannelData\(0\)/);
    assert.equal(program.expected, undefined);
  }
});

test("WebGL extension comparisons use actual context state and compressed uploads", () => {
  const programs = checkBrowserSelection([
    "WEBGL_draw_buffers.drawBuffersWEBGL",
    "WEBGL_compressed_texture_astc.COMPRESSED_RGBA_ASTC_5x4_KHR",
    "WEBGL_compressed_texture_etc.COMPRESSED_R11_EAC",
    "OES_vertex_array_object.bindVertexArrayOES",
    "OVR_multiview2.framebufferTextureMultiviewOVR",
    "OES_draw_buffers_indexed.colorMaskiOES"
  ]);
  for (const p of programs) {
    assert.match(p.source, /gl\.getExtension\(/);
    assert.equal(p.expected, undefined);
  }
  assert.match(programs[1].source, /value,5,4,0,new Uint8Array\(16\)/);
  assert.match(programs[2].source, /value,4,4,0,new Uint8Array\(7\)/);
  assert.match(programs[4].source, /getContext\('webgl2'\)/);
});

test("media streams use canvas tracks and compare lifecycle and constraint behavior", () => {
  const programs = checkBrowserSelection([
    "HTMLCanvasElement.captureStream",
    "MediaStream.clone",
    "MediaStreamTrack.applyConstraints",
    "MediaTrackConstraintSet.width",
    "MediaRecorder.state",
    "MediaRecorderEventMap.dataavailable"
  ]);
  for (const p of programs) {
    assert.match(p.source, /canvas\.captureStream\(12\)/);
    assert.doesNotMatch(p.source, /getUserMedia|getDisplayMedia/);
    assert.equal(p.expected, undefined);
  }
  assert.match(programs[2].source, /await t\.applyConstraints/);
  assert.match(programs[4].source, /r\.pause\(\).*r\.resume\(\).*r\.stop\(\)/);
});

test("local WebRTC comparisons close peers and avoid starting ICE gathering", () => {
  const names = [
    "RTCPeerConnection.createOffer",
    "RTCDataChannel.send",
    "RTCRtpSender.replaceTrack",
    "RTCRtpTransceiver.setCodecPreferences",
    "RTCTrackEvent.receiver",
    "RTCPeerConnectionEventMap.track"
  ];
  const { programs } = libraryProbes(
    1,
    new Set(names.map((name) => `api/run-${name}`))
  );
  assert.equal(programs.length, names.length);
  for (const p of programs) {
    assert.ok(p.browser);
    assert.match(p.source, /new window\.RTCPeerConnection\(\{iceServers:\[\]\}\)/);
    assert.match(p.source, /pc\.close\(\);\s*}$/);
    assert.doesNotMatch(p.source, /setLocalDescription|getUserMedia/);
    assert.equal(p.expected, undefined);
  }
});

test("WebCodecs compares plane data, copy layout and ownership transfer", () => {
  const programs = checkBrowserSelection([
    "AudioDataInit.transfer",
    "AudioDataCopyToOptions.planeIndex",
    "EncodedAudioChunkInit.transfer",
    "VideoFrameCopyToOptions.layout",
    "PlaneLayout.stride",
    "VideoFrameBufferInit.visibleRect"
  ]);
  for (const p of programs) {
    assert.match(p.source, /\.copyTo\(/);
    assert.match(p.source, /out\.join\(\)/);
    assert.equal(p.expected, undefined);
  }
  assert.match(programs[0].source, /bytes\.byteLength/);
  assert.match(programs[4].source, /layout\[0\]\.stride/);
});

test("SVG geometry and speech synthesis use live document and utterance state", () => {
  const [box, speech] = checkBrowserSelection([
    "SVGGraphicsElement.getBBox",
    "SpeechSynthesis.speak"
  ]);
  assert.match(box.source, /document\.body\.appendChild\(svg\)/);
  assert.match(box.source, /box\.width,n\.getBBox\(\)\.width/);
  assert.match(speech.source, /s\.speak\(u\).*s\.cancel\(\)/);
  assert.equal(box.expected, undefined);
  assert.equal(speech.expected, undefined);
});

test("MediaSource comparisons open a buffer and release its object URL", () => {
  const programs = checkBrowserSelection([
    "MediaSource.addSourceBuffer",
    "SourceBufferList.length",
    "SourceBuffer.appendBuffer",
    "SourceBuffer.remove"
  ]);
  for (const p of programs) {
    assert.match(p.source, /await opened;.*m\.addSourceBuffer\(/);
    assert.match(p.source, /finally\{.*window\.URL\.revokeObjectURL\(url\)/);
    assert.equal(p.expected, undefined);
  }
  assert.match(programs[2].source, /b\.appendBuffer\(.*await done/);
  assert.match(programs[3].source, /b\.remove\(1,2\).*await done/);
});

test("WebAssembly compiles and runs the imported function from bytes and streams", () => {
  const programs = checkBrowserSelection([
    "WebAssembly.compile",
    "WebAssembly.instantiate",
    "WebAssembly.compileStreaming",
    "WebAssembly.instantiateStreaming"
  ]);
  for (const [index, p] of programs.entries()) {
    assert.match(p.source, /0,97,115,109,1,0,0,0/);
    assert.match(p.source, /step\(41\),step\(-3\)/);
    assert.equal(p.source.includes("application/wasm"), index >= 2);
    assert.equal(p.expected, undefined);
  }
});

test("key ranges keep copied dates and compare nested keys", () => {
  const [includes, only, upper] = checkBrowserSelection([
    "IDBKeyRange.includes",
    "IDBKeyRange.only",
    "IDBKeyRange.upper"
  ]);
  assert.match(includes.source, /a\.includes\(\['a',2\]\)/);
  assert.match(only.source, /k\.only\(x\).*x\.setTime/);
  assert.match(upper.source, /k\.upperBound\(d\).*d\.setTime/);
});

test("media fixtures compare metadata and disable remote playback before prompting", () => {
  const [art, position, prompt, track] = checkBrowserSelection([
    "MediaMetadata.artwork",
    "MediaPositionState.position",
    "RemotePlayback.prompt",
    "TextTrackListEventMap.addtrack"
  ]);
  assert.match(art.source, /Object\.isFrozen\(data\.artwork\)/);
  assert.match(position.source, /state\.position=11/);
  assert.match(prompt.source, /disableRemotePlayback=true;.*await r\.prompt\(\)/);
  assert.match(track.source, /e\.track===track/);
});

test("URLPattern cases exercise matching, relative resolution and component captures", () => {
  const [match, base, path] = checkBrowserSelection([
    "URLPattern.exec",
    "URLPatternInit.baseURL",
    "URLPatternResult.pathname"
  ]);
  assert.match(match.source, /hit\.pathname\.groups\.id/);
  assert.match(base.source, /baseURL:.*pathname:'item\/:id'/);
  assert.match(path.source, /result\.pathname\.groups/);
});

test("stream probes compare actual reads, buffer ownership, backpressure and transforms", () => {
  const programs = checkBrowserSelection([
    "ReadableStream.tee",
    "ReadableStreamBYOBReader.read",
    "WritableStreamDefaultWriter.ready",
    "Transformer.transform",
    "DecompressionStream"
  ]);
  for (const p of programs) {
    assert.match(p.source, /await /);
    assert.equal(p.expected, undefined);
  }
  assert.match(programs[0].source, /s\.tee\(\)/);
  assert.match(programs[1].source, /a\.byteLength,first\.value/);
  assert.match(programs[2].source, /await next/);
  assert.match(programs[3].source, /c\.enqueue\(value\*3\)/);
  assert.match(programs[4].source, /deflate-raw/);
});

test("layout comparisons wait for the observed element's geometry", () => {
  const [intersection, size] = checkBrowserSelection([
    "IntersectionObserverEntry.intersectionRatio",
    "ResizeObserverSize.inlineSize"
  ]);
  for (const p of [intersection, size]) {
    assert.match(p.source, /o\.observe\(target/);
    assert.match(p.source, /o\.disconnect\(\);resolve\(entries\[0\]\)/);
    assert.equal(p.expected, undefined);
  }
  assert.match(
    intersection.source,
    /e\.intersectionRect\.width\/e\.boundingClientRect\.width/
  );
  assert.match(size.source, /e\.borderBoxSize\[0\]\.inlineSize/);
});

test("scheduler probes exercise the bare global, scope and cancellation", () => {
  const [binding, scope, signal] = checkBrowserSelection([
    "scheduler",
    "WindowOrWorkerGlobalScope.scheduler",
    "SchedulerPostTaskOptions.signal"
  ]);
  assert.match(binding.source, /window\.scheduler===scheduler/);
  assert.match(scope.source, /scope\.scheduler instanceof window\.Scheduler/);
  assert.match(signal.source, /a\.abort\('stop'\).*await p/);
});
test("audio sources use local tracks and close the context", () => {
  const cases = checkBrowserSelection([
    "AudioContext.createMediaStreamSource",
    "MediaStreamAudioDestinationNode.stream",
    "MediaStreamAudioSourceNode.mediaStream"
  ]);
  for (const p of cases) {
    assert.match(p.source, /c\.createMediaStreamDestination\(\)/);
    assert.match(p.source, /track\.stop\(\).*await c\.close\(\)/);
    assert.doesNotMatch(p.source, /getUserMedia/);
  }
});
test("document probes inspect active transitions, ranges and parsed markup", () => {
  const [css, view, registry, sanitizer] = checkBrowserSelection([
    "CSSTransition.transitionProperty",
    "ViewTransition.skipTransition",
    "HighlightRegistry.forEach",
    "Sanitizer.removeElement"
  ]);
  assert.match(css.source, /el\.getAnimations\(\)/);
  assert.match(view.source, /t\.skipTransition\(\).*await t\.ready/);
  assert.match(registry.source, /document\.createRange\(\).*registry\.forEach/);
  assert.match(
    sanitizer.source,
    /el\.setHTMLUnsafe.*s\.removeElement.*el\.setHTMLUnsafe/
  );
});

test("canvas comparisons sample rendered pixels and encoded image data", () => {
  const [linear, pattern, blob, quality] = checkBrowserSelection([
    "CanvasFillStrokeStyles.createLinearGradient",
    "CanvasPattern.setTransform",
    "HTMLCanvasElement.toBlob",
    "ImageEncodeOptions.quality"
  ]);
  assert.match(linear.source, /getImageData.*createLinearGradient.*pixel\(1,1\)/);
  assert.match(pattern.source, /setTransform\(\{e:1\}\).*pixel\(0,1\)/);
  assert.match(blob.source, /canvas\.toBlob.*arrayBuffer/);
  assert.match(quality.source, /quality:0\.1.*quality=1.*a\.size<b\.size/);
});
test("timeline ranges and element relationships use live document nodes", () => {
  const [view, range, labels, shadow] = checkBrowserSelection([
    "ViewTimeline.startOffset",
    "KeyframeAnimationOptions.rangeStart",
    "ARIAMixin.ariaLabelledByElements",
    "GetHTMLOptions.shadowRoots"
  ]);
  assert.match(view.source, /requestAnimationFrame.*t\.startOffset/);
  assert.match(range.source, /subject\.animate.*Reflect\.get\(a,'rangeStart'\)/);
  assert.match(labels.source, /aria-labelledby.*refs\[0\]===b/);
  assert.match(shadow.source, /attachShadow.*shadowRoots:\[root\].*getHTML/);
});
test("plugin and permission cases query browser objects before use", () => {
  const [plugin, permission, location] = checkBrowserSelection([
    "Plugin.item",
    "Permissions.query",
    "Geolocation.getCurrentPosition"
  ]);
  assert.match(plugin.source, /navigator\.plugins.*p\.item\(0\)/);
  assert.match(permission.source, /p\.query\(\{name:'geolocation'\}\)/);
  assert.match(
    location.source,
    /s\.state!=='denied'.*throw Error.*g\.getCurrentPosition/
  );
});
test("media constraints exercise live tracks and stop them after use", () => {
  const cases = checkBrowserSelection([
    "ConstrainDoubleRange.exact",
    "MediaTrackConstraintSet.sampleRate",
    "OverconstrainedError.constraint"
  ]);
  for (const p of cases) {
    assert.match(p.source, /applyConstraints.*finally\{t\.stop\(\)/);
    assert.doesNotMatch(p.source, /getUserMedia/);
    assert.equal(p.expected, undefined);
  }
  assert.match(cases[1].source, /createMediaStreamDestination.*context\.close/);
});
test("media capability queries exercise codecs and dictionary conversion", () => {
  const [encode, width, keys] = checkBrowserSelection([
    "MediaCapabilities.encodingInfo",
    "VideoConfiguration.width",
    "MediaCapabilitiesKeySystemConfiguration.keySystem"
  ]);
  assert.match(encode.source, /encodingInfo.*webrtc.*audio\/opus/);
  assert.match(width.source, /decodingInfo.*get width\(\).*read=true.*320/);
  assert.match(keys.source, /decodingInfo.*get keySystem\(\).*org.w3.clearkey/);
});
test("notification dispatch stays inside the denied document", () => {
  const cases = checkBrowserSelection([
    "Notification.close",
    "NotificationOptions.data",
    "Notification.onclick",
    "NotificationEventMap.error"
  ]);
  for (const p of cases) {
    assert.match(
      p.source,
      /permission!=='denied'.*throw Error.*new window.Notification/
    );
    assert.doesNotMatch(p.source, /requestPermission/);
  }
  assert.match(cases[2].source, /onclick=.*dispatchEvent.*onclick=null.*dispatchEvent/);
});

test("reporting observers receive and filter actual permissions policy violations", () => {
  const cases = checkBrowserSelection([
    "ReportingObserverOptions.buffered",
    "ReportingObserverOptions.types",
    "Report.type"
  ]);
  for (const p of cases) {
    assert.match(
      p.source,
      /fullscreen 'none'.*requestFullscreen.*takeRecords.*finally.*disconnect.*frame.remove/s
    );
  }
});

test("Web Crypto probes compare independent Node results without fixed key material", () => {
  const ids = [
    "SubtleCrypto.digest",
    "SubtleCrypto.decrypt",
    "SubtleCrypto.unwrapKey",
    "EcdhKeyDeriveParams.public",
    "JsonWebKey.d-roundtrip",
    "JsonWebKey.oth",
    "RsaOtherPrimesInfo.d-conversion",
    "RsaOtherPrimesInfo.r",
    "RsaOtherPrimesInfo.t"
  ];
  const { programs } = libraryProbes(1, new Set(ids.map((k) => "api/run-" + k)));
  assert.deepEqual(
    programs.map((p) => p.id),
    ids.map((k) => "run-" + k)
  );
  for (const p of programs) {
    assert.ok(!p.browser);
    assert.equal(p.expected, undefined);
    assert.match(p.source, /globalThis.crypto.subtle/);
  }
  assert.match(programs[0].source, /digest\('SHA-256'/);
  assert.match(programs[1].source, /generateKey.*encrypt.*decrypt\(algorithm/s);
  assert.match(programs[2].source, /wrapKey\(.*unwrapKey\(.*every\(/s);
  assert.match(programs[3].source, /deriveBits\(left.*deriveBits\(right/s);
  for (const [i, key] of ["oth", "d", "r", "t"].entries()) {
    const example = programs[i + 5];
    assert.equal(
      example.feature,
      key === "oth" ? "library/JsonWebKey.oth" : "library/RsaOtherPrimesInfo." + key
    );
    assert.ok(example.source.includes(`get ${key}()`));
    assert.match(
      example.source,
      /importKey\('jwk',\{kty:'oct'\}.*reads\+\+;throw marker.*importKey\('jwk',input.*error===marker,reads/s
    );
  }
  assert.equal(programs[4].feature, "library/JsonWebKey.d");
  assert.match(
    programs[4].source,
    /exportKey.*importKey.*exportKey.*JSON.stringify\(jwk.d\)===JSON.stringify\(out.d\)/s
  );
});

test("Node storage, locking, response and stream probes exercise real lifecycle changes", () => {
  const ids = [
    "Storage.removeItem",
    "LockManagerSnapshot.pending",
    "LockOptions.signal",
    "Response.json",
    "Blob.stream",
    "NewableFunction.bind"
  ];
  const { programs } = libraryProbes(1, new Set(ids.map((k) => "api/run-" + k)));
  assert.deepEqual(
    programs.map((p) => p.feature),
    ids.map((k) => "library/" + k)
  );
  for (const p of programs) {
    assert.ok(!p.browser);
    assert.equal(p.expected, undefined);
  }
  assert.match(programs[0].source, /sessionStorage.*removeItem.*finally.*clear/s);
  assert.match(
    programs[1].source,
    /manager.request.*manager.request.*query.*pending.*await queued/s
  );
  assert.match(programs[2].source, /abort\(\).*signal:c.signal/s);
  assert.match(programs[3].source, /Response.json.*await r.json.*bodyUsed/s);
  assert.match(programs[4].source, /stream\(\).*getReader.*reader.read.*releaseLock/s);
  assert.match(programs[5].source, /C.bind.*new Bound.*instanceof C/s);
});

test("stylesheet and navigation cases compare actual transformed documents and rejected promises", () => {
  const [doc, reset, back, finished] = checkBrowserSelection([
    "XSLTProcessor.transformToDocument",
    "XSLTProcessor.reset",
    "History.back",
    "NavigationResult.finished"
  ]);
  assert.match(
    doc.source,
    /importStylesheet.*setParameter.*transformToDocument.*textContent/s
  );
  assert.match(reset.source, /reset\(\).*importStylesheet.*transformToDocument/s);
  assert.match(back.source, /frame.remove\(\).*h.back\(\)/s);
  assert.match(finished.source, /navigate.*committed.*catch.*finished.*catch/s);
});

test("document probes check isolation and real form submission without opening pickers", () => {
  const [access, picker, submit, view, svg] = checkBrowserSelection([
    "Document.requestStorageAccess",
    "HTMLInputElement.showPicker",
    "HTMLFormElement.submit",
    "HTMLObjectElement.contentWindow",
    "HTMLEmbedElement.getSVGDocument"
  ]);
  assert.match(access.source, /frame.remove.*requestStorageAccess/s);
  assert.match(picker.source, /disabled=true.*showPicker/s);
  assert.match(
    submit.source,
    /method='dialog'.*dialog.show.*form.submit.*dialog.open/s
  );
  assert.match(view.source, /el.onload.*contentWindow.*w.document/s);
  assert.match(svg.source, /el.onload.*getSVGDocument.*el.remove/s);
});

test("browser console probes observe argument conversion and detached calls", () => {
  const [assertion, count, group, trace] = checkBrowserSelection([
    "console.assert",
    "console.count",
    "console.groupEnd",
    "console.trace"
  ]);
  assert.match(assertion.source, /c.assert\(true.*c.assert\(false.*reads/s);
  assert.match(count.source, /apply\(c.count.*apply\(c.count.*countReset/s);
  assert.match(group.source, /const end=c.groupEnd.*end\(\),end\(\)/s);
  assert.match(trace.source, /const trace=c.trace.*trace\('%s',label\).*reads/s);
});

test("paint observers capture real text and image presentation in a fresh document", () => {
  const [first, element, image] = checkBrowserSelection([
    "PerformancePaintTiming",
    "LargestContentfulPaint.element",
    "LargestContentfulPaint.loadTime"
  ]);
  assert.match(
    first.source,
    /new w.PerformanceObserver.*first-contentful-paint.*observe.*appendChild\(target\)/s
  );
  assert.match(
    element.source,
    /item.element===target.*getElementById\('heading'\).*textContent/s
  );
  assert.match(
    image.source,
    /data:image\/svg.*entry.loadTime<=entry.renderTime.*frame.remove/s
  );
});

test("shadow tree options and sandboxed window calls observe effects on the right document", () => {
  const [slot, ranges, prompt, open] = checkBrowserSelection([
    "AssignedNodesOptions.flatten",
    "GetComposedRangesOptions.shadowRoots",
    "prompt",
    "Window.open"
  ]);
  assert.match(slot.source, /attachShadow.*assignedNodes\(\).*flatten:true/s);
  assert.match(
    ranges.source,
    /shadowRoots:\[root\].*shadowRoots:\[\].*startContainer/s
  );
  assert.match(
    prompt.source,
    /setAttribute\('sandbox','allow-same-origin'\).*globalThis.prompt.*Reflect.apply.*f.remove/s
  );
  assert.match(open.source, /w.open\('','_self'\).*self===w/s);
});

test("Node module resolution, JSON imports and response consumption use the reference runtime", () => {
  const ids = [
    "ImportMeta.resolve",
    "ImportCallOptions.with",
    "Body.body",
    "Body.formData"
  ];
  const { programs } = libraryProbes(1, new Set(ids.map((k) => "api/run-" + k)));
  assert.deepEqual(
    programs.map((p) => p.feature),
    ids.map((k) => "library/" + k)
  );
  for (const p of programs) {
    assert.ok(!p.browser);
    assert.equal(p.expected, undefined);
  }
  assert.match(programs[0].source, /import.meta.*meta.resolve.*node:path/s);
  assert.match(
    programs[1].source,
    /get with.*await import\(url,options\).*default.amount/s
  );
  assert.match(programs[2].source, /getReader.*reader.read.*releaseLock/s);
  assert.match(programs[3].source, /await r.formData.*getAll.*await r.formData/s);
});

test("media handles come from a dedicated worker and attach to a real video element", () => {
  const [handle, proto] = checkBrowserSelection([
    "MediaSourceHandle",
    "MediaSourceHandle.prototype"
  ]);
  assert.match(
    handle.source,
    /new MediaSource.*postMessage\(h,\[h\]\).*new window.Worker.*srcObject.*terminate.*revokeObjectURL/s
  );
  assert.match(
    proto.source,
    /Object.getPrototypeOf\(h\)===window.MediaSourceHandle.prototype/
  );
});

test("sensor event dictionaries populate native motion and orientation events without hardware", () => {
  const [motion, gravity, axis, rate, orientation] = checkBrowserSelection([
    "DeviceMotionEvent",
    "DeviceMotionEventInit.accelerationIncludingGravity",
    "DeviceMotionEventAccelerationInit.z",
    "DeviceMotionEventRotationRate.beta",
    "DeviceOrientationEvent.absolute"
  ]);
  assert.match(
    motion.source,
    /createEvent\('DeviceMotionEvent'\).*seed.constructor.*new C\('devicemotion'.*dispatchEvent/s
  );
  assert.match(
    gravity.source,
    /get accelerationIncludingGravity.*count\+\+.*e.accelerationIncludingGravity!.z/s
  );
  assert.match(axis.source, /get z.*acceleration:v.*e.acceleration!.z/s);
  assert.match(rate.source, /e.rotationRate!.*v.beta/s);
  assert.match(
    orientation.source,
    /createEvent\('DeviceOrientationEvent'\).*absolute:true.*seed.absolute,e.absolute/s
  );
});

test("event constructor probes distinguish missing data, null values and invalid object types", () => {
  const [speech, pad, entry, destination] = checkBrowserSelection([
    "SpeechRecognitionEventInit.results",
    "GamepadEvent.gamepad",
    "NavigationCurrentEntryChangeEvent",
    "NavigateEventInit.destination"
  ]);
  assert.match(
    speech.source,
    /get results.*return null.*e.results===null.*results:\{\}/s
  );
  assert.match(pad.source, /e.gamepad===null.*Reflect.set.*e.gamepad===null/s);
  assert.match(
    entry.source,
    /C.prototype instanceof Event.*currententrychange.*Reflect.construct/s
  );
  assert.match(
    destination.source,
    /get destination.*reads\+\+.*Reflect.construct.*print\(reads/s
  );
});

test("canvas and lifecycle probes decode real content and confine reloads to detached frames", () => {
  const [blob, alpha, permission, reload] = checkBrowserSelection([
    "OffscreenCanvas.convertToBlob",
    "ImageBitmapRenderingContextSettings.alpha",
    "Notification.requestPermission",
    "Location.reload"
  ]);
  assert.match(
    blob.source,
    /convertToBlob.*createImageBitmap.*image.width.*image.close.*width=0.*convertToBlob/s
  );
  assert.match(
    alpha.source,
    /get alpha.*bitmaprenderer.*transferFromImageBitmap.*image.width/s
  );
  assert.match(permission.source, /await N.requestPermission.*N.permission===result/s);
  assert.match(
    reload.source,
    /frame.contentWindow.*frame.remove.*loc.reload.*frame.isConnected/s
  );
});

test("IndexedDB key ordering and opaque origin access are observed independently", () => {
  const [compare, open, remove, list] = checkBrowserSelection([
    "IDBFactory.cmp",
    "IDBFactory.open",
    "IDBFactory.deleteDatabase",
    "IDBFactory.databases"
  ]);
  assert.match(compare.source, /db.cmp\(1,new Date.*Uint8Array.*db.cmp\(NaN/s);
  assert.match(
    open.source,
    /window.origin!=='null'.*db.open\('probe',0\).*db.open\('probe',1\)/s
  );
  assert.match(
    remove.source,
    /window.origin!=='null'.*toString\(\).*db.deleteDatabase.*print\(reads/s
  );
  assert.match(list.source, /db.databases\(\).*instanceof Promise.*await pending/s);
});

test("unsupported media sources produce native errors with stable codes after a reset", () => {
  const [media, code, constant] = checkBrowserSelection([
    "MediaError",
    "MediaError.code",
    "MediaError.MEDIA_ERR_SRC_NOT_SUPPORTED"
  ]);
  assert.match(
    media.source,
    /video.onerror.*video.error.*data:text\/plain.*video.load.*NETWORK_NO_SOURCE/s
  );
  assert.match(
    code.source,
    /error.code.*removeAttribute.*video.load.*video.error===null,error.code/s
  );
  assert.match(
    constant.source,
    /error.MEDIA_ERR_SRC_NOT_SUPPORTED===window.MediaError.MEDIA_ERR_SRC_NOT_SUPPORTED.*Reflect.set/s
  );
});

test("event options and prototype accessors check native validation order and receivers", () => {
  const [options, proto] = checkBrowserSelection([
    "NavigateEventInit.canIntercept",
    "PictureInPictureEvent.prototype"
  ]);
  assert.match(
    options.source,
    /get canIntercept.*get destination.*Reflect.construct.*keys.join/s
  );
  assert.match(
    proto.source,
    /getOwnPropertyDescriptor.*pictureInPictureWindow.*Event.prototype.*descriptor.get!.call\(new Event/s
  );
});

test("resource timing probes observe the buffer and preserve unrelated marks", () => {
  const [clear, resize] = checkBrowserSelection([
    "Performance.clearResourceTimings",
    "Performance.setResourceTimingBufferSize"
  ]);
  for (const p of [clear, resize]) {
    assert.match(
      p.source,
      /127\.0\.0\.1:0\/blocked.*window.fetch\(url\).*clearTimeout/s
    );
  }
  assert.match(
    clear.source,
    /PerformanceObserver.*await request.*p.mark.*p.clearResourceTimings.*mark.name/s
  );
  assert.match(
    resize.source,
    /setResourceTimingBufferSize\(0\).*resourcetimingbufferfull.*await request.*entries\(\).length/s
  );
});

test("WebRTC statistics use live tracks and follow the negotiated transport", () => {
  const cases = checkBrowserSelection([
    "RTCTransportStats.localCertificateId",
    "RTCIceCandidatePairStats.localCandidateId",
    "RTCOutboundRtpStreamStats.framesEncoded",
    "RTCInboundRtpStreamStats.totalAudioEnergy"
  ]);
  for (const p of cases) {
    assert.match(
      p.source,
      /iceServers:\[\].*setRemoteDescription.*connectionState.*getStats\(\).*finally.*track.stop\(\).*a.close\(\).*b.close\(\)/s
    );
    assert.doesNotMatch(p.source, /getUserMedia|stun:|turn:/);
    assert.equal(p.expected, undefined);
  }
  assert.match(
    cases[0].source,
    /iceGatheringState!=='complete'\)throw Error.*return p.localDescription.*setRemoteDescription.*connectionState==='new'.*attempt<2\)continue.*throw Error/s
  );
  assert.match(cases[0].source, /localCertificateId.*stats.get\(v\)/s);
  assert.match(cases[1].source, /selectedCandidatePairId.*localCandidateId/s);
  assert.match(cases[2].source, /captureStream.*framesEncoded.*clearInterval/s);
  assert.match(
    cases[3].source,
    /createOscillator.*totalAudioEnergy.*osc.stop\(\).*ac.close\(\)/s
  );
});

test("WebRTC transport probes negotiate real local descriptions and channels", () => {
  const [cert, restart, state, remote] = checkBrowserSelection([
    "RTCPeerConnection.generateCertificate",
    "RTCOfferOptions.iceRestart",
    "RTCSctpTransport.state",
    "RTCDtlsTransport.getRemoteCertificates"
  ]);
  assert.match(
    cert.source,
    /generateCertificate.*certificates:\[cert\].*getFingerprints/s
  );
  assert.match(restart.source, /setLocalDescription.*iceRestart:true.*next.sdp/s);
  assert.match(
    state.source,
    /createDataChannel.*setRemoteDescription.*readyState.*a.sctp.*sctp.state/s
  );
  assert.match(remote.source, /getRemoteCertificates.*byteLength/s);
});

test("video presentation checks wait for actual frames and release the stream", () => {
  const cases = checkBrowserSelection([
    "HTMLVideoElement.cancelVideoFrameCallback",
    "VideoFrameCallbackMetadata.width",
    "VideoFrameCallbackMetadata.captureTime",
    "VideoPlaybackQuality.totalVideoFrames"
  ]);
  for (const p of cases) {
    assert.match(
      p.source,
      /captureStream.*cancelVideoFrameCallback.*requestVideoFrameCallback.*play\(\).*finally.*clearInterval.*stop\(\)/s
    );
  }
  assert.match(
    cases[2].source,
    /setRemoteDescription.*getReceivers.*m.captureTime!==undefined/s
  );
  assert.match(cases[3].source, /getVideoPlaybackQuality.*totalVideoFrames>=1/);
});

test("encoded frame comparisons inspect actual worker output before teardown", () => {
  const cases = checkBrowserSelection([
    "RTCEncodedAudioFrame.data",
    "RTCEncodedVideoFrame.type",
    "RTCEncodedAudioFrameMetadata.sequenceNumber",
    "RTCRtpReceiver.transform"
  ]);
  for (const p of cases) {
    assert.match(
      p.source,
      /onrtctransform.*readable.getReader.*postMessage.*RTCRtpScriptTransform.*setRemoteDescription.*getMetadata.*worker.terminate.*revokeObjectURL/s
    );
    assert.equal(p.expected, undefined);
  }
  assert.match(cases[2].source, /ontrack.*receiver.transform.*sequenceNumber/s);
});

test("WebRTC stream identifiers correspond to negotiated encodings with sent frames", () => {
  const [rid] = checkBrowserSelection(["RTCOutboundRtpStreamStats.rid"]);
  assert.match(
    rid.source,
    /sendEncodings.*setRemoteDescription.*getParameters.*sender.getStats.*framesSent>0.*e.rid===sent.*close/s
  );
});

test("secure library cases use fresh browser origins and reference observations", () => {
  const secure = libraryProbes(Infinity).programs.filter((p) => p.secureContext);
  assert.ok(secure.length >= 159);
  for (const p of secure) {
    assert.equal(p.browser, true, p.id);
    // The oracle still runs these programs. Require a real adapter before
    // accepting its observation, so a null result cannot earn coverage.
    const adapter = [
      "library/GPU.requestAdapter",
      "library/GPURequestAdapterOptions.powerPreference",
      "library/GPURequestAdapterOptions.forceFallbackAdapter"
    ].includes(p.feature);
    assert.equal(p.expected, adapter ? "false true" : undefined, p.id);
  }
});
test("IndexedDB transactions verify persisted counts after rollback and commit", () => {
  for (const key of ["abort", "commit"]) {
    const [p] = checkBrowserSelection(["IDBTransaction." + key]);
    assert.equal(p.secureContext, true);
    assert.match(
      p.source,
      /createObjectStore.*readwrite.*await done,await count\(\).*finally.*deleteDatabase/s
    );
    assert.ok(p.source.includes(`tx.${key}()`));
  }
});
test("origin private files use actual writable handles and cleanup", () => {
  const [p] = checkBrowserSelection(["FileSystemWritableFileStream.seek"]);
  assert.equal(p.secureContext, true);
  assert.match(
    p.source,
    /getDirectory\(\).*getFileHandle.*createWritable.*seek\(.*close\(\).*text\(\).*finally.*removeEntry/s
  );
});

test("secure cache queries use actual responses with varying request headers", () => {
  const [p] = checkBrowserSelection(["CacheQueryOptions.ignoreVary"]);
  assert.equal(p.secureContext, true);
  assert.match(
    p.source,
    /caches.*new window.Request.*c.put.*Vary.*c.match.*ignoreVary:true.*finally.*store.delete/s
  );
});
test("prefixed file system readers enumerate a created entry before cleanup", () => {
  const [p] = checkBrowserSelection(["FileSystemDirectoryReader.readEntries"]);
  assert.equal(p.secureContext, true);
  assert.match(
    p.source,
    /webkitRequestFileSystem.*getFile.*createReader.*readEntries.*await read.*await read.*removeRecursively/s
  );
});
test("cookie events report trusted changes from writes and deletions", () => {
  const [p] = checkBrowserSelection(["CookieStoreEventMap.change"]);
  assert.equal(p.secureContext, true);
  assert.match(
    p.source,
    /addEventListener.*await s.set.*await next.*await s.delete.*await pending.*added.isTrusted,removed.isTrusted/s
  );
});

test("image decoding reads pixels from a browser-encoded PNG and closes frames", () => {
  const [p] = checkBrowserSelection(["ImageDecoder.decode"]);
  assert.equal(p.secureContext, true);
  assert.match(
    p.source,
    /fillRect.*convertToBlob.*image\/png.*ImageDecoder.*decoder.decode.*frame.copyTo.*pixels.slice.*frame.close.*decoder.close/s
  );
});
test("image track selection is observed after decoding metadata", () => {
  const [p] = checkBrowserSelection(["ImageTrackList.selectedIndex"]);
  assert.equal(p.secureContext, true);
  assert.match(
    p.source,
    /await decoder.tracks.ready.*tracks.selectedIndex.*track.selected=false.*tracks.selectedIndex/s
  );
});

test("WebCodecs decoders consume encoder output and close each decoded frame", () => {
  for (const kind of ["Audio", "Video"]) {
    const [p] = checkBrowserSelection([kind + "Decoder.decode"]);
    assert.equal(p.secureContext, true);
    assert.match(
      p.source,
      /encoder.configure.*encoder.encode.*await encoder.flush.*frame.close.*decoder.configure\(meta\[0\].decoderConfig.*decoder.decode\(chunks\[0\]\).*await decoder.flush.*frames\[0\].*decoder.close.*input.close.*encoder.close/s
    );
  }
});
test("codec dequeue cases wait for browser events and inspect queue sizes", () => {
  for (const name of ["AudioDecoder", "AudioEncoder", "VideoDecoder", "VideoEncoder"]) {
    const [p] = checkBrowserSelection([name + ".removeEventListener"]);
    assert.equal(p.secureContext, true);
    assert.match(
      p.source,
      /removeEventListener\('dequeue'.*addEventListener\('dequeue'.*flush\(\).*await ready.*QueueSize.*print\(calls\)/s
    );
  }
});
test("temporal layers are read from two separate VP8 outputs", () => {
  const [p] = checkBrowserSelection(["SvcOutputMetadata.temporalLayerId"]);
  assert.match(
    p.source,
    /L1T2.*encoder.encode\(input.*encoder.encode\(second.*meta\[0\].svc.*meta\[1\].svc.*second.close/s
  );
});

test("codec support probes inspect returned configurations for codec-specific options", () => {
  for (const key of [
    "OpusEncoderConfig.frameDuration",
    "VideoEncoderConfig.displayWidth",
    "VideoDecoderConfig.colorSpace",
    "AudioDecoderConfig.description"
  ]) {
    const [p] = checkBrowserSelection([key]);
    assert.equal(p.secureContext, true);
    assert.match(p.source, /isConfigSupported\(config\).*\.config!/s);
    assert.ok(p.source.includes("." + key.split(".")[1]));
  }
});

test("WebGPU requests the default adapter and tests an unconfigured canvas", () => {
  const [adapter, texture] = checkBrowserSelection([
    "GPU.requestAdapter",
    "GPUCanvasContext.getCurrentTexture"
  ]);
  assert.equal(adapter.secureContext, true);
  assert.match(adapter.source, /await gpu.requestAdapter\(\).*adapter===null/s);
  assert.match(
    texture.source,
    /getContext\('webgpu'\).*ctx.getCurrentTexture\(\).*catch/s
  );
});
test("WebGPU uncaptured error events preserve the validation error object", () => {
  const [p] = checkBrowserSelection(["GPUUncapturedErrorEvent.error"]);
  assert.match(
    p.source,
    /GPUValidationError.*GPUUncapturedErrorEvent.*event.error===error.*event.error.message/s
  );
});

test("media devices query browser constraints and reject empty capture requests", () => {
  const [field] = checkBrowserSelection([
    "MediaTrackSupportedConstraints.autoGainControl"
  ]);
  assert.match(
    field.source,
    /mediaDevices.*getSupportedConstraints.*supported.autoGainControl/s
  );
  const [display] = checkBrowserSelection(["MediaDevices.getDisplayMedia"]);
  assert.match(
    display.source,
    /const request=devices.getDisplayMedia\(\{video:false\}\).*catch/s
  );
  const [user] = checkBrowserSelection(["MediaDevices.getUserMedia"]);
  assert.match(user.source, /const request=devices.getUserMedia\(\{\}\).*catch/s);
});

test("audio worklet cases load a real processor and read its stereo samples", () => {
  const [p] = checkBrowserSelection(["Worklet.addModule"]);
  assert.equal(p.secureContext, true);
  assert.match(
    p.source,
    /OfflineAudioContext.*registerProcessor.*await worklet.addModule.*AudioWorkletNode.*connect.*startRendering.*getChannelData\(0\).*getChannelData\(1\).*port.close.*revokeObjectURL/s
  );
});
test("worklet processor failures originate in the rendering callback", () => {
  const [p] = checkBrowserSelection(["AudioWorkletNode.removeEventListener"]);
  assert.match(
    p.source,
    /process\(inputs.*throw Error.*broken:true.*onprocessorerror.*removeEventListener.*await ctx.startRendering.*await error.*print\(calls\)/s
  );
  assert.doesNotMatch(p.source, /dispatchEvent/);
});

test("Clear Key sessions observe the status change after a real temporary license update", () => {
  const [p] = checkBrowserSelection(["MediaKeySession.update"]);
  assert.equal(p.secureContext, true);
  assert.match(
    p.source,
    /requestMediaKeySystemAccess.*clearkey.*createSession\('temporary'\).*generateRequest.*getRandomValues.*keystatuseschange.*session.update.*await changed.*keyStatuses.get.*session.close/s
  );
});
test("media key listeners are installed before the promise that observes the license request", () => {
  const [p] = checkBrowserSelection(["MediaKeySession.removeEventListener"]);
  assert.match(
    p.source,
    /addEventListener\('message',listener.*removeEventListener\('message',listener.*const next=.*generateRequest.*await next.*print\(calls/s
  );
});
test("media key status iteration uses the browser session map", () => {
  const [p] = checkBrowserSelection(["MediaKeyStatusMap.entries"]);
  assert.match(
    p.source,
    /session.update.*await changed.*map=session.keyStatuses.*map.entries.*it.next.*Uint8Array.*it.next/s
  );
});

test("WebAuthn JSON conversion inspects decoded bytes and rejects malformed challenges", () => {
  for (const name of ["Creation", "Request"]) {
    const [p] = checkBrowserSelection([
      "PublicKeyCredential.parse" + name + "OptionsFromJSON"
    ]);
    assert.equal(p.secureContext, true);
    assert.match(
      p.source,
      /PublicKeyCredential.*parse\w+OptionsFromJSON\(input\).*bytes\(options.challenge\).*try.*challenge:.*catch/s
    );
    assert.doesNotMatch(p.source, /navigator.credentials/);
  }
});
test("nested WebAuthn inputs are converted through the browser parser", () => {
  const [p] = checkBrowserSelection([
    "AuthenticationExtensionsPRFInputsJSON.evalByCredential"
  ]);
  assert.match(
    p.source,
    /parseRequestOptionsFromJSON\(JSON.parse\(JSON.stringify\(input\).*ext.prf.*evalByCredential.*bytes\(byId\[descriptor.id\].first\)/s
  );
});

test("credential requests stop at an already aborted signal and compare the rejection reason", () => {
  for (const key of [
    "CredentialCreationOptions.publicKey",
    "CredentialRequestOptions.mediation",
    "CredentialsContainer.get"
  ]) {
    const [p] = checkBrowserSelection([key]);
    assert.equal(p.secureContext, true);
    assert.match(
      p.source,
      /controller.abort.*credentials\.(get|create)\(.*signal.*await result.*e===signal.reason/s
    );
  }
});

test("wake lock comparisons release every acquired token, including error paths", () => {
  for (const key of [
    "WakeLock.request",
    "WakeLockSentinel.release",
    "WakeLockSentinel.removeEventListener"
  ]) {
    const [p] = checkBrowserSelection([key]);
    assert.equal(p.secureContext, true);
    assert.match(
      p.source,
      /await wake.request\('screen'\).*try.*finally.*await token.release/s
    );
  }
});
test("clipboard MIME conversion reads local items only", () => {
  const [p] = checkBrowserSelection(["ClipboardItem.getType"]);
  assert.match(
    p.source,
    /ClipboardItem.*getType\('text\/html'\).*html.text.*getType\('image\/png'\).*catch/s
  );
  assert.doesNotMatch(p.source, /navigator.clipboard/);
});

test("service worker registration rejects blob scripts on the loopback client and checks for side effects", () => {
  const [p] = checkBrowserSelection(["ServiceWorkerContainer.register"]);
  assert.equal(p.secureContext, true);
  assert.match(
    p.source,
    /parent.navigator.serviceWorker.*createObjectURL.*workers.register\(url\).*await request.*getRegistrations.*revokeObjectURL/s
  );
});

test("ImageCapture reads a rendered canvas frame and releases the track and bitmap", () => {
  const [p] = checkBrowserSelection(["ImageCapture.grabFrame"]);
  assert.equal(p.secureContext, true);
  assert.match(
    p.source,
    /captureStream.*ImageCapture.*await capture.grabFrame.*drawImage.*getImageData.*frame.close.*clearInterval.*track.stop/s
  );
});
test("photo option conversion uses the native API on an ended track", () => {
  const [p] = checkBrowserSelection(["PhotoSettings.imageWidth"]);
  assert.match(
    p.source,
    /get imageWidth.*reads\+\+.*track.stop.*capture.takePhoto\(settings\).*await request.*print\(reads/s
  );
});

test("payment request validation checks a valid request before invalid totals without opening payment UI", () => {
  for (const key of [
    "PaymentCurrencyAmount.value",
    "PaymentDetailsInit.total",
    "PaymentMethodData.data"
  ]) {
    const [p] = checkBrowserSelection([key]);
    assert.equal(p.secureContext, true);
    assert.match(
      p.source,
      /new window.PaymentRequest.*print\(request.id\).*try.*new window.PaymentRequest.*catch/s
    );
    assert.doesNotMatch(p.source, /\.show\(/);
  }
});
test("payment request modifiers are converted by the browser constructor", () => {
  const [p] = checkBrowserSelection(["PaymentDetailsModifier.additionalDisplayItems"]);
  assert.match(
    p.source,
    /get additionalDisplayItems.*reads\+\+.*new window.PaymentRequest.*modifiers:\[entry\].*print\(reads/s
  );
});

test("WebTransport tests close during setup and settle both promises on loopback", () => {
  for (const key of [
    "WebTransport.ready",
    "WebTransportDatagramDuplexStream.readable",
    "WebTransportOptions.protocols"
  ]) {
    const [p] = checkBrowserSelection([key]);
    assert.equal(p.secureContext, true);
    assert.match(
      p.source,
      /new window.URL\(window.origin\).*new window.WebTransport.*client.ready.catch.*client.closed.catch.*finally.*client.close.*Promise.all/s
    );
  }
});

test("MIDI event data comes from native constructors and badge changes are cleared", () => {
  const [midi] = checkBrowserSelection(["MIDIMessageEventInit.data"]);
  assert.match(midi.source, /new window.MIDIMessageEvent.*bytes\[1\]=64.*event.data/s);
  const [badge] = checkBrowserSelection(["NavigatorBadge.setAppBadge"]);
  assert.match(
    badge.source,
    /try.*await nav.setAppBadge.*finally.*await nav.clearAppBadge/s
  );
});

test("WebAuthn signal comparisons reject malformed identifiers before authenticator access", () => {
  for (const name of [
    "signalAllAcceptedCredentials",
    "signalCurrentUserDetails",
    "signalUnknownCredential"
  ]) {
    const [p] = checkBrowserSelection(["PublicKeyCredential." + name]);
    assert.match(
      p.source,
      /"(credentialId|userId)":"!".*const pending=window.PublicKeyCredential.signal.*try.*await pending.*catch/s
    );
  }
});

test("shared worker comparisons wait for actual postMessage output and initialization errors", () => {
  const [port] = checkBrowserSelection(["SharedWorker.port"]);
  assert.match(
    port.source,
    /self.onconnect.*postMessage.*SharedWorker.*port.postMessage\(6\).*await result.*event.data.*port.close.*revokeObjectURL/s
  );
  const [error] = checkBrowserSelection(["SharedWorker.removeEventListener"]);
  assert.match(
    error.source,
    /throw Error.*SharedWorker.*removeEventListener.*worker.onerror.*print\(calls/s
  );
});

test("picture-in-picture cases use a playing track and exit the native window before disposal", () => {
  for (const key of [
    "PictureInPictureEvent.pictureInPictureWindow",
    "PictureInPictureWindow.width",
    "PictureInPictureWindow.removeEventListener"
  ]) {
    const [p] = checkBrowserSelection([key]);
    assert.equal(p.secureContext, true);
    assert.match(
      p.source,
      /window.parent.*canvas.captureStream.*await video.play.*enterpictureinpicture.*await video.requestPictureInPicture.*await entered.*finally.*exitPictureInPicture.*clearInterval.*video.remove.*stop\(/s
    );
  }
});

test("audio input comparisons read permission-limited descriptors without capturing or reporting identifiers", () => {
  for (const key of [
    "MediaDeviceInfo.deviceId",
    "MediaDeviceInfo.groupId",
    "MediaDeviceInfo.label",
    "InputDeviceInfo.getCapabilities"
  ]) {
    const [p] = checkBrowserSelection([key]);
    assert.equal(p.secureContext, true);
    assert.match(
      p.source,
      /await window.navigator.mediaDevices.enumerateDevices.*audioinput/s
    );
    assert.doesNotMatch(
      p.source,
      /getUserMedia|print\(input\.(label|groupId|deviceId)\)/
    );
  }
});

test("clipboard permission checks use a policy-restricted child and dispose it", () => {
  for (const key of ["read", "readText", "write", "writeText"]) {
    const [p] = checkBrowserSelection(["Clipboard." + key]);
    assert.equal(p.secureContext, true);
    assert.match(
      p.source,
      /clipboard-read 'none'; clipboard-write 'none'.*child.navigator.clipboard.*const result=clipboard\..*await result.*child.DOMException.*finally.*frame.remove/s
    );
  }
});

test("browser option conversions stop before authentication, worker installation and GPU rendering", () => {
  const [auth, registration, canvas] = checkBrowserSelection([
    "AuthenticationExtensionsClientInputs.minPinLength",
    "RegistrationOptions.updateViaCache",
    "GPUCanvasConfiguration.device"
  ]);
  assert.match(
    auth.source,
    /AbortSignal.abort.*get minPinLength.*reads\+\+.*credentials.create.*signal.reason/s
  );
  assert.match(
    registration.source,
    /get updateViaCache.*reads\+\+.*workers.register.*git.waozi.xyz/s
  );
  assert.match(
    canvas.source,
    /get device.*reads\+\+.*ctx.configure.*ctx.getConfiguration/s
  );
});

test("platform-created interface cases invoke the constructor and compare separate realm prototypes", () => {
  for (const name of [
    "AuthenticatorResponse",
    "GPUDevice",
    "MIDIInput",
    "ServiceWorkerRegistration"
  ]) {
    const [ctor, proto] = checkBrowserSelection([name, name + ".prototype"]);
    assert.match(
      ctor.source,
      /C.name.*Reflect.construct.*window.TypeError.*Reflect.apply/s
    );
    assert.match(
      proto.source,
      /frame.contentWindow.*Object.getPrototypeOf.*base.isPrototypeOf.*Reflect.set.*finally.*frame.remove/s
    );
  }
});

test("shipping errors are converted during a payment update with an invalid total", () => {
  for (const key of ["city", "country", "addressLine", "phone"]) {
    const [p] = checkBrowserSelection(["AddressErrors." + key]);
    assert.match(
      p.source,
      /basic-card.*value:'-1.00'.*reads\+\+.*shippingAddressErrors:errors.*request.show.*await pending.*host.TypeError/s
    );
  }
});

test("AVC conversion precedes the encoder state check and releases the input", () => {
  const [p] = checkBrowserSelection(["VideoEncoderEncodeOptionsForAvc.quantizer"]);
  assert.match(
    p.source,
    /new window.VideoFrame.*get quantizer.*encoder.encode.*encoder.state.*finally.*frame.close.*encoder.close/s
  );
});

test("borrowed credential and payment operations distinguish foreign errors and promise rejections", () => {
  for (const name of [
    "PublicKeyCredential.rawId",
    "AuthenticatorAttestationResponse.getPublicKey",
    "PaymentResponse.retry",
    "PaymentAddress.toJSON",
    "CredentialsContainer.store"
  ]) {
    const [probe] = checkBrowserSelection([name]);
    assert.equal(probe.secureContext, true);
    assert.match(
      probe.source,
      /frame.contentWindow.*Reflect.apply.*returned=true.*await result.*other.TypeError.*window.TypeError.*finally.*frame.remove/s
    );
    assert.doesNotMatch(probe.source, /\.show\(|\.credentials\.create\(/);
  }
});

test("WebGPU receiver checks run a cross-frame positive control and observe argument conversion", () => {
  for (const name of [
    "GPUDevice.createBuffer",
    "GPUQueue.submit",
    "GPUComputePassEncoder.dispatchWorkgroups",
    "GPURenderCommandsMixin.draw"
  ]) {
    const [probe] = checkBrowserSelection([name]);
    assert.equal(probe.secureContext, true);
    assert.match(
      probe.source,
      /GPUCanvasContext.prototype.getConfiguration.*Reflect.apply\(valid,ctx.*reads\+\+.*Reflect.apply\(method,ctx,args\).*await result.*child.TypeError.*print\(reads,ctx.getConfiguration.*frame.remove/s
    );
  }
});

test("secure library workers activate outside the page scope and unregister after each case", () => {
  for (const name of [
    "ServiceWorker.postMessage",
    "ServiceWorkerRegistration.update",
    "NavigationPreloadManager.enable",
    "CookieStoreManager.subscribe",
    "PushManager.getSubscription",
    "ClientQueryOptions.type"
  ]) {
    const [probe] = checkBrowserSelection([name]);
    assert.equal(probe.secureContext, true);
    assert.match(
      probe.source,
      /host.origin\+'\/probe\/worker.js'.*workers.register.*worker.state==='activated'.*finally\{await reg.unregister/s
    );
  }
});
test("worker events come from script replacement with the observer following the tested handler", () => {
  for (const name of [
    "ServiceWorker.onstatechange",
    "ServiceWorkerRegistration.removeEventListener",
    "ServiceWorkerRegistrationEventMap.updatefound"
  ]) {
    const [probe] = checkBrowserSelection([name]);
    assert.match(
      probe.source,
      /e.isTrusted.*handler.*const noticed.*workers.register.*next.js.*print\(calls\)/s
    );
    assert.doesNotMatch(probe.source, /dispatchEvent/);
  }
});

test("first-input timings come from the focused page timeline and clean up the target", () => {
  for (const name of [
    "target",
    "interactionId",
    "processingStart",
    "processingEnd",
    "cancelable",
    "toJSON"
  ]) {
    const [probe] = checkBrowserSelection(["PerformanceEventTiming." + name]);
    assert.equal(probe.secureContext, true);
    assert.match(
      probe.source,
      /button.focus\(\).*host.fetch\('\/probe\/keydown'.*host.performance.getEntriesByType\('first-input'\).*host.PerformanceEventTiming.*finally\{button.remove/s
    );
    assert.doesNotMatch(probe.source, /dispatchEvent|new .*KeyboardEvent/);
  }
});

test("MIDI access uses the private origin and releases opened ports without sending notes", () => {
  for (const name of [
    "MIDIPort.open",
    "MIDIPort.connection",
    "MIDIInput.onmidimessage",
    "MIDIAccess.addEventListener",
    "MIDIOutput.send"
  ]) {
    const [probe] = checkBrowserSelection([name]);
    assert.equal(probe.secureContext, true);
    assert.match(
      probe.source,
      /host.fetch\('\/probe\/midi'.*requestMIDIAccess\(\{sysex:false\}.*await port.open.*finally\{await port.close/s
    );
    if (name === "MIDIOutput.send") {
      assert.match(probe.source, /port.send\(\[256\]\)/);
    } else {
      assert.doesNotMatch(probe.source, /\.send\(/);
    }
  }
});

test("audio capabilities use enumeration without capturing audio or exposing group IDs", () => {
  for (const key of ["sampleRate", "channelCount", "groupId"]) {
    const [probe] = checkBrowserSelection(["MediaTrackCapabilities." + key]);
    assert.match(
      probe.source,
      /probe\/audio-capabilities.*enumerateDevices.*input.getCapabilities/s
    );
    assert.doesNotMatch(probe.source, /getUserMedia|print\(caps.groupId[,)]/);
  }
});

test("WebGPU accessors distinguish valid cross-frame access from an incompatible receiver", () => {
  for (const name of [
    "GPUAdapterInfo.vendor",
    "GPUTexture.width",
    "GPUSupportedLimits.maxBindGroups",
    "GPUBuffer.size"
  ]) {
    const [probe] = checkBrowserSelection([name]);
    assert.equal(probe.secureContext, true);
    assert.match(
      probe.source,
      /Reflect.get\(control,'canvas',ctx\)===canvas.*Object.getOwnPropertyDescriptor.*Object.defineProperty\(ctx.*reads\+\+.*Reflect.get\(proto.*child.TypeError.*Reflect.deleteProperty.*frame.remove/s
    );
  }
});
test("the lost getter distinguishes an immediate throw from rejection of its promise", () => {
  const [probe] = checkBrowserSelection(["GPUDevice.lost"]);
  assert.match(
    probe.source,
    /Reflect.get\(proto,'lost',ctx\).*returned=true.*await value.*catch.*print\(returned/s
  );
});

test("RTP source fields use the inherited dictionary on a playing local audio stream", () => {
  for (const name of ["audioLevel", "rtpTimestamp", "source", "timestamp"]) {
    const [probe] = checkBrowserSelection(["RTCRtpContributingSource." + name]);
    assert.match(
      probe.source,
      /iceServers:\[\].*createOscillator.*addTrack.*setRemoteDescription.*await player.play.*getSynchronizationSources.*RTCRtpContributingSource.*finally.*player.pause.*tone.stop.*track.stop.*a.close.*b.close.*context.close/s
    );
    assert.doesNotMatch(probe.source, /getUserMedia/);
  }
});

test("platform receivers distinguish a cross-frame throw from a rejected promise", () => {
  const programs = checkBrowserSelection([
    "Gamepad.axes",
    "GamepadButton.pressed",
    "GamepadHapticActuator.playEffect",
    "GeolocationPosition.coords",
    "GeolocationCoordinates.toJSON",
    "PushSubscription.unsubscribe",
    "PushSubscriptionOptions.userVisibleOnly",
    "SpeechSynthesisVoice.lang",
    "WebTransportBidirectionalStream.readable"
  ]);
  for (const probe of programs) {
    assert.equal(probe.secureContext, true);
    assert.match(
      probe.source,
      /Reflect.apply\(operation,receiver,args\).*returned=true.*await result.*child.TypeError.*window.TypeError.*finally.*frame.remove/s
    );
    assert.doesNotMatch(
      probe.source,
      /getCurrentPosition|watchPosition|\.speak\(|new window.WebTransport\(|\.subscribe\(/
    );
  }
});

test("touch globals use a fresh context and observe the rotated viewport", () => {
  const programs = checkBrowserSelection([
    "ontouchstart",
    "ontouchmove",
    "ontouchend",
    "ontouchcancel",
    "orientation",
    "Window.orientation",
    "onorientationchange"
  ]);
  for (const probe of programs) {
    assert.equal(probe.secureContext, true);
    assert.match(
      probe.source,
      /await rotate\('portrait'\).*createElement\('iframe'\).*finally.*frame.remove/s
    );
    if (probe.feature.startsWith("library/ontouch")) {
      assert.match(
        probe.source,
        /new child.TouchEvent.*changedTouches.*dispatchEvent.*=null.*dispatchEvent/s
      );
    } else {
      assert.match(probe.source, /await rotate\('landscape'\)/);
    }
  }
});

test("platform listener overloads exercise inherited operations with typed events", () => {
  for (const [owner, event] of [
    ["PaymentResponse", "payerdetailchange"],
    ["GPUDevice", "uncapturederror"]
  ]) {
    const programs = checkBrowserSelection([
      owner + ".addEventListener",
      owner + ".removeEventListener",
      owner + "EventMap." + event
    ]);
    for (const probe of programs) {
      assert.equal(probe.secureContext, true);
      assert.ok(probe.source.includes(`child.${owner}.prototype`));
      assert.ok(probe.source.includes(`${owner}EventMap['${event}']`));
      assert.match(
        probe.source,
        /Reflect.apply\(proto\..*receiver.dispatchEvent.*finally.*frame.remove/s
      );
    }
  }
});

test("GPU launchers isolate CPU and hardware flags", (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gpu-launch-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  function flags(mode: string) {
    const env = gpuBrowser(dir, { CHROMIUM: "/bin/echo", ZIRAN_COVERAGE_GPU: mode });
    return execFileSync(env.CHROMIUM, ["--headless", "--enable-unsafe-swiftshader"], {
      env,
      encoding: "utf8"
    });
  }
  const cpu = flags("cpu");
  assert.match(cpu, /--headless.*--use-angle=swiftshader.*--use-vulkan=swiftshader/);
  assert.doesNotMatch(cpu, /disable-software-rasterizer/);
  const hardware = flags("hardware");
  assert.match(
    hardware,
    /--headless.*--use-angle=vulkan.*--disable-software-rasterizer/
  );
  assert.doesNotMatch(hardware, /swiftshader/);
  assert.throws(() => flags("invalid"), /ZIRAN_COVERAGE_GPU/);
});

test("WebGPU probes require a device and observe each descriptor field", () => {
  const probes = libraryProbes(Infinity).programs.filter(
    (p) =>
      p.feature.startsWith("library/GPU") &&
      p.source.includes("function observe(value:") &&
      "hardwareGPU" in p &&
      p.hardwareGPU
  );
  assert.equal(probes.length, 173);
  assert.equal(new Set(probes.map((p) => p.feature)).size, probes.length);
  for (const p of probes) {
    assert.equal(p.secureContext, true);
    const [owner, key] = p.feature.slice("library/".length).split(".");
    assert.ok(p.source.includes(`function observe(value:${owner})`));
    assert.ok(p.source.includes(`Object.defineProperty(value,'${key}'`));
    assert.doesNotMatch(p.source, /isFallbackAdapter/);
    assert.match(
      p.source,
      /requestAdapter\(\).*if\(!adapter\)throw.*throw marker.*if\(e!==marker\)throw e.*await invoke\(\)/s
    );
    if (owner !== "GPUDeviceDescriptor") {
      assert.match(p.source, /pushErrorScope.*popErrorScope.*finally.*device.destroy/s);
    }
  }
  for (const p of checkBrowserSelection([
    "GPU.requestAdapter",
    "GPURequestAdapterOptions.powerPreference",
    "GPURequestAdapterOptions.forceFallbackAdapter"
  ])) {
    assert.ok("hardwareGPU" in p && p.hardwareGPU);
    assert.equal(p.expected, "false true");
  }
  const [ordinary] = checkBrowserSelection(["GPU.getPreferredCanvasFormat"]);
  assert.ok(!("hardwareGPU" in ordinary));
});

test("GPU pipelines and copy probes submit commands to the device", () => {
  for (const name of [
    "GPUProgrammableStage.entryPoint",
    "GPUComputePassTimestampWrites.querySet",
    "GPURenderPassColorAttachment.depthSlice",
    "GPUTexelCopyTextureInfo.origin"
  ]) {
    const [p] = checkBrowserSelection([name]);
    assert.match(
      p.source,
      /createCommandEncoder.*queue.submit.*onSubmittedWorkDone.*popErrorScope/s
    );
  }
});

test("WebGL2 uploads all signed and unsigned normalized 16-bit formats", () => {
  const programs = checkBrowserSelection(
    ["R", "RG", "RGB", "RGBA"].flatMap((c) =>
      ["", "_SNORM"].map((sign) => `EXT_texture_norm16.${c}16${sign}_EXT`)
    )
  );
  for (const p of programs) {
    assert.ok("hardwareGPU" in p && p.hardwareGPU);
    assert.match(
      p.source,
      /getExtension\('EXT_texture_norm16'\).*texStorage2D.*texSubImage2D.*upload\(pixels\).*upload\(pixels.subarray\(1\)\).*INVALID_OPERATION.*deleteTexture/s
    );
  }
});
