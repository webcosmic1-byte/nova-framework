// ============================================================
//  tests/js/live.test.mjs — resources/live.js ka self-check
//
//  Node 20 par chalta hai (CI me nahi, haath se: `node tests/js/live.test.mjs`).
//  Ek chhota fake DOM banate hain (document / window / Event / fetch /
//  WebSocket) — koi jsdom, koi dependency nahi.
//
//  Har check fail hone par process exit code 1 deta hai; sab pass ho to
//  "ALL CHECKS PASSED" print hota hai.
// ============================================================

import { pathToFileURL } from 'node:url';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const LIVE_JS = path.resolve(HERE, '..', '..', 'resources', 'live.js');

// ---------- chhota check harness ----------
let passed = 0;
const failures = [];

function check(label, ok) {
  if (ok) {
    passed++;
  } else {
    failures.push(label);
    console.log('FAIL: ' + label);
  }
}
function checkEq(label, got, expected) {
  const ok = JSON.stringify(got) === JSON.stringify(expected);
  if (!ok) {
    console.log('   got: ' + JSON.stringify(got) + '\n   exp: ' + JSON.stringify(expected));
  }
  check(label, ok);
}

// ============================================================
//  fake DOM
// ============================================================
const VOID_TAGS = new Set(['br', 'img', 'input', 'hr', 'meta', 'link', 'area', 'base', 'col', 'embed', 'source', 'track', 'wbr']);

class FakeEvent {
  constructor(type, init = {}) {
    this.type = type;
    this.detail = init.detail;
    this.bubbles = init.bubbles !== false;
    this.target = null;
    this.currentTarget = null;
    this.defaultPrevented = false;
    this.propagationStopped = false;
    this.ctrlKey = !!init.ctrlKey;
    this.shiftKey = !!init.shiftKey;
    this.altKey = !!init.altKey;
    this.metaKey = !!init.metaKey;
    this.button = init.button || 0;
  }
  preventDefault() { this.defaultPrevented = true; }
  stopPropagation() { this.propagationStopped = true; }
}

class FakeNode {
  constructor(nodeType) {
    this.nodeType = nodeType;
    this.childNodes = [];
    this.parentNode = null;
    this._listeners = Object.create(null);
  }
  get firstChild() { return this.childNodes[0] || null; }
  get lastChild() { return this.childNodes[this.childNodes.length - 1] || null; }
  get nextSibling() {
    if (!this.parentNode) return null;
    const i = this.parentNode.childNodes.indexOf(this);
    return this.parentNode.childNodes[i + 1] || null;
  }
  appendChild(node) { return this.insertBefore(node, null); }
  insertBefore(node, ref) {
    if (node.parentNode) node.parentNode.removeChild(node);
    let idx = -1;
    if (ref) {
      idx = this.childNodes.indexOf(ref);
      if (idx === -1) throw new Error('insertBefore: reference child nahi hai');
    }
    if (idx === -1) this.childNodes.push(node);
    else this.childNodes.splice(idx, 0, node);
    node.parentNode = this;
    return node;
  }
  removeChild(node) {
    const i = this.childNodes.indexOf(node);
    if (i === -1) throw new Error('removeChild: ye child nahi hai');
    this.childNodes.splice(i, 1);
    node.parentNode = null;
    return node;
  }
  replaceChild(newNode, oldNode) {
    const i = this.childNodes.indexOf(oldNode);
    if (i === -1) throw new Error('replaceChild: ye child nahi hai');
    if (newNode.parentNode) newNode.parentNode.removeChild(newNode);
    newNode.parentNode = this;
    this.childNodes[i] = newNode;
    oldNode.parentNode = null;
    return oldNode;
  }
  contains(node) {
    let cur = node;
    while (cur) {
      if (cur === this) return true;
      cur = cur.parentNode;
    }
    return false;
  }
  addEventListener(type, fn, options) {
    if (typeof fn !== 'function') return;
    (this._listeners[type] || (this._listeners[type] = [])).push({ fn, once: !!(options && options.once) });
  }
  removeEventListener(type, fn) {
    const list = this._listeners[type];
    if (!list) return;
    const i = list.findIndex((l) => l.fn === fn);
    if (i !== -1) list.splice(i, 1);
  }
  dispatchEvent(event) {
    if (!event.target) event.target = this;
    let cur = this;
    while (cur) {
      event.currentTarget = cur;
      const list = (cur._listeners && cur._listeners[event.type]) || [];
      for (const entry of list.slice()) {
        if (entry.once) cur.removeEventListener(event.type, entry.fn);
        entry.fn.call(cur, event);
      }
      if (event.propagationStopped) break;
      if (event.bubbles === false) break;
      cur = cur.parentNode || null;
    }
    return !event.defaultPrevented;
  }
}

class FakeText extends FakeNode {
  constructor(value) {
    super(3);
    this.nodeValue = String(value);
  }
  get textContent() { return this.nodeValue; }
  set textContent(v) { this.nodeValue = String(v); }
  cloneNode() { return new FakeText(this.nodeValue); }
}

class FakeElement extends FakeNode {
  constructor(tag, ownerDocument) {
    super(1);
    this.tagName = String(tag).toUpperCase();
    this.nodeName = this.tagName;
    this.ownerDocument = ownerDocument;
    this.attributes = [];
    this.style = {};
    this.value = '';
    this.checked = false;
    this.multiple = false;
    this.scrollTop = 0;
    this.scrollLeft = 0;
  }
  getAttribute(name) {
    const a = this.attributes.find((x) => x.name === name);
    return a ? a.value : null;
  }
  hasAttribute(name) { return this.getAttribute(name) !== null; }
  setAttribute(name, value) {
    const a = this.attributes.find((x) => x.name === name);
    if (a) a.value = String(value);
    else this.attributes.push({ name: String(name), value: String(value) });
  }
  removeAttribute(name) {
    const i = this.attributes.findIndex((x) => x.name === name);
    if (i !== -1) this.attributes.splice(i, 1);
  }
  get children() { return this.childNodes.filter((n) => n.nodeType === 1); }
  get firstElementChild() { return this.children[0] || null; }
  get textContent() {
    return this.childNodes.map((n) => (n.nodeType === 3 ? n.nodeValue : (n.nodeType === 1 ? n.textContent : ''))).join('');
  }
  set textContent(v) {
    this.childNodes.forEach((n) => { n.parentNode = null; });
    this.childNodes = [];
    if (String(v) !== '') this.appendChild(new FakeText(v));
  }
  get innerHTML() {
    return this.childNodes.map((n) => serialize(n)).join('');
  }
  set innerHTML(html) {
    this.childNodes.forEach((n) => { n.parentNode = null; });
    this.childNodes = [];
    parseInto(String(html), this, this.ownerDocument);
  }
  cloneNode(deep) {
    const copy = new FakeElement(this.tagName, this.ownerDocument);
    for (const a of this.attributes) copy.setAttribute(a.name, a.value);
    copy.value = this.value;
    copy.checked = this.checked;
    if (deep) {
      for (const kid of this.childNodes) copy.appendChild(kid.cloneNode(true));
    }
    return copy;
  }
  focus() {
    if (this.ownerDocument) this.ownerDocument.activeElement = this;
  }
  matches(selector) {
    // sirf [attr] aur [attr="value"] — test ke liye kaafi
    const m = /^\[([^\]=]+)(?:=["']?([^"'\]]*)["']?)?\]$/.exec(selector.trim());
    if (!m) return false;
    const value = this.getAttribute(m[1]);
    if (value === null) return false;
    if (m[2] === undefined) return true;
    return value === m[2];
  }
  querySelectorAll(selector) {
    const out = [];
    const walk = (node) => {
      for (const kid of node.childNodes) {
        if (kid.nodeType === 1) {
          if (kid.matches(selector)) out.push(kid);
          walk(kid);
        }
      }
    };
    walk(this);
    return out;
  }
  querySelector(selector) { return this.querySelectorAll(selector)[0] || null; }
}

class FakeDocument extends FakeNode {
  constructor() {
    super(9);
    this.readyState = 'loading';   // runtime DOMContentLoaded ka intezaar karega
    this.activeElement = null;
    this.title = '';
    this.visibilityState = 'visible';
    this.documentElement = new FakeElement('html', this);
    this.head = new FakeElement('head', this);
    this.body = new FakeElement('body', this);
    this.documentElement.appendChild(this.head);
    this.documentElement.appendChild(this.body);
    this.documentElement.parentNode = this;
    this.childNodes = [this.documentElement];
  }
  createElement(tag) { return new FakeElement(tag, this); }
  createTextNode(text) { return new FakeText(text); }
  querySelectorAll(selector) { return this.documentElement.querySelectorAll(selector); }
  querySelector(selector) { return this.documentElement.querySelector(selector); }
  getElementById(id) {
    let found = null;
    const walk = (node) => {
      for (const kid of node.childNodes) {
        if (found) return;
        if (kid.nodeType === 1) {
          if (kid.getAttribute('id') === id) { found = kid; return; }
          walk(kid);
        }
      }
    };
    walk(this.documentElement);
    return found;
  }
  importNode(node, deep) { return node.cloneNode(!!deep); }
}

function serialize(node) {
  if (node.nodeType === 3) return node.nodeValue;
  if (node.nodeType === 8) return '<!--' + node.nodeValue + '-->';
  if (node.nodeType !== 1) return '';
  const attrs = node.attributes.map((a) => ' ' + a.name + '="' + a.value + '"').join('');
  const tag = node.tagName.toLowerCase();
  if (VOID_TAGS.has(tag)) return '<' + tag + attrs + '>';
  return '<' + tag + attrs + '>' + node.childNodes.map(serialize).join('') + '</' + tag + '>';
}

// ---------- bahut chhota HTML parser (test ke liye kaafi) ----------
function findTagEnd(html, start) {
  let quote = '';
  for (let i = start; i < html.length; i++) {
    const ch = html[i];
    if (quote) {
      if (ch === quote) quote = '';
      continue;
    }
    if (ch === '"' || ch === "'") { quote = ch; continue; }
    if (ch === '>') return i;
  }
  return html.length;
}

function parseInto(html, parent, doc) {
  const stack = [parent];
  let i = 0;
  const addText = (text) => {
    if (text === '') return;
    stack[stack.length - 1].appendChild(new FakeText(text));
  };
  while (i < html.length) {
    const lt = html.indexOf('<', i);
    if (lt === -1) { addText(html.slice(i)); break; }
    if (lt > i) addText(html.slice(i, lt));
    if (html.startsWith('<!--', lt)) {
      const end = html.indexOf('-->', lt);
      i = end === -1 ? html.length : end + 3;
      continue;
    }
    if (html.startsWith('</', lt)) {
      const gt = html.indexOf('>', lt);
      const name = html.slice(lt + 2, gt).trim().toLowerCase();
      for (let s = stack.length - 1; s >= 1; s--) {
        if (stack[s].tagName.toLowerCase() === name) { stack.length = s; break; }
      }
      i = gt + 1;
      continue;
    }
    const gt = findTagEnd(html, lt);
    const raw = html.slice(lt + 1, gt);
    const selfClosing = /\/\s*$/.test(raw);
    const body = selfClosing ? raw.replace(/\/\s*$/, '') : raw;
    const m = /^([a-zA-Z][\w:-]*)/.exec(body);
    if (!m) { i = gt + 1; continue; }
    const tag = m[1];
    const el = doc.createElement(tag);
    const rest = body.slice(tag.length);
    const attrRe = /([^\s=/>]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'=<>`]+)))?/g;
    let am;
    while ((am = attrRe.exec(rest))) {
      const value = am[2] !== undefined ? am[2] : (am[3] !== undefined ? am[3] : (am[4] !== undefined ? am[4] : ''));
      el.setAttribute(am[1], value);
    }
    stack[stack.length - 1].appendChild(el);
    if (!selfClosing && !VOID_TAGS.has(tag.toLowerCase())) stack.push(el);
    i = gt + 1;
  }
}

// ============================================================
//  globals + fakes
// ============================================================
const doc = new FakeDocument();

const windowListeners = Object.create(null);
const fakeWindow = Object.create(globalThis);
Object.assign(fakeWindow, {
  document: doc,
  CustomEvent: FakeEvent,
  WebSocket: undefined,
  fetch: undefined,
  confirm: () => true,
  location: { protocol: 'http:', host: 'localhost:8000', href: 'http://localhost:8000/' },
  addEventListener(type, fn) { (windowListeners[type] || (windowListeners[type] = [])).push(fn); },
  removeEventListener(type, fn) {
    const list = windowListeners[type];
    if (!list) return;
    const i = list.indexOf(fn);
    if (i !== -1) list.splice(i, 1);
  },
  dispatchEvent(event) {
    const list = windowListeners[event.type] || [];
    for (const fn of list.slice()) fn.call(fakeWindow, event);
    return true;
  }
});

// ---- fetch fake ----
const fetchCalls = [];
let responseQueue = [];     // entries: object | (req) => Promise<object>

function makeResponse(body) {
  return {
    ok: true,
    status: 200,
    json: async () => body,
    text: async () => JSON.stringify(body)
  };
}

async function fakeFetch(url, options) {
  const raw = options.body;
  fetchCalls.push({ url, options, body: typeof raw === 'string' ? JSON.parse(raw) : raw });
  const next = responseQueue.shift();
  let body;
  if (typeof next === 'function') body = await next(fetchCalls[fetchCalls.length - 1].body);
  else body = next === undefined ? { components: [] } : next;
  return makeResponse(body);
}
fakeWindow.fetch = fakeFetch;
fakeWindow.FormData = class FakeFormData {
  constructor() { this.fields = []; }
  append(k, v) { this.fields.push([k, v]); }
};

globalThis.window = fakeWindow;
globalThis.document = doc;

// ---- helpers ----
const b64 = (obj) => Buffer.from(JSON.stringify(obj), 'utf8').toString('base64');
const snapshotOf = (data, id, name) => b64({
  data,
  memo: { id, name, path: '/', method: 'GET', checksum: 'deadbeef' }
});

const settle = async (n = 4) => {
  for (let i = 0; i < n; i++) await new Promise((r) => setTimeout(r, 0));
};
const wait = (ms) => new Promise((r) => setTimeout(r, ms));
const el = (id) => doc.getElementById(id);

function click(id) {
  const node = el(id);
  node.dispatchEvent(new FakeEvent('click'));
}
function typeInto(id, value) {
  const node = el(id);
  node.value = value;
  node.dispatchEvent(new FakeEvent('input'));
}

// ============================================================
//  page HTML (boot se pehle body me daalna hai)
// ============================================================
const snapC1 = snapshotOf({ count: 5, name: '', age: 3, email: '' }, 'c1', 'counter');
const snapC2 = snapshotOf({ message: '-' }, 'c2', 'toaster');

// har response me poori component HTML bheji jaati hai (wire protocol: "full new HTML")
function c1Html(o = {}) {
  const opt = Object.assign({ count: '5', keep: 'keep', list: ['a', 'b'], name: '', age: '3', extra: false }, o);
  const items = opt.list.map((k) => `<li wire:key="${k}">${k.toUpperCase()}</li>`).join('');
  return `<div wire:id="c1" wire:name="counter" wire:snapshot="${snapC1}">` +
    `<span id="count" class="num">${opt.count}</span>` +
    `<button id="inc" wire:click="increment(1)">+1</button>` +
    `<button id="inc2" wire:click="increment(2)">+2</button>` +
    `<span id="load" wire:loading>Loading...</span>` +
    `<span id="loadcls" wire:loading.class="busy">x</span>` +
    `<input id="name" wire:model.live="name" value="${opt.name}">` +
    `<input id="age" wire:model.number="age" value="${opt.age}">` +
    `<p id="err" wire:error="email"></p>` +
    `<span id="shown" wire:show="count">show</span>` +
    `<span id="hidden" wire:hide="count">hide</span>` +
    `<div id="ignored" wire:ignore><span id="keep">${opt.keep}</span></div>` +
    `<button id="confirmbtn" wire:click="danger" wire:confirm="Pakka?">x</button>` +
    `<form id="f" wire:submit="save"><input id="t" name="t"></form>` +
    `<ul id="list">${items}</ul>` +
    (opt.extra ? '<span id="extra">naya</span>' : '') +
    `</div>`;
}
function c2Html() {
  return `<div wire:id="c2" wire:name="toaster" wire:snapshot="${snapC2}">` +
    `<span id="msg" wire:on:toast="show">-</span></div>`;
}

const c1Effects = (o = {}, extraEffects = {}) => ({ snapshot: snapC1, effects: Object.assign({ html: c1Html(o) }, extraEffects) });
const c2Effects = (extraEffects = {}) => ({ snapshot: snapC2, effects: Object.assign({ html: c2Html() }, extraEffects) });

doc.body.innerHTML = c1Html() + c2Html();

// ============================================================
//  runtime load
// ============================================================
await import(pathToFileURL(LIVE_JS).href);

const Live = fakeWindow.Live;
check('window.Live mila', !!Live && typeof Live.start === 'function');
check('window.$wire mila', typeof fakeWindow.$wire === 'function');

// config + hooks boot se pehle (runtime DOMContentLoaded par boot karega)
Live.config({ csrfToken: 'tok123', debug: false, ws: false, retry: true, retryBase: 10, retryMax: 40 });

// hooks jo hum count karte hain
const hookLog = [];
for (const name of ['component.init', 'request', 'response', 'error', 'commit', 'morph', 'morph.updated', 'dispatched']) {
  Live.hook(name, () => { hookLog.push(name); });
}

// boot trigger
doc.readyState = 'complete';
doc.dispatchEvent(new FakeEvent('DOMContentLoaded'));

// ============================================================
//  1. boot
// ============================================================
checkEq('boot: 2 components', Live.all().length, 2);
check('boot: Live.find("c1")', !!Live.find('c1') && Live.find('c1').name === 'counter');
check('boot: snapshot decode hua ($wire.count)', Live.find('c1').$wire.count === 5);
check('boot: component.init hook chala', hookLog.filter((h) => h === 'component.init').length === 2);
check('boot: wire:loading idle me hidden hai', el('load').style.display === 'none');
check('boot: wire:loading.class idle me nahi hai', (el('loadcls').getAttribute('class') || '') === '');

// ============================================================
//  2. $wire property access
// ============================================================
const wire = Live.find('c1').$wire;
checkEq('$wire.$get("count")', wire.$get('count'), 5);
checkEq('$wire.$el id', wire.$el.getAttribute('wire:id'), 'c1');
checkEq('$wire.$id', wire.$id, 'c1');
checkEq('$wire.$name', wire.$name, 'counter');

wire.count = 7;
checkEq('$wire.count = 7 -> data update', wire.$get('count'), 7);
wire.$set('name', 'Nova');
checkEq('$wire.$set("name", "Nova")', wire.$get('name'), 'Nova');

// ek commit -> updates me dono props
responseQueue.push({ components: [c1Effects({ count: '7' })] });
wire.$commit();
await settle();
checkEq('updates bheje gaye', fetchCalls[fetchCalls.length - 1].body.components[0].updates, { count: 7, name: 'Nova' });
checkEq('commit par calls khali', fetchCalls[fetchCalls.length - 1].body.components[0].calls, []);

// morph hua: naya html aaya to DOM badal gaya
checkEq('morph: #count text 7', el('count').textContent, '7');
check('morph: naya snapshot attribute set hua', el('count').parentNode.getAttribute('wire:snapshot') === snapC1);
check('morph hook chala', hookLog.includes('morph') && hookLog.includes('morph.updated'));

// ============================================================
//  3. wire:click -> call + request shape
// ============================================================
const before = fetchCalls.length;
click('inc');
await settle();
checkEq('click par ek request', fetchCalls.length, before + 1);

const req = fetchCalls[fetchCalls.length - 1];
checkEq('uri', req.url, '/live/message');
checkEq('method', req.options.method, 'POST');
checkEq('credentials', req.options.credentials, 'same-origin');
checkEq('X-CSRF-Token header', req.options.headers['X-CSRF-Token'], 'tok123');
checkEq('content-type', req.options.headers['Content-Type'], 'application/json');
checkEq('body._token', req.body._token, 'tok123');
checkEq('body.components[0].calls', req.body.components[0].calls, [{ method: 'increment', params: [1] }]);
check('body.components[0].snapshot base64 hai', typeof req.body.components[0].snapshot === 'string' && req.body.components[0].snapshot.length > 10);
check('hook request + commit chala', hookLog.includes('request') && hookLog.includes('commit'));

// ============================================================
//  4. batching — ek hi tick ke do click = ek hi request
// ============================================================
const beforeBatch = fetchCalls.length;
click('inc');
click('inc2');
await settle();
checkEq('batch: ek hi request', fetchCalls.length, beforeBatch + 1);
checkEq('batch: dono calls ek saath', fetchCalls[fetchCalls.length - 1].body.components[0].calls, [
  { method: 'increment', params: [1] },
  { method: 'increment', params: [2] }
]);

// ============================================================
//  5. in-flight request queue ko rok deti hai
// ============================================================
let releaseInFlight = null;
responseQueue.push(() => new Promise((resolve) => { releaseInFlight = () => resolve({ components: [] }); }));
const beforeFlight = fetchCalls.length;
click('inc');
await settle(2);
checkEq('in-flight: request gayi', fetchCalls.length, beforeFlight + 1);
check('in-flight: loading true hua', Live.find('c1').loading === true);
click('inc2');
await settle(2);
checkEq('in-flight: dusri request ruki', fetchCalls.length, beforeFlight + 1);
check('in-flight: wire:loading dikh gaya', el('load').style.display === '');
releaseInFlight();
await settle(6);
checkEq('in-flight: queue aage badhi', fetchCalls.length, beforeFlight + 2);
checkEq('in-flight: dusri request me wahi call', fetchCalls[fetchCalls.length - 1].body.components[0].calls, [{ method: 'increment', params: [2] }]);
check('in-flight: loading wapas false', Live.find('c1').loading === false);
check('in-flight: wire:loading phir hidden', el('load').style.display === 'none');

// ============================================================
//  6. effects: dispatches -> DOM event + Live.on + wire:on
// ============================================================
const windowEvents = [];
fakeWindow.addEventListener('toast', (e) => windowEvents.push(e.detail));
const liveEvents = [];
Live.on('toast', (detail) => liveEvents.push(detail));

responseQueue.push({
  components: [
    c1Effects({ count: '8' }, { dispatches: [{ name: 'toast', params: { message: 'hi' } }] }),
    c2Effects()
  ]
});
click('inc');
await settle();
checkEq('dispatch: window CustomEvent', windowEvents, [{ message: 'hi' }]);
checkEq('dispatch: Live.on listener', liveEvents, [{ message: 'hi' }]);
check('dispatch: hook "dispatched" chala', hookLog.includes('dispatched'));
// c2 ka wire:on:toast="show" -> call queue hui
await settle(4);
checkEq('dispatch: wire:on ne method call kiya', fetchCalls[fetchCalls.length - 1].body.components[0].calls, [{ method: 'show', params: [{ message: 'hi' }] }]);
checkEq('dispatch: wahi component c2 tha', fetchCalls[fetchCalls.length - 1].body.components[0].snapshot, snapC2);

// ============================================================
//  7. effects: errors
// ============================================================
const errorEvents = [];
Live.on('error', (detail) => errorEvents.push(detail));
responseQueue.push({
  components: [c1Effects({ count: '8' }, { errors: { email: ['Email galat hai'] } })]
});
click('inc');
await settle();
checkEq('errors: $wire.$errors', Live.find('c1').$wire.$errors, { email: ['Email galat hai'] });
checkEq('errors: Live.on("error")', errorEvents.length >= 1 && errorEvents[0].errors.email[0], 'Email galat hai');
checkEq('errors: wire:error element text', el('err').textContent, 'Email galat hai');
check('errors: wire:error element visible', el('err').style.display !== 'none');

// ============================================================
//  8. effects: redirect
// ============================================================
responseQueue.push({ components: [{ snapshot: snapC1, effects: { html: c1Html({ count: '8' }), redirect: '/dashboard' } }] });
click('inc');
await settle();
checkEq('redirect: location.href', fakeWindow.location.href, '/dashboard');

// ============================================================
//  9. wire:model (.live) aur .number
// ============================================================
const beforeModel = fetchCalls.length;
typeInto('name', 'Asha');
await settle();
checkEq('model.live: request gayi', fetchCalls.length, beforeModel + 1);
checkEq('model.live: updates', fetchCalls[fetchCalls.length - 1].body.components[0].updates, { name: 'Asha' });
checkEq('model.live: $wire.name', Live.find('c1').$wire.name, 'Asha');

const beforeNumber = fetchCalls.length;
typeInto('age', '42');
await settle();
checkEq('model.number (deferred): koi request nahi', fetchCalls.length, beforeNumber);
checkEq('model.number: number bana', Live.find('c1').$wire.age, 42);
Live.find('c1').$wire.$refresh();
await settle();
checkEq('model.number: refresh par update', fetchCalls[fetchCalls.length - 1].body.components[0].updates, { age: 42 });

// ============================================================
//  10. wire:confirm
// ============================================================
fakeWindow.confirm = () => false;
const beforeConfirm = fetchCalls.length;
click('confirmbtn');
await settle();
checkEq('confirm: false -> koi request nahi', fetchCalls.length, beforeConfirm);
fakeWindow.confirm = () => true;
click('confirmbtn');
await settle();
checkEq('confirm: true -> request gayi', fetchCalls.length, beforeConfirm + 1);
checkEq('confirm: method danger', fetchCalls[fetchCalls.length - 1].body.components[0].calls, [{ method: 'danger', params: [] }]);

// ============================================================
//  11. wire:ignore + wire:key morph
// ============================================================
const keepNode = el('keep');
const liA = el('list').children[0];
const liB = el('list').children[1];
const htmlIgnored = c1Html({ count: '8', keep: 'BADLA', list: ['b', 'a'] });
responseQueue.push({ components: [c1Effects({ count: '8', keep: 'BADLA', list: ['b', 'a'] })] });
click('inc');
await settle();
checkEq('wire:ignore: subtree nahi badla', el('keep').textContent, 'keep');
check('wire:ignore: wahi node object', el('keep') === keepNode);
checkEq('wire:key: reorder hua', el('list').children.map((n) => n.textContent), ['B', 'A']);
check('wire:key: wahi li node objects', el('list').children[0] === liB && el('list').children[1] === liA);
check('morph: naya node add hua (#inc wapas aaya)', !!el('inc'));

// ============================================================
//  12. Live.magic + $watch + $dispatch
// ============================================================
Live.magic('double', (component, n) => component.$wire.count * n);
checkEq('magic: $wire.$double(2)', Live.find('c1').$wire.$double(2), Live.find('c1').$wire.count * 2);

const watched = [];
wire.$watch('count', (value) => watched.push(value));
wire.count = 99;
checkEq('$watch chala', watched, [99]);

const selfEvents = [];
wire.$on('ping', (detail) => selfEvents.push(detail));
wire.$dispatch('ping', { a: 1 });
checkEq('$wire.$dispatch', selfEvents, [{ a: 1 }]);

// ============================================================
//  13. $toggle / $reset
// ============================================================
wire.$set('email', 'a@b.c');
checkEq('$set', wire.$get('email'), 'a@b.c');
const toggled = wire.$toggle('email');
checkEq('$toggle', toggled, false);
wire.$reset('email');
checkEq('$reset', wire.$get('email'), '');
// saari pending dirty state bhej do (agle test ka hisaab saaf rahe)
wire.$commit();
await settle();

// ============================================================
//  14. Live.batch -> ek hi request
// ============================================================
const beforeBatch2 = fetchCalls.length;
Live.batch(() => {
  wire.count = 1;
  wire.count = 2;
  wire.count = 3;
  wire.$commit();
});
await settle();
checkEq('Live.batch: ek hi request', fetchCalls.length, beforeBatch2 + 1);
checkEq('Live.batch: sirf aakhri value', fetchCalls[fetchCalls.length - 1].body.components[0].updates, { count: 3 });

// ============================================================
//  15. hook "request" false -> request cancel
// ============================================================
const off = Live.hook('request', () => false);
const beforeCancel = fetchCalls.length;
click('inc');
await settle();
checkEq('hook request=false: koi request nahi', fetchCalls.length, beforeCancel);
off();
click('inc');
await settle();
checkEq('hook hatne ke baad request gayi', fetchCalls.length, beforeCancel + 1);

// ============================================================
//  16. upload
// ============================================================
responseQueue.push({ components: [c1Effects({ count: '5' })] });
const uploadResult = await Live.upload('c1', 'photo', [{ name: 'a.png' }]);
const uploadCall = fetchCalls[fetchCalls.length - 1];
checkEq('upload: uri', uploadCall.url, '/live/upload');
checkEq('upload: property field', uploadCall.options.body.fields.find((f) => f[0] === 'property')[1], 'photo');
check('upload: snapshot field hai', uploadCall.options.body.fields.some((f) => f[0] === 'snapshot' && f[1] === snapC1));
checkEq('upload: file field', uploadCall.options.body.fields.filter((f) => f[0] === 'file').length, 1);
check('upload: response envelope apply hua', !!uploadResult && Array.isArray(uploadResult.components));

// ============================================================
//  17. offline + auto-retry
// ============================================================
const savedFetch = fakeWindow.fetch;
let failCount = 0;
fakeWindow.fetch = (url, options) => {
  if (failCount === 0) {
    failCount++;
    fetchCalls.push({ url, options, body: JSON.parse(options.body || '{}') });
    return Promise.reject(new Error('network down'));
  }
  return savedFetch(url, options);
};
const beforeOffline = fetchCalls.length;
Live.config({ retryBase: 100, retryMax: 100 });   // retry thoda dheere, taaki state saaf dikhe
click('inc');
await settle(2);
check('offline: Live.offline() true', Live.offline() === true);
checkEq('offline: pehla attempt fail', fetchCalls.length, beforeOffline + 1);
await wait(260);
check('offline: retry ke baad wapas online', Live.offline() === false);
check('offline: retry me request gayi', fetchCalls.length >= beforeOffline + 2);
fakeWindow.fetch = savedFetch;
Live.config({ retryBase: 10, retryMax: 40 });

// ============================================================
//  18. WebSocket transport
// ============================================================
const sockets = [];
class FakeWebSocket {
  constructor(url) {
    this.url = url;
    this.sent = [];
    sockets.push(this);
  }
  send(data) { this.sent.push(data); }
  close() { if (this.onclose) this.onclose({}); }
  // test se bulane ke liye
  open() { this.onopen && this.onopen({}); }
  reply(obj) { this.onmessage && this.onmessage({ data: JSON.stringify(obj) }); }
}
fakeWindow.WebSocket = FakeWebSocket;
Live.config({ ws: true, wsUri: 'ws://localhost:8000/live/ws' });
Live.connect();
checkEq('ws: socket khula', sockets.length, 1);
checkEq('ws: url', sockets[0].url, 'ws://localhost:8000/live/ws');
sockets[0].open();

const beforeWs = fetchCalls.length;
click('inc');
await settle(2);
checkEq('ws: fetch nahi hua', fetchCalls.length, beforeWs);
checkEq('ws: socket par message gaya', sockets[0].sent.length, 1);
const wsBody = JSON.parse(sockets[0].sent[0]);
checkEq('ws: wahi envelope', wsBody.components[0].calls, [{ method: 'increment', params: [1] }]);
sockets[0].reply({
  components: [c1Effects({ count: '4242' })]
});
await settle();
checkEq('ws: reply se morph hua', el('count').textContent, '4242');

// socket band -> fetch fallback
sockets[0].close();
Live.config({ ws: false });
const beforeFallback = fetchCalls.length;
click('inc');
await settle();
checkEq('ws band: fetch fallback', fetchCalls.length, beforeFallback + 1);

// ============================================================
//  19. wire:poll
// ============================================================
const pollRoot = doc.createElement('div');
pollRoot.setAttribute('wire:id', 'c3');
pollRoot.setAttribute('wire:name', 'ticker');
pollRoot.setAttribute('wire:snapshot', snapshotOf({ tick: 0 }, 'c3', 'ticker'));
pollRoot.innerHTML = '<span wire:poll.40ms></span>';
doc.body.appendChild(pollRoot);
Live.start();
checkEq('poll: naya component boot hua', Live.all().length, 3);
const beforePoll = fetchCalls.length;
await wait(130);
check('poll: interval par request aayi', fetchCalls.length > beforePoll);
checkEq('poll: default action $refresh', fetchCalls[fetchCalls.length - 1].body.components[0].calls, [{ method: '$refresh', params: [] }]);

// ============================================================
//  19b. wire:submit, wire:show / wire:hide, Live.cancel
// ============================================================
check('wire:show: truthy prop par visible', el('shown').style.display !== 'none');
check('wire:hide: truthy prop par hidden', el('hidden').style.display === 'none');

const beforeSubmit = fetchCalls.length;
const form = el('f');
const submitEvent = new FakeEvent('submit');
form.dispatchEvent(submitEvent);
await settle();
check('wire:submit: preventDefault hua', submitEvent.defaultPrevented === true);
checkEq('wire:submit: method save', fetchCalls[fetchCalls.length - 1].body.components[0].calls, [{ method: 'save', params: [] }]);
check('wire:submit: request gayi', fetchCalls.length === beforeSubmit + 1);

const beforeCancel2 = fetchCalls.length;
Live.find('c1').$wire.count = 123;
Live.cancel('c1');
await settle();
checkEq('Live.cancel: queued update drop', fetchCalls.length, beforeCancel2);
checkEq('Live.cancel: dirty khali', Object.keys(Live.find('c1').dirty).length, 0);

// ============================================================
//  20. stop() safai
// ============================================================
Live.stop();
checkEq('stop: components khali', Live.all().length, 0);
check('stop: Live.find null', Live.find('c1') === null);
const afterStop = fetchCalls.length;
click('inc');
await settle();
checkEq('stop: click par kuch nahi hua', fetchCalls.length, afterStop);

// ============================================================
//  summary
// ============================================================
console.log('checks: ' + (passed + failures.length) + ' | pass: ' + passed + ' | fail: ' + failures.length);
if (failures.length) {
  console.log('FAILED:');
  for (const f of failures) console.log('  - ' + f);
  process.exit(1);
}
console.log('ALL CHECKS PASSED');
