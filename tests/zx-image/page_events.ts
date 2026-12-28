// The events of a page: their classes with every attribute, the constructors, listeners
// with their options, the way of an event through the page and its shadow trees, handler
// properties and attributes, focus and clicks.
import { print } from "ziran";

const CLASSES =
  "Event UIEvent MouseEvent PointerEvent DragEvent WheelEvent KeyboardEvent InputEvent FocusEvent CompositionEvent TouchEvent ClipboardEvent CustomEvent MessageEvent ErrorEvent ProgressEvent PromiseRejectionEvent StorageEvent HashChangeEvent PopStateEvent PageTransitionEvent SubmitEvent FormDataEvent ToggleEvent TransitionEvent AnimationEvent CloseEvent TrackEvent MediaQueryListEvent SecurityPolicyViolationEvent BeforeUnloadEvent CommandEvent ContentVisibilityAutoStateChangeEvent".split(
    " "
  );

const TESTS = [
  "new Event('a', { bubbles: true, cancelable: true, composed: true }).composed + '' + new Event('a').returnValue + new Event('a').srcElement + new Event(5).type + new Event(null).type",
  "new Event()",
  "new Event('x', 5)",
  "new Event('x', null).type",
  "const e = new Event('x'); e.returnValue = false; e.defaultPrevented + '' + e.returnValue",
  "const e = new Event('x', { cancelable: true }); e.returnValue = false; e.defaultPrevented + '' + e.returnValue",
  "const e = document.createEvent('Event'); e.initEvent('hi', true, true); [e.type, e.bubbles, e.cancelable, e.isTrusted].join()",
  "const e = document.createEvent('CustomEvent'); e.initCustomEvent('hi', true, false, 7); [e.type, e.bubbles, e.detail].join()",
  "const e = document.createEvent('MouseEvents'); e.initMouseEvent('click', true, true, window, 1, 2, 3, 4, 5, true, false, true, false, 1, null); [e.type, e.detail, e.screenX, e.clientY, e.ctrlKey, e.altKey, e.shiftKey, e.button, e.view === window].join()",
  "const e = document.createEvent('KeyboardEvent'); e.initKeyboardEvent('keydown', true, true, window, 'a'); [e.type, e.key].join()",
  "const e = document.createEvent('UIEvent'); e.initUIEvent('x', true, true, window, 3); [e.type, e.detail].join()",
  "document.createEvent('Event').type + '|'; b.dispatchEvent(document.createEvent('Event'))",
  "[Event.NONE, Event.CAPTURING_PHASE, Event.AT_TARGET, Event.BUBBLING_PHASE, new Event('x').AT_TARGET].join()",
  "const log = []; const h = { handleEvent(e) { log.push(this === h, e.type); } }; b.addEventListener('x', h); b.dispatchEvent(new Event('x')); b.removeEventListener('x', h); b.dispatchEvent(new Event('x')); log.join()",
  "const log = []; b.addEventListener('x', function (e) { log.push(this === b, e.currentTarget === b, e.target === b, e.srcElement === b, e.eventPhase); }); const e = new Event('x'); b.dispatchEvent(e); log.push(e.currentTarget, e.eventPhase, e.target === b); log.join()",
  "const log = []; for (const [n, c] of [['p', true], ['p', false], ['i', true], ['i', false], ['p', true]]) document.getElementById(n).addEventListener('x', e => log.push(n + c + e.eventPhase), c); i.dispatchEvent(new Event('x', { bubbles: true })); i.dispatchEvent(new Event('x')); log.join()",
  "const log = []; b.addEventListener('x', e => { log.push(1); e.stopImmediatePropagation(); }); b.addEventListener('x', () => log.push(2)); p.addEventListener('x', () => log.push(3)); b.dispatchEvent(new Event('x', { bubbles: true })); log.join()",
  "const log = []; i.addEventListener('x', e => { log.push(e.cancelBubble); e.stopPropagation(); log.push(e.cancelBubble); }); p.addEventListener('x', () => log.push(3)); i.dispatchEvent(new Event('x', { bubbles: true })); log.join()",
  "const log = []; i.addEventListener('x', e => { log.push(...e.composedPath().map(n => n.id || n.nodeName || (n === window ? 'window' : '?'))); }); const e = new Event('x'); i.dispatchEvent(e); log.push(e.composedPath().length); log.join()",
  "let n = 0; b.addEventListener('x', () => n++, { once: true }); b.dispatchEvent(new Event('x')); b.dispatchEvent(new Event('x')); n",
  "let n = 0; const f = () => n++; b.addEventListener('x', f); b.addEventListener('x', f); b.addEventListener('x', f, true); b.addEventListener('x', f, { capture: false, passive: true }); b.dispatchEvent(new Event('x')); b.removeEventListener('x', f); b.dispatchEvent(new Event('x')); n",
  "let n = 0; const c = new AbortController(); b.addEventListener('x', () => n++, { signal: c.signal }); b.dispatchEvent(new Event('x')); c.abort(); b.dispatchEvent(new Event('x')); n",
  "const e = new Event('x', { cancelable: true }); b.addEventListener('x', e => e.preventDefault()); b.dispatchEvent(e) + '' + e.defaultPrevented",
  "b.addEventListener('x', 5)",
  "b.addEventListener('x', null)",
  "b.addEventListener('x')",
  "b.dispatchEvent()",
  "b.dispatchEvent({})",
  "b.dispatchEvent(null)",
  "Object.getOwnPropertyDescriptor(Event.prototype, 'cancelBubble').set.call({}, true)",
  "const e = new Event('x'); let m = ''; b.addEventListener('x', () => { try { b.dispatchEvent(e); } catch (x) { m = x.name + x.message; } }); b.dispatchEvent(e); m",
  "const log = []; b.onclick = function (e) { log.push(this === b, e.type); return false; }; const e = new MouseEvent('click', { cancelable: true }); b.dispatchEvent(e); log.push(e.defaultPrevented, typeof b.onclick, b.onmousedown); log.join()",
  "const log = []; b.addEventListener('x', () => log.push(1)); b.onx = () => log.push(2); b.dispatchEvent(new Event('x')); log.join()",
  "const log = []; b.onclick = () => log.push('a'); b.addEventListener('click', () => log.push('b')); b.onclick = () => log.push('c'); b.click(); b.onclick = null; b.click(); log.join()",
  "b.setAttribute('onclick', 'window.seen = [this === event.currentTarget, event.type].join()'); b.click(); window.seen",
  "b.onclick = 5; b.onclick + '|' + (b.onclick = {}, b.onclick)",
  "const log = []; b.addEventListener('click', e => log.push(e.constructor.name, e.isTrusted, e.bubbles, e.cancelable, e.composed, e.detail, e.view === window, e.button)); b.click(); log.join()",
  "const log = []; q.addEventListener('focus', e => log.push(e.constructor.name, e.type, e.relatedTarget, e.bubbles)); q.addEventListener('focusin', e => log.push(e.type, e.bubbles)); q.addEventListener('blur', e => log.push(e.type)); q.focus(); q.blur(); log.join()",
  "const log = []; const t = new EventTarget(); t.addEventListener('x', function (e) { log.push(this === t, e.target === t, e.composedPath().length); }); t.dispatchEvent(new Event('x')); log.join()",
  "class A extends Event { constructor() { super('my'); this.n = 5; } get two() { return 2; } }; const e = new A(); let s = ''; b.addEventListener('my', e => { s = [e.n, e.two, e instanceof A, e.type].join(); }); b.dispatchEvent(e); s",
  "class T extends EventTarget { go() { this.dispatchEvent(new CustomEvent('go', { detail: 3 })); } }; const t = new T(); let s; t.addEventListener('go', e => { s = e.detail + '' + (e.target === t); }); t.go(); s",
  "const e = new KeyboardEvent('keydown', { key: 'a', code: 'KeyA', keyCode: 65, ctrlKey: true, repeat: true, location: 1 }); [e.keyCode, e.which, e.charCode, e.repeat, e.isComposing, e.location, e.getModifierState('Control'), e.getModifierState('Shift')].join()",
  "const e = new MouseEvent('x', { clientX: 5, clientY: 6, screenX: 7, relatedTarget: b, button: 2, buttons: 3, movementX: 4 }); [e.x, e.y, e.pageX, e.offsetX, e.screenX, e.relatedTarget === b, e.which, e.movementX, e.layerX, e.getModifierState('Alt')].join()",
  "const e = new WheelEvent('wheel', { deltaY: 5, deltaMode: 1 }); [e.deltaX, e.deltaY, e.deltaZ, e.deltaMode, e.wheelDelta, WheelEvent.DOM_DELTA_LINE, e instanceof MouseEvent].join()",
  "const e = new PointerEvent('x', { pointerId: 3, pressure: .5, isPrimary: true }); [e.pointerId, e.pressure, e.width, e.isPrimary, e.pointerType, e.tiltX, e.getCoalescedEvents().length].join()",
  "const a = new PointerEvent('pointermove'); const b = new PointerEvent('pointermove'); const samples = [a]; const e = new PointerEvent('pointermove', { coalescedEvents: samples, predictedEvents: [b] }); samples.pop(); const c = e.getCoalescedEvents(); const first = c.pop(); [first === a, e.getCoalescedEvents().length, e.getPredictedEvents()[0] === b, 'coalescedEvents' in e].join()",
  "new PointerEvent('x', { predictedEvents: [{}] })",
  "new InputEvent('x', { targetRanges: [{}] })",
  "const span = new StaticRange({ startContainer: i.firstChild, startOffset: 1, endContainer: i.firstChild, endOffset: 0 }); const e = new InputEvent('beforeinput', { targetRanges: [span] }); const r = e.getTargetRanges()[0]; [r.startOffset, r.endOffset, 'targetRanges' in e].join()",
  "const e = new InputEvent('input', { data: 'a', inputType: 'insertText' }); [e.data, e.inputType, e.isComposing, e.dataTransfer, e.detail].join()",
  "const e = new ErrorEvent('error', { message: 'm', filename: 'f', lineno: 3, colno: 4, error: 5 }); [e.message, e.filename, e.lineno, e.colno, e.error].join()",
  "const e = new ProgressEvent('p', { loaded: 1, total: 2, lengthComputable: true }); [e.loaded, e.total, e.lengthComputable].join()",
  "new PromiseRejectionEvent('x')",
  "const e = new PromiseRejectionEvent('x', { promise: Promise.resolve(1), reason: 4 }); e.reason",
  "const e = new TouchEvent('touchstart', { touches: [new Touch({ identifier: 1, target: b, clientX: 5 })] }); [e.touches.length, e.touches[0].clientX, e.changedTouches.length].join()",
  "const e = new TransitionEvent('x', { propertyName: 'top', elapsedTime: 2 }); const f = new AnimationEvent('y', { animationName: 'z' }); [e.propertyName, e.elapsedTime, e.pseudoElement, f.animationName].join()",
  "const e = new FormDataEvent('formdata', { formData: new FormData() }); e.formData instanceof FormData",
  "const e = new MessageEvent('message', { data: { a: 1 }, origin: 'o' }); [e.data.a, e.origin, e.source, e.ports.length, Object.isFrozen(e.ports)].join()",
  "const e = new Event('x'); [Object.keys(e).join(), JSON.stringify(e), e.hasOwnProperty('type'), 'type' in e, 'type' in Event.prototype].join('|')",
  "const k = []; for (const n in new CustomEvent('x')) k.push(n); k.join()",
  "Object.prototype.toString.call(new MouseEvent('x')) + new MouseEvent('x')",
  "typeof new Event('x').timeStamp + (new Event('x').timeStamp > 0)",
  "const log = []; window.addEventListener('x', e => log.push(e.currentTarget === window, e.eventPhase)); document.addEventListener('x', e => log.push('d')); i.dispatchEvent(new Event('x', { bubbles: true })); log.join()",
  "const log = []; document.addEventListener('x', e => { log.push(e.target.id, e.composedPath()[0].id); }, { once: true }); const h = b.attachShadow({ mode: 'open' }); h.innerHTML = '<u id=u></u>'; h.firstChild.addEventListener('x', e => log.push(e.target.id)); h.firstChild.dispatchEvent(new Event('x', { bubbles: true, composed: true })); log.join()",
  "const log = []; window.onerror = (m, f, l, c, e) => { log.push(typeof m, typeof f, typeof l, e && e.message); return true; }; b.addEventListener('x', () => { throw new Error('bad'); }); b.addEventListener('x', () => log.push('next')); b.dispatchEvent(new Event('x')); window.onerror = null; log.join()",
  "window.event + '|' + (() => { let s; b.addEventListener('x', e => { s = window.event === e; }); b.dispatchEvent(new Event('x')); return s; })() + window.event",
  "'BeforeUnloadEvent CompositionEvent CustomEvent DeviceMotionEvent DragEvent Event Events FocusEvent HashChangeEvent HTMLEvents InputEvent KeyboardEvent KeyEvents MessageEvent MouseEvent MouseEvents PointerEvent StorageEvent SVGEvents TextEvent TouchEvent UIEvent UIEvents WheelEvent ProgressEvent ErrorEvent PopStateEvent CloseEvent TransitionEvent AnimationEvent MutationEvent SubmitEvent'.split(' ').map(n => { try { return n + ':' + document.createEvent(n.toLowerCase()).constructor.name; } catch (e) { return n + '-'; } }).join(' ')",
  "document.createEvent('foo')",
  "new UIEvent('x', { view: 5 })",
  "new MouseEvent('x', { relatedTarget: 5 })",
  "new MouseEvent('x', 5)",
  "new UIEvent('x', { view: window }).view === window",
  "const e = new MouseEvent('x', { clientX: 5.7, clientY: -5.7, screenX: 1.5, movementX: 2.5, button: 1.9, detail: '3' }); [e.clientX, e.clientY, e.screenX, e.movementX, e.button, e.detail, e.x, e.pageX].join()",
  "const e = new PointerEvent('x', { clientX: 5.7, width: 2.5, tiltX: 3.5, pressure: 2 }); [e.clientX, e.width, e.tiltX, e.pressure, e.x, e.pageX, e.offsetX].join()",
  "const e = new MouseEvent('x'); [e.which, e.button, e.toElement, e.fromElement].join()",
  "const l = []; b.addEventListener('mouseout', e => l.push(e.toElement === p, e.fromElement === b)); b.dispatchEvent(new MouseEvent('mouseout', { relatedTarget: p })); l.join()",
  "const e = new MouseEvent('x', { modifierCapsLock: true, metaKey: true }); [e.getModifierState('CapsLock'), e.getModifierState('Meta'), e.getModifierState('NumLock')].join()",
  "const e = new Event('x'); e.initEvent('y', true, true); [e.type, e.bubbles].join()",
  "document.createEvent('Event').initEvent()",
  "const e = document.createEvent('MessageEvent'); e.initMessageEvent('m', false, true, 5, 'o', 'i', null, []); [e.data, e.origin, e.lastEventId, e.cancelable].join()",
  "const e = document.createEvent('StorageEvent'); e.initStorageEvent('m', false, true, 'k', 'a', 'b', 'u', null); [e.key, e.oldValue, e.newValue, e.url].join()",
  "const e = document.createEvent('CompositionEvent'); e.initCompositionEvent('m', false, true, null, 'k'); e.data",
  "const e = new Event('x', { cancelable: true }); const l = []; b.addEventListener('x', e => { e.initEvent('z'); l.push(e.type); }); b.dispatchEvent(e); l.join()",
  "Object.getOwnPropertyDescriptor(new Event('x'), 'isTrusted').configurable + '' + typeof Object.getOwnPropertyDescriptor(new Event('x'), 'isTrusted').get",
  "Object.getOwnPropertyDescriptor(Event.prototype, 'type').enumerable + '' + Object.getOwnPropertyDescriptor(Event.prototype, 'type').set + Object.getOwnPropertyDescriptor(Event.prototype, 'type').get.name",
  "Event.prototype.type",
  "Object.getOwnPropertyDescriptor(Event.prototype, 'type').get.call({})",
  "Event.prototype.preventDefault.call({})",
  "Event.length + '' + MouseEvent.length + Event.name + PromiseRejectionEvent.length",
  "Object.getPrototypeOf(MouseEvent) === UIEvent && Object.getPrototypeOf(MouseEvent.prototype) === UIEvent.prototype",
  "Object.keys(new EventTarget()).length + '' + new EventTarget()",
  "class T extends EventTarget { constructor() { super(); this.a = 1; } onplay() { this.a = 2; } }; const t = new T(); t.dispatchEvent(new Event('play')); t.a + Object.keys(t).join()",
  "const log = []; b.onwebkitanimationend = e => log.push(e.type); b.addEventListener('webkitanimationend', () => log.push('listener')); b.dispatchEvent(new Event('webkitanimationend')); b.dispatchEvent(new Event('webkitAnimationEnd')); b.onwebkitanimationend = null; b.dispatchEvent(new Event('webkitAnimationEnd')); log.join()",
  "let n = 0; window.onwebkittransitionend = () => n++; window.dispatchEvent(new Event('webkitTransitionEnd')); window.onwebkittransitionend = null; n",
  "let n = 0; b.ontouchstart = () => n++; b.onpointerrawupdate = () => n++; b.addEventListener('touchstart', () => n++); b.dispatchEvent(new Event('touchstart')); b.dispatchEvent(new Event('pointerrawupdate')); [n, window.navigator.maxTouchPoints, window.isSecureContext].join()",
  "const log = []; for (const t of ['copy', 'cut', 'paste']) { const key = 'on' + t; log.push(typeof window[key]); window[key] = () => log.push('unexpected'); window.addEventListener(t, () => log.push('listener'), { once: true }); b[key] = () => log.push(t); b.dispatchEvent(new Event(t, { bubbles: true })); b[key] = null; delete window[key]; }; log.join()",
  "let n = 0; window.onfoo = () => n++; window.dispatchEvent(new Event('foo')); n",
  "let n = 0; window.onresize = () => n++; window.dispatchEvent(new Event('resize')); window.onresize = null; n",
  "const l = []; q.type = 'checkbox'; q.onchange = () => l.push('c'); q.oninput = () => l.push('i'); q.addEventListener('click', e => l.push(q.checked)); q.dispatchEvent(new MouseEvent('click', { bubbles: true, cancelable: true })); l.push(q.checked); q.dispatchEvent(new Event('click')); l.push(q.checked); l.join()",
  "const l = []; q.type = 'checkbox'; q.addEventListener('click', e => { l.push(q.checked); e.preventDefault(); }); q.click(); l.push(q.checked); l.join()",
  "const l = []; q.type = 'checkbox'; for (const n of ['click', 'input', 'change']) q.addEventListener(n, e => l.push(n, e.constructor.name, e.isTrusted, e.bubbles, e.cancelable, e.composed)); q.click(); l.join()",
  "const l = []; b.innerHTML = '<input id=r><input id=s>'; for (const n of ['focus', 'blur', 'focusin', 'focusout']) for (const d of b.children) d.addEventListener(n, e => l.push(d.id + n + (e.relatedTarget && e.relatedTarget.id) + e.composed + (e.view === window))); b.children[0].focus(); b.children[1].focus(); l.join()",
  "const l = []; const t = new EventTarget(); const c = new AbortController(); c.abort(); t.addEventListener('x', () => l.push(1), { signal: c.signal }); t.dispatchEvent(new Event('x')); l.join() + '|'",
  "const l = []; b.addEventListener('x', () => { l.push(1); b.addEventListener('x', () => l.push(2)); }); b.dispatchEvent(new Event('x')); l.join()",
  "const l = []; const f = () => l.push(2); b.addEventListener('x', () => { l.push(1); b.removeEventListener('x', f); }); b.addEventListener('x', f); b.dispatchEvent(new Event('x')); l.join()",
  "const l = []; b.addEventListener('x', () => l.push('b')); b.addEventListener('x', () => l.push('c'), true); b.dispatchEvent(new Event('x')); l.join()",
  "const l = []; b.addEventListener('x', e => l.push(e.bubbles)); b.dispatchEvent(new Event('x', { bubbles: 1 })); l.join()",
  "const h = b.attachShadow({ mode: 'closed' }); h.innerHTML = '<u id=u></u>'; const l = []; b.addEventListener('x', e => l.push(e.target.id, e.eventPhase, e.composedPath().length)); h.firstChild.addEventListener('x', e => l.push(e.target.id, e.composedPath().length)); h.firstChild.dispatchEvent(new Event('x', { bubbles: true, composed: true })); h.firstChild.dispatchEvent(new Event('x', { bubbles: true })); l.join()",
  "const h = b.attachShadow({ mode: 'open' }); h.innerHTML = '<u id=u></u>'; const e = new Event('x', { bubbles: true }); h.firstChild.dispatchEvent(e); String(e.target)",
  "const h = p.attachShadow({ mode: 'open' }); h.innerHTML = '<div id=w><slot></slot></div>'; const l = []; i.addEventListener('x', e => l.push(e.composedPath().map(n => n.id || n.nodeName || 'window').join())); i.dispatchEvent(new Event('x', { bubbles: true })); l.join()",
  "const l = []; b.addEventListener('message', e => l.push(e.data)); b.dispatchEvent(new MessageEvent('message', { data: 3, ports: [new MessageChannel().port1] })); l.join()",
  "new MessageEvent('m', { ports: 5 })",
  "new MessageEvent('m', { ports: [5] })",
  "new Touch()",
  "new Touch({ identifier: 1 })",
  "const t = new Touch({ identifier: 1, target: b }); [t.identifier, t.target === b, t.clientX, t.radiusX, t.force].join()",
  "const e = new TouchEvent('t', { touches: [new Touch({ identifier: 1, target: b })] }); [e.touches.item(0).identifier, [...e.touches].length, String(e.touches), Object.keys(e.touches).join()].join()",
  "new FormDataEvent('x')",
  "new PromiseRejectionEvent('x', {})",
  "new SubmitEvent('x', { submitter: 5 })",
  "new CustomEvent('x', { detail: undefined }).detail",
  "const e = new Event('x'); e.cancelBubble = true; let n = 0; b.addEventListener('x', () => n++); b.dispatchEvent(e); n + '' + e.cancelBubble",
  "const e = new Event('x'); e.preventDefault(); e.stopPropagation(); [e.defaultPrevented, e.cancelBubble].join()",
  "const l = []; document.addEventListener('y', e => l.push(e.eventPhase, e.target === document), { once: true }); document.dispatchEvent(new Event('y')); l.join()",
  "const l = []; window.addEventListener('y', e => l.push(e.eventPhase, e.target === window, e.composedPath().length), { once: true }); window.dispatchEvent(new Event('y')); l.join()",
  "const l = []; window.addEventListener('load', e => l.push('w'), { once: true }); b.dispatchEvent(new Event('load', { bubbles: true })); l.join() + '|'",
  "b.onclick = () => { throw new Error('q'); }; const l = []; window.onerror = m => { l.push(m); return true; }; b.click(); window.onerror = null; l.join()",
  "const l = []; window.addEventListener('error', e => { l.push(e.constructor.name, e.message, e.error.message, e.type, e.cancelable, e.bubbles); e.preventDefault(); }, { once: true }); b.onclick = () => { throw new TypeError('q'); }; b.click(); l.join()",
  "const c = new AbortController(); const l = []; c.signal.addEventListener('abort', e => l.push(e.type, e.isTrusted, e.target === c.signal)); c.signal.onabort = () => l.push('on'); c.abort(); l.join()",
  "const s = new Event('x').timeStamp; s <= performance.now() && s > performance.now() - 1000",
  "let r = ''; b.addEventListener('x', function () { r = arguments.length + '' + arguments[0].type; }); b.dispatchEvent(new Event('x')); r",
  "b.addEventListener(null, e => { window.t0 = e.type; }); b.dispatchEvent(new Event('null')); window.t0",
  "b.onclick = 'x'; String(b.onclick)",
  "const f = () => 1; b.onclick = f; b.getAttribute('onclick') + (b.onclick === f)",
  "b.setAttribute('onclick', 'window.z = 1'); b.removeAttribute('onclick'); String(b.onclick)",
  "b.setAttribute('onclick', 'return false'); const e = new MouseEvent('click', { cancelable: true }); b.dispatchEvent(e); e.defaultPrevented",
  "const e = document.createEvent('BeforeUnloadEvent'); e.returnValue + '|' + (e.returnValue = 5, e.returnValue) + typeof e.returnValue",
  "const x = document.createElement('p'); let n = 0; x.addEventListener('q', () => n++); const y = x.cloneNode(); y.dispatchEvent(new Event('q')); x.dispatchEvent(new Event('q')); n",
  "const s = b.dispatchEvent(new Event('x', { cancelable: true })); s"
];

export function main() {
  const page: any = window;
  const read = document.createElement("script");
  read.textContent =
    "window.members = (name) => { const C = window[name]; if (!C) return 'none'; const own = Object.getOwnPropertyNames(C.prototype).filter(n => n !== 'constructor').sort().join(' '); let e; try { e = new C('x', name === 'PromiseRejectionEvent' ? { promise: Promise.resolve() } : {}); } catch (x) { return Object.getPrototypeOf(C).name + ': ' + own + ' ! ' + x.message; } return Object.getPrototypeOf(C).name + ': ' + own.split(' ').map(n => { const v = e[n]; return n + '=' + (typeof v === 'function' ? 'f' : typeof v === 'number' && n === 'timeStamp' ? 'n' : v && typeof v === 'object' ? v.constructor.name : v); }).join(' '); };";
  document.head.append(read);
  for (const name of CLASSES) {
    const script = document.createElement("script");
    script.textContent =
      "try { window.got = window.members('" +
      name +
      "'); } catch (e) { window.got = String(e); }";
    document.head.append(script);
    print(name + " < " + String(page.got));
  }
  for (const text of TESTS) {
    document.body.innerHTML =
      "<div id=p><i id=i>x</i></div><div id=b><input id=q></div>";
    const script = document.createElement("script");
    const at = text.lastIndexOf("; ");
    const code =
      at < 0 || text.startsWith("[") || text.startsWith("'")
        ? "return " + text
        : text.slice(0, at) + "; return " + text.slice(at + 2);
    script.textContent =
      "window.got = (function () { const [p, i, b, q] = ['p', 'i', 'b', 'q'].map(x => document.getElementById(x)); try { " +
      code +
      "; } catch (e) { return e.name + ': ' + e.message; } })();";
    page.got = "nothing";
    document.head.append(script);
    print(text + " => " + String(page.got));
  }
}
