#!/usr/bin/env python3
"""The events of a page: classes, listeners, the way through the page, focus and clicks."""
from js_json_adapter import run

EXPECTED = r'''Event < : AT_TARGET=2 BUBBLING_PHASE=3 CAPTURING_PHASE=1 NONE=0 bubbles=false cancelBubble=false cancelable=false composed=false composedPath=f currentTarget=null defaultPrevented=false eventPhase=0 initEvent=f preventDefault=f returnValue=true srcElement=null stopImmediatePropagation=f stopPropagation=f target=null timeStamp=n type=x
UIEvent < Event: detail=0 initUIEvent=f pseudoTarget=null sourceCapabilities=null view=null which=0
MouseEvent < UIEvent: altKey=false button=0 buttons=0 clientX=0 clientY=0 ctrlKey=false fromElement=null getModifierState=f initMouseEvent=f layerX=0 layerY=0 metaKey=false movementX=0 movementY=0 offsetX=0 offsetY=0 pageX=0 pageY=0 relatedTarget=null screenX=0 screenY=0 shiftKey=false toElement=null x=0 y=0
PointerEvent < MouseEvent: altitudeAngle=1.5707963267948966 azimuthAngle=0 getCoalescedEvents=f getPredictedEvents=f height=1 isPrimary=false persistentDeviceId=0 pointerId=0 pointerType= pressure=0 tangentialPressure=0 tiltX=0 tiltY=0 twist=0 width=1
DragEvent < MouseEvent: dataTransfer=null
WheelEvent < MouseEvent: DOM_DELTA_LINE=1 DOM_DELTA_PAGE=2 DOM_DELTA_PIXEL=0 deltaMode=0 deltaX=0 deltaY=0 deltaZ=0 momentum=false wheelDelta=0 wheelDeltaX=0 wheelDeltaY=0
KeyboardEvent < UIEvent: DOM_KEY_LOCATION_LEFT=1 DOM_KEY_LOCATION_NUMPAD=3 DOM_KEY_LOCATION_RIGHT=2 DOM_KEY_LOCATION_STANDARD=0 altKey=false charCode=0 code= ctrlKey=false getModifierState=f initKeyboardEvent=f isComposing=false key= keyCode=0 location=0 metaKey=false repeat=false shiftKey=false
InputEvent < UIEvent: data=null dataTransfer=null getTargetRanges=f inputType= isComposing=false
FocusEvent < UIEvent: relatedTarget=null
CompositionEvent < UIEvent: data= initCompositionEvent=f
TouchEvent < UIEvent: altKey=false changedTouches=TouchList ctrlKey=false metaKey=false shiftKey=false targetTouches=TouchList touches=TouchList
ClipboardEvent < Event: clipboardData=null
CustomEvent < Event: detail=null initCustomEvent=f
MessageEvent < Event: data=null initMessageEvent=f lastEventId= origin= ports=Array source=null userActivation=null
ErrorEvent < Event: colno=0 error=undefined filename= lineno=0 message=
ProgressEvent < Event: lengthComputable=false loaded=0 total=0
PromiseRejectionEvent < Event: promise=Promise reason=undefined
StorageEvent < Event: initStorageEvent=f key=null newValue=null oldValue=null storageArea=null url=
HashChangeEvent < Event: newURL= oldURL=
PopStateEvent < Event: hasUAVisualTransition=false state=null
PageTransitionEvent < Event: persisted=false
SubmitEvent < Event: submitter=null
FormDataEvent < Event: formData ! Failed to construct 'FormDataEvent': Failed to read the 'formData' property from 'FormDataEventInit': Required member is undefined.
ToggleEvent < Event: newState= oldState= source=null
TransitionEvent < Event: animation=null elapsedTime=0 propertyName= pseudoElement= pseudoTarget=null
AnimationEvent < Event: animation=null animationName= elapsedTime=0 pseudoElement= pseudoTarget=null
CloseEvent < Event: code=0 reason= wasClean=false
TrackEvent < Event: track=null
MediaQueryListEvent < Event: matches=false media=
SecurityPolicyViolationEvent < Event: blockedURI= columnNumber=0 disposition=enforce documentURI= effectiveDirective= lineNumber=0 originalPolicy= referrer= sample= sourceFile= statusCode=0 violatedDirective=
BeforeUnloadEvent < Event: returnValue ! Failed to construct 'BeforeUnloadEvent': Illegal constructor
CommandEvent < Event: command= source=null
ContentVisibilityAutoStateChangeEvent < Event: skipped=false
new Event('a', { bubbles: true, cancelable: true, composed: true }).composed + '' + new Event('a').returnValue + new Event('a').srcElement + new Event(5).type + new Event(null).type => truetruenull5null
new Event() => TypeError: Failed to construct 'Event': 1 argument required, but only 0 present.
new Event('x', 5) => TypeError: Failed to construct 'Event': The provided value is not of type 'EventInit'.
new Event('x', null).type => x
const e = new Event('x'); e.returnValue = false; e.defaultPrevented + '' + e.returnValue => falsetrue
const e = new Event('x', { cancelable: true }); e.returnValue = false; e.defaultPrevented + '' + e.returnValue => truefalse
const e = document.createEvent('Event'); e.initEvent('hi', true, true); [e.type, e.bubbles, e.cancelable, e.isTrusted].join() => hi,true,true,false
const e = document.createEvent('CustomEvent'); e.initCustomEvent('hi', true, false, 7); [e.type, e.bubbles, e.detail].join() => hi,true,7
const e = document.createEvent('MouseEvents'); e.initMouseEvent('click', true, true, window, 1, 2, 3, 4, 5, true, false, true, false, 1, null); [e.type, e.detail, e.screenX, e.clientY, e.ctrlKey, e.altKey, e.shiftKey, e.button, e.view === window].join() => click,1,2,5,true,false,true,1,true
const e = document.createEvent('KeyboardEvent'); e.initKeyboardEvent('keydown', true, true, window, 'a'); [e.type, e.key].join() => keydown,
const e = document.createEvent('UIEvent'); e.initUIEvent('x', true, true, window, 3); [e.type, e.detail].join() => x,3
document.createEvent('Event').type + '|'; b.dispatchEvent(document.createEvent('Event')) => InvalidStateError: Failed to execute 'dispatchEvent' on 'EventTarget': The event provided is uninitialized.
[Event.NONE, Event.CAPTURING_PHASE, Event.AT_TARGET, Event.BUBBLING_PHASE, new Event('x').AT_TARGET].join() => 0,1,2,3,2
const log = []; const h = { handleEvent(e) { log.push(this === h, e.type); } }; b.addEventListener('x', h); b.dispatchEvent(new Event('x')); b.removeEventListener('x', h); b.dispatchEvent(new Event('x')); log.join() => true,x
const log = []; b.addEventListener('x', function (e) { log.push(this === b, e.currentTarget === b, e.target === b, e.srcElement === b, e.eventPhase); }); const e = new Event('x'); b.dispatchEvent(e); log.push(e.currentTarget, e.eventPhase, e.target === b); log.join() => true,true,true,true,2,,0,true
const log = []; for (const [n, c] of [['p', true], ['p', false], ['i', true], ['i', false], ['p', true]]) document.getElementById(n).addEventListener('x', e => log.push(n + c + e.eventPhase), c); i.dispatchEvent(new Event('x', { bubbles: true })); i.dispatchEvent(new Event('x')); log.join() => ptrue1,ptrue1,itrue2,ifalse2,pfalse3,ptrue1,ptrue1,itrue2,ifalse2
const log = []; b.addEventListener('x', e => { log.push(1); e.stopImmediatePropagation(); }); b.addEventListener('x', () => log.push(2)); p.addEventListener('x', () => log.push(3)); b.dispatchEvent(new Event('x', { bubbles: true })); log.join() => 1
const log = []; i.addEventListener('x', e => { log.push(e.cancelBubble); e.stopPropagation(); log.push(e.cancelBubble); }); p.addEventListener('x', () => log.push(3)); i.dispatchEvent(new Event('x', { bubbles: true })); log.join() => false,true
const log = []; i.addEventListener('x', e => { log.push(...e.composedPath().map(n => n.id || n.nodeName || (n === window ? 'window' : '?'))); }); const e = new Event('x'); i.dispatchEvent(e); log.push(e.composedPath().length); log.join() => i,p,BODY,HTML,#document,window,0
let n = 0; b.addEventListener('x', () => n++, { once: true }); b.dispatchEvent(new Event('x')); b.dispatchEvent(new Event('x')); n => 1
let n = 0; const f = () => n++; b.addEventListener('x', f); b.addEventListener('x', f); b.addEventListener('x', f, true); b.addEventListener('x', f, { capture: false, passive: true }); b.dispatchEvent(new Event('x')); b.removeEventListener('x', f); b.dispatchEvent(new Event('x')); n => 3
let n = 0; const c = new AbortController(); b.addEventListener('x', () => n++, { signal: c.signal }); b.dispatchEvent(new Event('x')); c.abort(); b.dispatchEvent(new Event('x')); n => 1
const e = new Event('x', { cancelable: true }); b.addEventListener('x', e => e.preventDefault()); b.dispatchEvent(e) + '' + e.defaultPrevented => falsetrue
b.addEventListener('x', 5) => TypeError: Failed to execute 'addEventListener' on 'EventTarget': parameter 2 is not of type 'Object'.
b.addEventListener('x', null) => undefined
b.addEventListener('x') => TypeError: Failed to execute 'addEventListener' on 'EventTarget': 2 arguments required, but only 1 present.
b.dispatchEvent() => TypeError: Failed to execute 'dispatchEvent' on 'EventTarget': 1 argument required, but only 0 present.
b.dispatchEvent({}) => TypeError: Failed to execute 'dispatchEvent' on 'EventTarget': parameter 1 is not of type 'Event'.
b.dispatchEvent(null) => TypeError: Failed to execute 'dispatchEvent' on 'EventTarget': parameter 1 is not of type 'Event'.
Object.getOwnPropertyDescriptor(Event.prototype, 'cancelBubble').set.call({}, true) => TypeError: Illegal invocation
const e = new Event('x'); let m = ''; b.addEventListener('x', () => { try { b.dispatchEvent(e); } catch (x) { m = x.name + x.message; } }); b.dispatchEvent(e); m => InvalidStateErrorFailed to execute 'dispatchEvent' on 'EventTarget': The event is already being dispatched.
const log = []; b.onclick = function (e) { log.push(this === b, e.type); return false; }; const e = new MouseEvent('click', { cancelable: true }); b.dispatchEvent(e); log.push(e.defaultPrevented, typeof b.onclick, b.onmousedown); log.join() => true,click,true,function,
const log = []; b.addEventListener('x', () => log.push(1)); b.onx = () => log.push(2); b.dispatchEvent(new Event('x')); log.join() => 1
const log = []; b.onclick = () => log.push('a'); b.addEventListener('click', () => log.push('b')); b.onclick = () => log.push('c'); b.click(); b.onclick = null; b.click(); log.join() => c,b,b
b.setAttribute('onclick', 'window.seen = [this === event.currentTarget, event.type].join()'); b.click(); window.seen => true,click
b.onclick = 5; b.onclick + '|' + (b.onclick = {}, b.onclick) => null|[object Object]
const log = []; b.addEventListener('click', e => log.push(e.constructor.name, e.isTrusted, e.bubbles, e.cancelable, e.composed, e.detail, e.view === window, e.button)); b.click(); log.join() => PointerEvent,false,true,true,true,0,true,0
const log = []; q.addEventListener('focus', e => log.push(e.constructor.name, e.type, e.relatedTarget, e.bubbles)); q.addEventListener('focusin', e => log.push(e.type, e.bubbles)); q.addEventListener('blur', e => log.push(e.type)); q.focus(); q.blur(); log.join() => FocusEvent,focus,,false,focusin,true,blur
const log = []; const t = new EventTarget(); t.addEventListener('x', function (e) { log.push(this === t, e.target === t, e.composedPath().length); }); t.dispatchEvent(new Event('x')); log.join() => true,true,1
class A extends Event { constructor() { super('my'); this.n = 5; } get two() { return 2; } }; const e = new A(); let s = ''; b.addEventListener('my', e => { s = [e.n, e.two, e instanceof A, e.type].join(); }); b.dispatchEvent(e); s => 5,2,true,my
class T extends EventTarget { go() { this.dispatchEvent(new CustomEvent('go', { detail: 3 })); } }; const t = new T(); let s; t.addEventListener('go', e => { s = e.detail + '' + (e.target === t); }); t.go(); s => 3true
const e = new KeyboardEvent('keydown', { key: 'a', code: 'KeyA', keyCode: 65, ctrlKey: true, repeat: true, location: 1 }); [e.keyCode, e.which, e.charCode, e.repeat, e.isComposing, e.location, e.getModifierState('Control'), e.getModifierState('Shift')].join() => 65,65,0,true,false,1,true,false
const e = new MouseEvent('x', { clientX: 5, clientY: 6, screenX: 7, relatedTarget: b, button: 2, buttons: 3, movementX: 4 }); [e.x, e.y, e.pageX, e.offsetX, e.screenX, e.relatedTarget === b, e.which, e.movementX, e.layerX, e.getModifierState('Alt')].join() => 5,6,5,5,7,true,3,4,5,false
const e = new WheelEvent('wheel', { deltaY: 5, deltaMode: 1 }); [e.deltaX, e.deltaY, e.deltaZ, e.deltaMode, e.wheelDelta, WheelEvent.DOM_DELTA_LINE, e instanceof MouseEvent].join() => 0,5,0,1,5,1,true
const e = new PointerEvent('x', { pointerId: 3, pressure: .5, isPrimary: true }); [e.pointerId, e.pressure, e.width, e.isPrimary, e.pointerType, e.tiltX, e.getCoalescedEvents().length].join() => 3,0.5,1,true,,0,0
const a = new PointerEvent('pointermove'); const b = new PointerEvent('pointermove'); const samples = [a]; const e = new PointerEvent('pointermove', { coalescedEvents: samples, predictedEvents: [b] }); samples.pop(); const c = e.getCoalescedEvents(); const first = c.pop(); [first === a, e.getCoalescedEvents().length, e.getPredictedEvents()[0] === b, 'coalescedEvents' in e].join() => true,1,true,false
new PointerEvent('x', { predictedEvents: [{}] }) => TypeError: Failed to construct 'PointerEvent': Failed to read the 'predictedEvents' property from 'PointerEventInit': Failed to convert value to 'PointerEvent'.
new InputEvent('x', { targetRanges: [{}] }) => TypeError: Failed to construct 'InputEvent': Failed to read the 'targetRanges' property from 'InputEventInit': Failed to convert value to 'StaticRange'.
const span = new StaticRange({ startContainer: i.firstChild, startOffset: 1, endContainer: i.firstChild, endOffset: 0 }); const e = new InputEvent('beforeinput', { targetRanges: [span] }); const r = e.getTargetRanges()[0]; [r.startOffset, r.endOffset, 'targetRanges' in e].join() => 0,0,false
const e = new InputEvent('input', { data: 'a', inputType: 'insertText' }); [e.data, e.inputType, e.isComposing, e.dataTransfer, e.detail].join() => a,insertText,false,,0
const e = new ErrorEvent('error', { message: 'm', filename: 'f', lineno: 3, colno: 4, error: 5 }); [e.message, e.filename, e.lineno, e.colno, e.error].join() => m,f,3,4,5
const e = new ProgressEvent('p', { loaded: 1, total: 2, lengthComputable: true }); [e.loaded, e.total, e.lengthComputable].join() => 1,2,true
new PromiseRejectionEvent('x') => TypeError: Failed to construct 'PromiseRejectionEvent': 2 arguments required, but only 1 present.
const e = new PromiseRejectionEvent('x', { promise: Promise.resolve(1), reason: 4 }); e.reason => 4
const e = new TouchEvent('touchstart', { touches: [new Touch({ identifier: 1, target: b, clientX: 5 })] }); [e.touches.length, e.touches[0].clientX, e.changedTouches.length].join() => 1,5,0
const e = new TransitionEvent('x', { propertyName: 'top', elapsedTime: 2 }); const f = new AnimationEvent('y', { animationName: 'z' }); [e.propertyName, e.elapsedTime, e.pseudoElement, f.animationName].join() => top,2,,z
const e = new FormDataEvent('formdata', { formData: new FormData() }); e.formData instanceof FormData => true
const e = new MessageEvent('message', { data: { a: 1 }, origin: 'o' }); [e.data.a, e.origin, e.source, e.ports.length, Object.isFrozen(e.ports)].join() => 1,o,,0,true
const e = new Event('x'); [Object.keys(e).join(), JSON.stringify(e), e.hasOwnProperty('type'), 'type' in e, 'type' in Event.prototype].join('|') => isTrusted|{"isTrusted":false}|false|true|true
const k = []; for (const n in new CustomEvent('x')) k.push(n); k.join() => isTrusted,detail,initCustomEvent,type,target,currentTarget,eventPhase,bubbles,cancelable,defaultPrevented,composed,timeStamp,srcElement,returnValue,cancelBubble,NONE,CAPTURING_PHASE,AT_TARGET,BUBBLING_PHASE,composedPath,initEvent,preventDefault,stopImmediatePropagation,stopPropagation
Object.prototype.toString.call(new MouseEvent('x')) + new MouseEvent('x') => [object MouseEvent][object MouseEvent]
typeof new Event('x').timeStamp + (new Event('x').timeStamp > 0) => numbertrue
const log = []; window.addEventListener('x', e => log.push(e.currentTarget === window, e.eventPhase)); document.addEventListener('x', e => log.push('d')); i.dispatchEvent(new Event('x', { bubbles: true })); log.join() => d,true,3
const log = []; document.addEventListener('x', e => { log.push(e.target.id, e.composedPath()[0].id); }, { once: true }); const h = b.attachShadow({ mode: 'open' }); h.innerHTML = '<u id=u></u>'; h.firstChild.addEventListener('x', e => log.push(e.target.id)); h.firstChild.dispatchEvent(new Event('x', { bubbles: true, composed: true })); log.join() => u,b,u
const log = []; window.onerror = (m, f, l, c, e) => { log.push(typeof m, typeof f, typeof l, e && e.message); return true; }; b.addEventListener('x', () => { throw new Error('bad'); }); b.addEventListener('x', () => log.push('next')); b.dispatchEvent(new Event('x')); window.onerror = null; log.join() => string,string,number,bad,next
window.event + '|' + (() => { let s; b.addEventListener('x', e => { s = window.event === e; }); b.dispatchEvent(new Event('x')); return s; })() + window.event => undefined
'BeforeUnloadEvent CompositionEvent CustomEvent DeviceMotionEvent DragEvent Event Events FocusEvent HashChangeEvent HTMLEvents InputEvent KeyboardEvent KeyEvents MessageEvent MouseEvent MouseEvents PointerEvent StorageEvent SVGEvents TextEvent TouchEvent UIEvent UIEvents WheelEvent ProgressEvent ErrorEvent PopStateEvent CloseEvent TransitionEvent AnimationEvent MutationEvent SubmitEvent'.split(' ').map(n => { try { return n + ':' + document.createEvent(n.toLowerCase()).constructor.name; } catch (e) { return n + '-'; } }).join(' ') => BeforeUnloadEvent:BeforeUnloadEvent CompositionEvent:CompositionEvent CustomEvent:CustomEvent DeviceMotionEvent:DeviceMotionEvent DragEvent:DragEvent Event:Event Events:Event FocusEvent:FocusEvent HashChangeEvent:HashChangeEvent HTMLEvents:Event InputEvent- KeyboardEvent:KeyboardEvent KeyEvents- MessageEvent:MessageEvent MouseEvent:MouseEvent MouseEvents:MouseEvent PointerEvent- StorageEvent:StorageEvent SVGEvents:Event TextEvent:TextEvent TouchEvent- UIEvent:UIEvent UIEvents:UIEvent WheelEvent- ProgressEvent- ErrorEvent- PopStateEvent- CloseEvent- TransitionEvent:TransitionEvent AnimationEvent- MutationEvent- SubmitEvent-
document.createEvent('foo') => NotSupportedError: Failed to execute 'createEvent' on 'Document': The provided event type ('foo') is invalid.
new UIEvent('x', { view: 5 }) => TypeError: Failed to construct 'UIEvent': Failed to read the 'view' property from 'UIEventInit': Failed to convert value to 'Window'.
new MouseEvent('x', { relatedTarget: 5 }) => TypeError: Failed to construct 'MouseEvent': Failed to read the 'relatedTarget' property from 'MouseEventInit': Failed to convert value to 'EventTarget'.
new MouseEvent('x', 5) => TypeError: Failed to construct 'MouseEvent': The provided value is not of type 'MouseEventInit'.
new UIEvent('x', { view: window }).view === window => true
const e = new MouseEvent('x', { clientX: 5.7, clientY: -5.7, screenX: 1.5, movementX: 2.5, button: 1.9, detail: '3' }); [e.clientX, e.clientY, e.screenX, e.movementX, e.button, e.detail, e.x, e.pageX].join() => 5,-6,1,2,1,3,5,5
const e = new PointerEvent('x', { clientX: 5.7, width: 2.5, tiltX: 3.5, pressure: 2 }); [e.clientX, e.width, e.tiltX, e.pressure, e.x, e.pageX, e.offsetX].join() => 5.7,2.5,3,2,5.7,5.7,5.7
const e = new MouseEvent('x'); [e.which, e.button, e.toElement, e.fromElement].join() => 1,0,,
const l = []; b.addEventListener('mouseout', e => l.push(e.toElement === p, e.fromElement === b)); b.dispatchEvent(new MouseEvent('mouseout', { relatedTarget: p })); l.join() => true,true
const e = new MouseEvent('x', { modifierCapsLock: true, metaKey: true }); [e.getModifierState('CapsLock'), e.getModifierState('Meta'), e.getModifierState('NumLock')].join() => true,true,false
const e = new Event('x'); e.initEvent('y', true, true); [e.type, e.bubbles].join() => y,true
document.createEvent('Event').initEvent() => TypeError: Failed to execute 'initEvent' on 'Event': 1 argument required, but only 0 present.
const e = document.createEvent('MessageEvent'); e.initMessageEvent('m', false, true, 5, 'o', 'i', null, []); [e.data, e.origin, e.lastEventId, e.cancelable].join() => 5,o,i,true
const e = document.createEvent('StorageEvent'); e.initStorageEvent('m', false, true, 'k', 'a', 'b', 'u', null); [e.key, e.oldValue, e.newValue, e.url].join() => k,a,b,u
const e = document.createEvent('CompositionEvent'); e.initCompositionEvent('m', false, true, null, 'k'); e.data => k
const e = new Event('x', { cancelable: true }); const l = []; b.addEventListener('x', e => { e.initEvent('z'); l.push(e.type); }); b.dispatchEvent(e); l.join() => x
Object.getOwnPropertyDescriptor(new Event('x'), 'isTrusted').configurable + '' + typeof Object.getOwnPropertyDescriptor(new Event('x'), 'isTrusted').get => falsefunction
Object.getOwnPropertyDescriptor(Event.prototype, 'type').enumerable + '' + Object.getOwnPropertyDescriptor(Event.prototype, 'type').set + Object.getOwnPropertyDescriptor(Event.prototype, 'type').get.name => trueundefinedget type
Event.prototype.type => TypeError: Illegal invocation
Object.getOwnPropertyDescriptor(Event.prototype, 'type').get.call({}) => TypeError: Illegal invocation
Event.prototype.preventDefault.call({}) => TypeError: Illegal invocation
Event.length + '' + MouseEvent.length + Event.name + PromiseRejectionEvent.length => 11Event2
Object.getPrototypeOf(MouseEvent) === UIEvent && Object.getPrototypeOf(MouseEvent.prototype) === UIEvent.prototype => true
Object.keys(new EventTarget()).length + '' + new EventTarget() => 0[object EventTarget]
class T extends EventTarget { constructor() { super(); this.a = 1; } onplay() { this.a = 2; } }; const t = new T(); t.dispatchEvent(new Event('play')); t.a + Object.keys(t).join() => 1a
const log = []; b.onwebkitanimationend = e => log.push(e.type); b.addEventListener('webkitanimationend', () => log.push('listener')); b.dispatchEvent(new Event('webkitanimationend')); b.dispatchEvent(new Event('webkitAnimationEnd')); b.onwebkitanimationend = null; b.dispatchEvent(new Event('webkitAnimationEnd')); log.join() => listener,webkitAnimationEnd
let n = 0; window.onwebkittransitionend = () => n++; window.dispatchEvent(new Event('webkitTransitionEnd')); window.onwebkittransitionend = null; n => 1
let n = 0; b.ontouchstart = () => n++; b.onpointerrawupdate = () => n++; b.addEventListener('touchstart', () => n++); b.dispatchEvent(new Event('touchstart')); b.dispatchEvent(new Event('pointerrawupdate')); [n, window.navigator.maxTouchPoints, window.isSecureContext].join() => 1,0,false
const log = []; for (const t of ['copy', 'cut', 'paste']) { const key = 'on' + t; log.push(typeof window[key]); window[key] = () => log.push('unexpected'); window.addEventListener(t, () => log.push('listener'), { once: true }); b[key] = () => log.push(t); b.dispatchEvent(new Event(t, { bubbles: true })); b[key] = null; delete window[key]; }; log.join() => undefined,copy,listener,undefined,cut,listener,undefined,paste,listener
let n = 0; window.onfoo = () => n++; window.dispatchEvent(new Event('foo')); n => 0
let n = 0; window.onresize = () => n++; window.dispatchEvent(new Event('resize')); window.onresize = null; n => 1
const l = []; q.type = 'checkbox'; q.onchange = () => l.push('c'); q.oninput = () => l.push('i'); q.addEventListener('click', e => l.push(q.checked)); q.dispatchEvent(new MouseEvent('click', { bubbles: true, cancelable: true })); l.push(q.checked); q.dispatchEvent(new Event('click')); l.push(q.checked); l.join() => true,i,c,true,true,true
const l = []; q.type = 'checkbox'; q.addEventListener('click', e => { l.push(q.checked); e.preventDefault(); }); q.click(); l.push(q.checked); l.join() => true,false
const l = []; q.type = 'checkbox'; for (const n of ['click', 'input', 'change']) q.addEventListener(n, e => l.push(n, e.constructor.name, e.isTrusted, e.bubbles, e.cancelable, e.composed)); q.click(); l.join() => click,PointerEvent,false,true,true,true,input,Event,true,true,false,true,change,Event,true,true,false,false
const l = []; b.innerHTML = '<input id=r><input id=s>'; for (const n of ['focus', 'blur', 'focusin', 'focusout']) for (const d of b.children) d.addEventListener(n, e => l.push(d.id + n + (e.relatedTarget && e.relatedTarget.id) + e.composed + (e.view === window))); b.children[0].focus(); b.children[1].focus(); l.join() => rfocusnulltruetrue,rfocusinnulltruetrue,rblurstruetrue,rfocusoutstruetrue,sfocusrtruetrue,sfocusinrtruetrue
const l = []; const t = new EventTarget(); const c = new AbortController(); c.abort(); t.addEventListener('x', () => l.push(1), { signal: c.signal }); t.dispatchEvent(new Event('x')); l.join() + '|' => |
const l = []; b.addEventListener('x', () => { l.push(1); b.addEventListener('x', () => l.push(2)); }); b.dispatchEvent(new Event('x')); l.join() => 1
const l = []; const f = () => l.push(2); b.addEventListener('x', () => { l.push(1); b.removeEventListener('x', f); }); b.addEventListener('x', f); b.dispatchEvent(new Event('x')); l.join() => 1
const l = []; b.addEventListener('x', () => l.push('b')); b.addEventListener('x', () => l.push('c'), true); b.dispatchEvent(new Event('x')); l.join() => c,b
const l = []; b.addEventListener('x', e => l.push(e.bubbles)); b.dispatchEvent(new Event('x', { bubbles: 1 })); l.join() => true
const h = b.attachShadow({ mode: 'closed' }); h.innerHTML = '<u id=u></u>'; const l = []; b.addEventListener('x', e => l.push(e.target.id, e.eventPhase, e.composedPath().length)); h.firstChild.addEventListener('x', e => l.push(e.target.id, e.composedPath().length)); h.firstChild.dispatchEvent(new Event('x', { bubbles: true, composed: true })); h.firstChild.dispatchEvent(new Event('x', { bubbles: true })); l.join() => u,7,b,2,5,u,2
const h = b.attachShadow({ mode: 'open' }); h.innerHTML = '<u id=u></u>'; const e = new Event('x', { bubbles: true }); h.firstChild.dispatchEvent(e); String(e.target) => null
const h = p.attachShadow({ mode: 'open' }); h.innerHTML = '<div id=w><slot></slot></div>'; const l = []; i.addEventListener('x', e => l.push(e.composedPath().map(n => n.id || n.nodeName || 'window').join())); i.dispatchEvent(new Event('x', { bubbles: true })); l.join() => i,SLOT,w,#document-fragment,p,BODY,HTML,#document,window
const l = []; b.addEventListener('message', e => l.push(e.data)); b.dispatchEvent(new MessageEvent('message', { data: 3, ports: [new MessageChannel().port1] })); l.join() => 3
new MessageEvent('m', { ports: 5 }) => TypeError: Failed to construct 'MessageEvent': Failed to read the 'ports' property from 'MessageEventInit': The provided value cannot be converted to a sequence.
new MessageEvent('m', { ports: [5] }) => TypeError: Failed to construct 'MessageEvent': Failed to read the 'ports' property from 'MessageEventInit': Failed to convert value to 'MessagePort'.
new Touch() => TypeError: Failed to construct 'Touch': 1 argument required, but only 0 present.
new Touch({ identifier: 1 }) => TypeError: Failed to construct 'Touch': Failed to read the 'target' property from 'TouchInit': Required member is undefined.
const t = new Touch({ identifier: 1, target: b }); [t.identifier, t.target === b, t.clientX, t.radiusX, t.force].join() => 1,true,0,0,0
const e = new TouchEvent('t', { touches: [new Touch({ identifier: 1, target: b })] }); [e.touches.item(0).identifier, [...e.touches].length, String(e.touches), Object.keys(e.touches).join()].join() => 1,1,[object TouchList],0
new FormDataEvent('x') => TypeError: Failed to construct 'FormDataEvent': 2 arguments required, but only 1 present.
new PromiseRejectionEvent('x', {}) => TypeError: Failed to construct 'PromiseRejectionEvent': Failed to read the 'promise' property from 'PromiseRejectionEventInit': Required member is undefined.
new SubmitEvent('x', { submitter: 5 }) => TypeError: Failed to construct 'SubmitEvent': Failed to read the 'submitter' property from 'SubmitEventInit': Failed to convert value to 'HTMLElement'.
new CustomEvent('x', { detail: undefined }).detail => null
const e = new Event('x'); e.cancelBubble = true; let n = 0; b.addEventListener('x', () => n++); b.dispatchEvent(e); n + '' + e.cancelBubble => 0false
const e = new Event('x'); e.preventDefault(); e.stopPropagation(); [e.defaultPrevented, e.cancelBubble].join() => false,true
const l = []; document.addEventListener('y', e => l.push(e.eventPhase, e.target === document), { once: true }); document.dispatchEvent(new Event('y')); l.join() => 2,true
const l = []; window.addEventListener('y', e => l.push(e.eventPhase, e.target === window, e.composedPath().length), { once: true }); window.dispatchEvent(new Event('y')); l.join() => 2,true,1
const l = []; window.addEventListener('load', e => l.push('w'), { once: true }); b.dispatchEvent(new Event('load', { bubbles: true })); l.join() + '|' => |
b.onclick = () => { throw new Error('q'); }; const l = []; window.onerror = m => { l.push(m); return true; }; b.click(); window.onerror = null; l.join() => Uncaught Error: q
const l = []; window.addEventListener('error', e => { l.push(e.constructor.name, e.message, e.error.message, e.type, e.cancelable, e.bubbles); e.preventDefault(); }, { once: true }); b.onclick = () => { throw new TypeError('q'); }; b.click(); l.join() => ErrorEvent,Uncaught TypeError: q,q,error,true,false
const c = new AbortController(); const l = []; c.signal.addEventListener('abort', e => l.push(e.type, e.isTrusted, e.target === c.signal)); c.signal.onabort = () => l.push('on'); c.abort(); l.join() => abort,true,true,on
const s = new Event('x').timeStamp; s <= performance.now() && s > performance.now() - 1000 => true
let r = ''; b.addEventListener('x', function () { r = arguments.length + '' + arguments[0].type; }); b.dispatchEvent(new Event('x')); r => 1x
b.addEventListener(null, e => { window.t0 = e.type; }); b.dispatchEvent(new Event('null')); window.t0 => null
b.onclick = 'x'; String(b.onclick) => null
const f = () => 1; b.onclick = f; b.getAttribute('onclick') + (b.onclick === f) => 1
b.setAttribute('onclick', 'window.z = 1'); b.removeAttribute('onclick'); String(b.onclick) => null
b.setAttribute('onclick', 'return false'); const e = new MouseEvent('click', { cancelable: true }); b.dispatchEvent(e); e.defaultPrevented => true
const e = document.createEvent('BeforeUnloadEvent'); e.returnValue + '|' + (e.returnValue = 5, e.returnValue) + typeof e.returnValue => |5string
const x = document.createElement('p'); let n = 0; x.addEventListener('q', () => n++); const y = x.cloneNode(); y.dispatchEvent(new Event('q')); x.dispatchEvent(new Event('q')); n => 1
const s = b.dispatchEvent(new Event('x', { cancelable: true })); s => true
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_events.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS events of a page')


if __name__ == '__main__':
    main()
