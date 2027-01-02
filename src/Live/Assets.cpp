// ============================================================
//  nova::Live::script() - browser runtime ka embedded text
//
//  YE FILE GENERATED HAI: resources/live.js se banti hai.
//  Embedded text byte-identical hona chahiye resources/live.js ke saath
//  (tests/Live/LiveAssetsTest.cpp yahi check karta hai).
//  JS ko badalna ho to resources/live.js badlo aur ye chunks dobara banao.
//
//  Ek hi bada literal kyun nahi? MSVC ka string-literal limit 65535 bytes
//  hai, isliye JS ko chhote chunks me todkar runtime par jodte hain.
// ============================================================

#include <nova/Live/Assets.hpp>

#include <cstddef>

namespace nova {
namespace Live {

namespace {

// JS ke chunks (order me). Har chunk raw string literal hai.
const char* const kLiveJsChunks[] = {
    // chunk 1 (5996 bytes)
    R"NOVAJS(/*!
 * nova::Live - browser runtime (wave 1, JS side)
 *
 * Plain vanilla ES2020, koi build step nahi, koi external library nahi
 * (na koi reactive framework, na koi DOM-diff helper, na bundler).
 * Poora runtime ek IIFE ke andar hai aur sirf `window.Live` par bahar aata
 * hai - koi global leak nahi.
 *
 * Ye file C++ me embed hoti hai (src/Live/Assets.cpp) aur `nova::Live::script()`
 * se milti hai - dono byte-identical rehni chahiye (LiveAssetsTest check karta hai).
 * Isliye is file me HTML ka script-closing tag likha hua nahi hai, taaki
 * scriptTag() isse seedha ek script element ke andar daal sake.
 */
(function () {
  'use strict';

  var root = typeof window !== 'undefined' ? window : null;
  var doc = typeof document !== 'undefined' ? document : null;
  if (!root || !doc) return;

  var VERSION = '0.1.0';

  // ============================================================
  //  config - Live.config({...}) se merge hota hai
  // ============================================================
  var config = {
    uri: '/live/message',       // update endpoint (POST JSON)
    wsUri: null,                // null = location se derive (/live/ws)
    uploadUri: '/live/upload',  // multipart file upload
    csrfToken: null,            // meta[name=csrf-token] se bhi aa jaata hai
    debug: false,               // true = har round-trip console par
    ws: true,                   // WebSocket try karein?
    wsTimeout: 15000,           // ws reply ka intezaar (ms), phir fetch fallback
    wsMaxAttempts: 5,           // reconnect ke attempts, uske baad chhod do
    retry: true,                // fail hone par auto-retry
    retryBase: 500,             // pehla retry delay (ms)
    retryMax: 15000,            // retry delay ka cap
    pollDefault: 2000           // wire:poll ka default interval
  };

  // user ne script se pehle window.LiveConfig diya ho to wo bhi maan lo
  if (root.LiveConfig && typeof root.LiveConfig === 'object') {
    for (var lcKey in root.LiveConfig) {
      if (Object.prototype.hasOwnProperty.call(root.LiveConfig, lcKey)) {
        config[lcKey] = root.LiveConfig[lcKey];
      }
    }
  }

  // ============================================================
  //  chhote helpers
  // ============================================================
  var hasOwn = function (obj, key) { return Object.prototype.hasOwnProperty.call(obj, key); };
  var isFn = function (v) { return typeof v === 'function'; };
  var isObj = function (v) { return v !== null && typeof v === 'object'; };
  var toArray = function (list) { return list ? Array.prototype.slice.call(list) : []; };
  var isEl = function (node) { return !!node && node.nodeType === 1; };

  function log() {
    if (!config.debug || !root.console) return;
    var args = toArray(arguments);
    args.unshift('[nova::live]');
    if (root.console.log) root.console.log.apply(root.console, args);
  }
  function warn() {
    if (!root.console || !root.console.warn) return;
    var args = toArray(arguments);
    args.unshift('[nova::live]');
    root.console.warn.apply(root.console, args);
  }
  function safeCall(fn, a, b, c) {
    if (!isFn(fn)) return undefined;
    try { return fn(a, b, c); } catch (e) { warn('listener me error:', e); return undefined; }
  }

  var nextTick = (function () {
    if (typeof queueMicrotask === 'function') return function (fn) { queueMicrotask(fn); };
    if (typeof Promise === 'function') return function (fn) { Promise.resolve().then(fn); };
    return function (fn) { setTimeout(fn, 0); };
  })();

  // ---- attribute helpers (fake DOM me bhi chalte hain) ----
  function attr(el, name) {
    if (!el || !el.getAttribute) return null;
    var v = el.getAttribute(name);
    return v === undefined ? null : v;
  }
  function setAttr(el, name, value) {
    if (el && el.setAttribute) el.setAttribute(name, value);
  }
  function removeAttr(el, name) {
    if (el && el.removeAttribute) el.removeAttribute(name);
  }
  function hasAttr(el, name) {
    return attr(el, name) !== null;
  }
  function attrsOf(el) {
    var out = [];
    if (!el || !el.attributes) return out;
    for (var i = 0; i < el.attributes.length; i++) {
      var a = el.attributes[i];
      if (a) out.push({ name: a.name, value: a.value });
    }
    return out;
  }
  function tagOf(el) {
    return String((el && el.tagName) || '').toLowerCase();
  }

  // ---- class helpers (classList par bharosa nahi - SVG aur fake DOM dono par chalta hai) ----
  function classAdd(el, names) {
    var list = String(names || '').split(/\s+/).filter(Boolean);
    if (!list.length) return;
    var cur = (attr(el, 'class') || '').split(/\s+/).filter(Boolean);
    var changed = false;
    for (var i = 0; i < list.length; i++) {
      if (cur.indexOf(list[i]) === -1) { cur.push(list[i]); changed = true; }
    }
    if (changed) setAttr(el, 'class', cur.join(' '));
  }
  function classRemove(el, names) {
    var list = String(names || '').split(/\s+/).filter(Boolean);
    if (!list.length) return;
    var cur = (attr(el, 'class') || '').split(/\s+/).filter(Boolean);
    var next = cur.filter(function (c) { return list.indexOf(c) === -1; });
    if (next.length !== cur.length) setAttr(el, 'class', next.join(' '));
  }
  function setDisplay(el, visible) {
    if (!el || !el.style) return;
    if (visible) {
      var original = el.__liveDisplay;
      el.style.display = original === undefined ? '' : original;
    } else {
      if (el.__liveDisplay === undefined) el.__liveDisplay = el.style.display || '';
      el.style.display = 'none';
    }
  }

  // ---- tree walk ----
  function walkElements(node, fn) {
    if (!node) return;
    if (node.nodeType === 1) fn(node);
    var kids = node.childNodes || [];
    for (var i = 0; i < kids.length; i++) walkElements(kids[i], fn);
  }

  // ---- base64 <-> snapshot JSON (unicode safe) ----
  function b64Encode(text) {
    var str = String(text);
    if (typeof TextEncoder !== 'undefined' && typeof btoa === 'function') {
)NOVAJS",
    // chunk 2 (5949 bytes)
    R"NOVAJS(      var bytes = new TextEncoder().encode(str);
      var bin = '';
      for (var i = 0; i < bytes.length; i++) bin += String.fromCharCode(bytes[i]);
      return btoa(bin);
    }
    return btoa(unescape(encodeURIComponent(str)));
  }
  function b64Decode(text) {
    var str = String(text === null || text === undefined ? '' : text)
      .replace(/-/g, '+').replace(/_/g, '/').replace(/\s+/g, '');
    var bin = atob(str);
    if (typeof TextDecoder !== 'undefined') {
      var bytes = new Uint8Array(bin.length);
      for (var i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
      return new TextDecoder().decode(bytes);
    }
    return decodeURIComponent(escape(bin));
  }
  function decodeSnapshot(b64) {
    if (!b64) return null;
    try {
      var json = JSON.parse(b64Decode(b64));
      if (!isObj(json)) return null;
      if (!isObj(json.data)) json.data = {};
      if (!isObj(json.memo)) json.memo = {};
      return json;
    } catch (e) {
      warn('snapshot decode fail:', e);
      return null;
    }
  }
  function encodeSnapshot(snapshot) {
    try { return b64Encode(JSON.stringify(snapshot)); } catch (e) { return ''; }
  }

  // ---- duration parse: "250ms" -> 250, "2s" -> 2000 ----
  function parseDuration(text, fallback) {
    if (text === null || text === undefined || text === '') return fallback;
    var m = /^(\d+(?:\.\d+)?)(ms|s)?$/i.exec(String(text).trim());
    if (!m) return fallback;
    var n = parseFloat(m[1]);
    var unit = (m[2] || 'ms').toLowerCase();
    return unit === 's' ? Math.round(n * 1000) : Math.round(n);
  }
  function modifierValue(modifiers, name) {
    for (var i = 0; i < modifiers.length; i++) {
      if (modifiers[i] === name) return modifiers[i + 1] || '';
      if (modifiers[i].indexOf(name) === 0 && modifiers[i].length > name.length) {
        // "debounce250ms" jaisa likha ho to bhi chal jaye
        var rest = modifiers[i].slice(name.length);
        if (/^\d/.test(rest)) return rest;
      }
    }
    return '';
  }

  function debounce(fn, ms) {
    var timer = null;
    return function () {
      var self = this, args = arguments;
      if (timer) clearTimeout(timer);
      timer = setTimeout(function () { timer = null; fn.apply(self, args); }, ms);
    };
  }
  function throttle(fn, ms) {
    var last = 0, timer = null, pending = null;
    return function () {
      var self = this, args = arguments, now = Date.now();
      if (now - last >= ms) {
        last = now;
        fn.apply(self, args);
        return;
      }
      pending = args;
      if (timer) return;
      timer = setTimeout(function () {
        timer = null;
        last = Date.now();
        var a = pending;
        pending = null;
        if (a) fn.apply(self, a);
      }, ms - (now - last));
    };
  }

  // ---- expression parse: "increment(1, 'a')" -> {method, params} ----
  function splitTopLevel(text, sep) {
    var out = [], depth = 0, quote = '', cur = '';
    for (var i = 0; i < text.length; i++) {
      var ch = text.charAt(i);
      if (quote) {
        cur += ch;
        if (ch === '\\' && i + 1 < text.length) { cur += text.charAt(++i); continue; }
        if (ch === quote) quote = '';
        continue;
      }
      if (ch === '"' || ch === "'") { quote = ch; cur += ch; continue; }
      if (ch === '(' || ch === '[' || ch === '{') depth++;
      if (ch === ')' || ch === ']' || ch === '}') depth--;
      if (ch === sep && depth === 0) { out.push(cur); cur = ''; continue; }
      cur += ch;
    }
    if (cur.trim() !== '') out.push(cur);
    return out;
  }

  function parseLiteral(text) {
    var t = String(text).trim();
    if (t === '') return undefined;
    if (t === 'true') return true;
    if (t === 'false') return false;
    if (t === 'null') return null;
    if (/^-?\d+(\.\d+)?$/.test(t)) return Number(t);
    if ((t.charAt(0) === "'" && t.charAt(t.length - 1) === "'") ||
        (t.charAt(0) === '"' && t.charAt(t.length - 1) === '"')) {
      return t.slice(1, -1).replace(/\\(['"\\])/g, '$1');
    }
    if (/^[[{][\s\S]*[\]}]$/.test(t)) {
      try { return JSON.parse(t.replace(/'/g, '"')); } catch (e) { /* niche string */ }
    }
    return t;   // plain identifier / unknown -> string
  }

  function parseCall(expression) {
    var text = String(expression === null || expression === undefined ? '' : expression).trim();
    var out = { method: '', params: [] };
    if (!text) return out;
    var m = /^([A-Za-z_$][\w$]*)\s*(?:\(([\s\S]*)\))?$/.exec(text);
    if (!m) return out;
    out.method = m[1];
    var raw = (m[2] || '').trim();
    if (raw) {
      out.params = splitTopLevel(raw, ',').map(function (p) { return parseLiteral(p); });
    }
    return out;
  }

  // ============================================================
  //  events / hooks / magic registries
  // ============================================================
  var liveListeners = Object.create(null);   // Live.on(event, cb)
  var hooks = Object.create(null);           // Live.hook(name, cb)
  var magics = Object.create(null);          // Live.magic(name, fn) -> $wire.$name()
  var directives = Object.create(null);      // wire:* handlers
  var components = [];                       // booted components (order me)
  var byId = new Map();                      // id -> component

  function makeEvent(name, detail) {
    var Ctor = isFn(root.CustomEvent) ? root.CustomEvent : (typeof CustomEvent === 'function' ? CustomEvent : null);
    if (Ctor) {
      try { return new Ctor(name, { detail: detail, bubbles: true }); } catch (e) { /* niche fallback */ }
    }
    return { type: name, detail: detail, bubbles: true };
  }
  function dispatchWindowEvent(name, detail) {
    if (!isFn(root.dispatchEvent)) return;
    try { root.dispatchEvent(makeEvent(name, detail)); } catch (e) { warn('event dispatch fail:', e); }
  }
  function callLiveListeners(name, detail) {
    var list = liveListeners[name];
    if (!list) return;
)NOVAJS",
    // chunk 3 (5977 bytes)
    R"NOVAJS(    list.slice().forEach(function (cb) { safeCall(cb, detail, name); });
  }

  function liveOn(event, cb) {
    if (!isFn(cb)) return function () {};
    (liveListeners[event] || (liveListeners[event] = [])).push(cb);
    return function () { liveOff(event, cb); };
  }
  function liveOff(event, cb) {
    var list = liveListeners[event];
    if (!list) return;
    var i = list.indexOf(cb);
    if (i !== -1) list.splice(i, 1);
  }
  function liveEmit(event, detail) {
    dispatchWindowEvent(event, detail);
    callLiveListeners(event, detail);
  }

  function liveHook(name, cb) {
    if (!isFn(cb)) return function () {};
    (hooks[name] || (hooks[name] = [])).push(cb);
    return function () {
      var list = hooks[name];
      if (!list) return;
      var i = list.indexOf(cb);
      if (i !== -1) list.splice(i, 1);
    };
  }
  // koi bhi hook `false` return kare -> triggerHook false deta hai (request cancel)
  function triggerHook(name) {
    var list = hooks[name];
    if (!list || !list.length) return undefined;
    var args = toArray(arguments).slice(1);
    var result;
    list.slice().forEach(function (cb) {
      var r;
      try { r = cb.apply(null, args); } catch (e) { warn('hook "' + name + '" me error:', e); return; }
      if (r === false) result = false;
    });
    return result;
  }

  // ============================================================
  //  transport - WebSocket pehle, warna fetch POST (dono same JSON envelope)
  // ============================================================
  var transport = {
    socket: null,
    open: false,
    connecting: false,
    attempts: 0,
    waiter: null,       // { resolve, reject, timer } - ek hi request in flight
    reconnectTimer: null
  };

  var offlineState = false;
  var retryTimer = null;
  var retryAttempt = 0;
  var awaitingRetry = false;   // work queue me pada hai par retry timer ka intezaar

  function wsUrl() {
    if (config.wsUri) return config.wsUri;
    var loc = root.location || {};
    if (!loc.host) return null;
    var proto = loc.protocol === 'https:' ? 'wss:' : 'ws:';
    return proto + '//' + loc.host + '/live/ws';
  }

  function connectSocket() {
    if (!started) return;
    if (!config.ws || !isFn(root.WebSocket)) return;
    if (transport.socket || transport.connecting) return;
    if (transport.attempts > config.wsMaxAttempts) return;
    var url = wsUrl();
    if (!url) return;
    transport.connecting = true;
    var socket;
    try {
      socket = new root.WebSocket(url);
    } catch (e) {
      transport.connecting = false;
      warn('WebSocket khul nahi paya:', e);
      return;
    }
    transport.socket = socket;

    socket.onopen = function () {
      transport.connecting = false;
      transport.open = true;
      transport.attempts = 0;
      log('ws connected:', url);
    };
    socket.onmessage = function (event) {
      var raw = event && event.data !== undefined ? event.data : '';
      var parsed = null;
      try { parsed = JSON.parse(String(raw)); } catch (e) { warn('ws reply JSON nahi hai:', e); return; }
      var waiter = transport.waiter;
      transport.waiter = null;
      if (waiter) {
        if (waiter.timer) clearTimeout(waiter.timer);
        waiter.resolve(parsed);
      }
    };
    socket.onerror = function () { /* onclose khud sambhal lega */ };
    socket.onclose = function () {
      transport.open = false;
      transport.connecting = false;
      transport.socket = null;
      var waiter = transport.waiter;
      transport.waiter = null;
      if (waiter) {
        if (waiter.timer) clearTimeout(waiter.timer);
        waiter.reject(new Error('Live WebSocket band ho gaya'));
      }
      scheduleReconnect();
    };
  }

  function scheduleReconnect() {
    if (!started || !config.ws || transport.reconnectTimer) return;
    if (transport.attempts >= config.wsMaxAttempts) return;
    var delay = Math.min(config.retryMax, config.retryBase * Math.pow(2, transport.attempts));
    transport.attempts++;
    transport.reconnectTimer = setTimeout(function () {
      transport.reconnectTimer = null;
      connectSocket();
    }, delay);
  }

  function closeSocket() {
    if (transport.reconnectTimer) { clearTimeout(transport.reconnectTimer); transport.reconnectTimer = null; }
    var socket = transport.socket;
    transport.socket = null;
    transport.open = false;
    transport.connecting = false;
    if (socket && isFn(socket.close)) {
      try { socket.close(); } catch (e) { /* ignore */ }
    }
  }

  function sendViaSocket(body) {
    return new Promise(function (resolve, reject) {
      var socket = transport.socket;
      if (!socket || !transport.open) { reject(new Error('ws open nahi hai')); return; }
      var waiter = { resolve: resolve, reject: reject, timer: null };
      transport.waiter = waiter;
      waiter.timer = setTimeout(function () {
        if (transport.waiter === waiter) transport.waiter = null;
        reject(new Error('Live WebSocket reply timeout'));
      }, config.wsTimeout);
      try {
        socket.send(JSON.stringify(body));
      } catch (e) {
        transport.waiter = null;
        clearTimeout(waiter.timer);
        reject(e);
      }
    });
  }

  function sendViaFetch(body) {
    if (!isFn(root.fetch)) return Promise.reject(new Error('fetch available nahi hai'));
    var headers = {
      'Content-Type': 'application/json',
      'Accept': 'application/json',
      'X-Live': '1'
    };
    if (config.csrfToken) headers['X-CSRF-Token'] = config.csrfToken;
    return root.fetch(config.uri, {
      method: 'POST',
      headers: headers,
      credentials: 'same-origin',
      body: JSON.stringify(body)
    }).then(function (response) {
      if (!response || !response.ok) {
        var status = response ? response.status : 0;
        throw new Error('Live request fail (HTTP ' + status + ')');
      }
      return response.json();
    });
  }

  function sendRequest(body) {
    if (transport.open) {
)NOVAJS",
    // chunk 4 (5998 bytes)
    R"NOVAJS(      return sendViaSocket(body).catch(function (err) {
        warn('ws request fail, fetch par fallback:', err && err.message ? err.message : err);
        return sendViaFetch(body);
      });
    }
    return sendViaFetch(body);
  }

  // ============================================================
  //  component
  // ============================================================
  function deepCopy(value) {
    try { return JSON.parse(JSON.stringify(value)); } catch (e) { return value; }
  }

  function readProp(component, name) {
    if (name.indexOf('.') === -1) {
      if (hasOwn(component.dirty, name)) return component.dirty[name];
      return component.data[name];
    }
    var parts = name.split('.');
    var cur = hasOwn(component.dirty, name) ? component.dirty[name] : component.data;
    for (var i = 0; i < parts.length; i++) {
      if (cur === null || cur === undefined) return undefined;
      cur = cur[parts[i]];
    }
    return cur;
  }

  function setProp(component, name, value) {
    component.dirty[name] = value;
    if (name.indexOf('.') === -1) {
      component.data[name] = value;
    } else {
      var parts = name.split('.');
      var cur = component.data;
      for (var i = 0; i < parts.length - 1; i++) {
        if (!isObj(cur[parts[i]])) cur[parts[i]] = {};
        cur = cur[parts[i]];
      }
      cur[parts[parts.length - 1]] = value;
    }
    notifyWatchers(component, name, value);
    applyState(component);
  }

  function notifyWatchers(component, name, value) {
    var list = component.watchers[name];
    if (!list) return;
    list.slice().forEach(function (cb) { safeCall(cb, value, name); });
  }

  function watchProp(component, name, cb) {
    if (!isFn(cb)) return function () {};
    (component.watchers[name] || (component.watchers[name] = [])).push(cb);
    return function () {
      var list = component.watchers[name];
      if (!list) return;
      var i = list.indexOf(cb);
      if (i !== -1) list.splice(i, 1);
    };
  }

  function onComponentEvent(component, event, cb) {
    if (!isFn(cb)) return function () {};
    (component.listeners[event] || (component.listeners[event] = [])).push(cb);
    return function () {
      var list = component.listeners[event];
      if (!list) return;
      var i = list.indexOf(cb);
      if (i !== -1) list.splice(i, 1);
    };
  }

  function callMethod(component, method, params) {
    var entry = { method: String(method), params: params || [], resolve: null };
    var promise = new Promise(function (resolve) { entry.resolve = resolve; });
    component.calls.push(entry);
    component.generation++;
    scheduleFlush();
    return promise;
  }

  function createComponent(el) {
    var id = attr(el, 'wire:id');
    if (!id) return null;
    if (byId.has(id)) return byId.get(id);
    if (el.__liveComponent) return el.__liveComponent;

    var snapshotB64 = attr(el, 'wire:snapshot') || '';
    var snapshot = decodeSnapshot(snapshotB64) || { data: {}, memo: {} };
    var name = attr(el, 'wire:name') || snapshot.memo.name || 'component';

    var component = {
      id: id,
      name: name,
      el: el,
      snapshot: snapshot,
      snapshotB64: snapshotB64,
      data: snapshot.data,
      originalData: deepCopy(snapshot.data),   // $reset ke liye
      memo: snapshot.memo,
      dirty: {},
      calls: [],
      generation: 0,
      loading: false,
      loadingTargets: [],
      errors: {},
      listeners: Object.create(null),
      watchers: Object.create(null),
      timers: [],
      $wire: null
    };

    el.__liveComponent = component;
    components.push(component);
    byId.set(id, component);
    component.$wire = makeWireProxy(component);
    return component;
  }

  function componentOf(node) {
    var cur = node;
    while (cur) {
      if (cur.__liveComponent) return cur.__liveComponent;
      cur = cur.parentNode || null;
    }
    return null;
  }

  // ---- $wire proxy: prop padho/likho, method call karo ----
  function makeWireProxy(component) {
    var target = {};
    return new Proxy(target, {
      get: function (_t, prop) {
        if (typeof prop === 'symbol') return undefined;
        prop = String(prop);

        if (prop === '$wire') return component.$wire;
        if (prop === '$el') return component.el;
        if (prop === '$id') return component.id;
        if (prop === '$name') return component.name;
        if (prop === '$data') return component.data;
        if (prop === '$errors') return component.errors;

        if (prop === '$get') return function (name) { return readProp(component, name); };
        if (prop === '$set') {
          return function (name, value, live) {
            setProp(component, name, value);
            if (live !== false) scheduleFlush();
            return value;
          };
        }
        if (prop === '$toggle') {
          return function (name) {
            var next = !readProp(component, name);
            setProp(component, name, next);
            scheduleFlush();
            return next;
          };
        }
        if (prop === '$refresh') return function () { return callMethod(component, '$refresh', []); };
        if (prop === '$commit') return function () { scheduleFlush(); return component; };
        if (prop === '$cancel') return function () { return cancelComponent(component); };
        if (prop === '$on') return function (event, cb) { return onComponentEvent(component, event, cb); };
        if (prop === '$watch') return function (name, cb) { return watchProp(component, name, cb); };
        if (prop === '$dispatch') {
          return function (name, params) { fireDispatch(String(name), params || {}); };
        }
        if (prop === '$upload') {
          return function (name, files) { return uploadFiles(component, name, files); };
        }
        if (prop === '$reset') {
          return function () {
            var names = toArray(arguments);
            if (!names.length) names = Object.keys(component.data);
)NOVAJS",
    // chunk 5 (5975 bytes)
    R"NOVAJS(            // wapas server ke aakhri snapshot ki value par (local copy se, kyunki
            // component.data usi object ko mutate karta hai)
            names.forEach(function (n) {
              var source = component.originalData || {};
              setProp(component, n, source[n]);
            });
            return component;
          };
        }
        if (prop.charAt(0) === '$') {
          var magic = magics[prop.slice(1)];
          if (magic) {
            return function () { return magic.apply(null, [component].concat(toArray(arguments))); };
          }
          return undefined;
        }

        if (hasOwn(component.data, prop) || hasOwn(component.dirty, prop)) {
          return readProp(component, prop);
        }
        // warna ye method call hai
        return function () { return callMethod(component, prop, toArray(arguments)); };
      },
      set: function (_t, prop, value) {
        if (typeof prop === 'symbol') return true;
        prop = String(prop);
        if (prop.charAt(0) === '$') return true;
        setProp(component, prop, value);
        return true;
      },
      has: function (_t, prop) {
        if (typeof prop === 'symbol') return false;
        prop = String(prop);
        return prop.charAt(0) === '$' || hasOwn(component.data, prop);
      },
      ownKeys: function () { return Object.keys(component.data); },
      getOwnPropertyDescriptor: function (_t, prop) {
        if (hasOwn(component.data, String(prop))) {
          return { configurable: true, enumerable: true, writable: true, value: readProp(component, String(prop)) };
        }
        return undefined;
      },
      deleteProperty: function (_t, prop) {
        if (typeof prop !== 'symbol') setProp(component, String(prop), null);
        return true;
      }
    });
  }

  // ============================================================
  //  queue + flush (batching)
  // ============================================================
  var inFlight = false;
  var flushScheduled = false;
  var batchDepth = 0;

  function hasPendingWork() {
    for (var i = 0; i < components.length; i++) {
      var c = components[i];
      if (c.calls.length || Object.keys(c.dirty).length) return true;
    }
    return false;
  }

  function scheduleFlush() {
    if (flushScheduled) return;
    flushScheduled = true;
    nextTick(function () {
      flushScheduled = false;
      flush();
    });
  }

  function cancelComponent(component) {
    // abhi tak bheje nahi gaye (queued) updates/calls hata do
    var had = component.calls.length || Object.keys(component.dirty).length;
    component.calls.forEach(function (c) { if (c.resolve) c.resolve(null); });
    component.calls = [];
    component.dirty = {};
    applyState(component);
    return !!had;
  }

  function flush() {
    if (inFlight) return;        // ek request in flight ho to queue ruki rehti hai
    if (batchDepth > 0) return;  // Live.batch() ke andar

    var entries = [];
    var body = { _token: config.csrfToken || '', components: [] };

    for (var i = 0; i < components.length; i++) {
      var c = components[i];
      if (!c.calls.length && !Object.keys(c.dirty).length) continue;

      var updates = c.dirty;
      var calls = c.calls;
      c.dirty = {};
      c.calls = [];

      var payload = {
        snapshot: c.snapshotB64,
        updates: updates,
        calls: calls.map(function (x) { return { method: x.method, params: x.params }; })
      };

      // hook 'request' false de -> ye component ka request cancel
      if (triggerHook('request', c, payload) === false) {
        calls.forEach(function (x) { if (x.resolve) x.resolve(null); });
        log('request cancelled by hook:', c.id);
        continue;
      }
      triggerHook('commit', c, payload);

      entries.push({
        component: c,
        calls: calls,
        sent: { updates: updates, calls: calls },
        targets: calls.length ? calls.map(function (x) { return x.method; }) : ['$refresh'],
        generation: c.generation
      });
      body.components.push(payload);
    }

    if (!entries.length) return;

    inFlight = true;
    entries.forEach(function (e) { setLoading(e.component, true, e.targets); });

    log('request ->', JSON.stringify(body));

    sendRequest(body).then(function (response) {
      log('response <-', response);
      offlineState = false;
      retryAttempt = 0;
      awaitingRetry = false;
      triggerHook('response', entries.map(function (e) { return e.component; }), response);
      applyResponse(response, entries);
    }).catch(function (error) {
      handleFailure(error, entries);
    }).then(function () {
      inFlight = false;
      entries.forEach(function (e) { setLoading(e.component, false, e.targets); });
      // retry ka intezaar ho to yahan se dobara flush mat karo (warna tight loop)
      if (!awaitingRetry && hasPendingWork()) scheduleFlush();
    });
  }

  function handleFailure(error, entries) {
    warn('request fail:', error && error.message ? error.message : error);
    offlineState = true;
    triggerHook('error', error, entries.map(function (e) { return e.component; }));
    // DOM event ka naam 'live:offline' hai taaki window ke native 'offline' se na takraye
    dispatchWindowEvent('live:offline', { error: error });
    callLiveListeners('offline', { error: error });

    // jo bheja tha wo wapas queue me daal do (auto-retry ke liye)
    if (!config.retry) {
      entries.forEach(function (e) {
        e.calls.forEach(function (call) { if (call.resolve) call.resolve(null); });
      });
      return;
    }
    entries.forEach(function (e) {
      var c = e.component;
      Object.keys(e.sent.updates).forEach(function (k) {
        if (!hasOwn(c.dirty, k)) c.dirty[k] = e.sent.updates[k];
      });
      e.calls.forEach(function (call) {
        if (c.calls.indexOf(call) === -1) c.calls.push(call);
      });
    });

    awaitingRetry = true;
    if (retryTimer) return;
)NOVAJS",
    // chunk 6 (5976 bytes)
    R"NOVAJS(    var delay = Math.min(config.retryMax, config.retryBase * Math.pow(2, retryAttempt));
    retryAttempt++;
    log('retry in ' + delay + 'ms');
    retryTimer = setTimeout(function () {
      retryTimer = null;
      awaitingRetry = false;
      if (hasPendingWork()) scheduleFlush();
    }, delay);
  }

  function setLoading(component, loading, targets) {
    component.loading = loading;
    component.loadingTargets = loading ? (targets || ['$refresh']) : [];
    applyState(component);
  }

  // ============================================================
  //  response apply
  // ============================================================
  function applyResponse(response, entries) {
    var list = (response && Array.isArray(response.components)) ? response.components : [];
    for (var i = 0; i < list.length; i++) {
      var payload = list[i] || {};
      var entry = entries[i] || null;
      var component = entry ? entry.component : componentFromPayload(payload);
      if (!component) continue;
      applyComponentResponse(component, payload, entry);
    }
  }

  function componentFromPayload(payload) {
    var snap = decodeSnapshot(payload && payload.snapshot);
    var id = snap && snap.memo ? snap.memo.id : null;
    if (id && byId.has(String(id))) return byId.get(String(id));
    return null;
  }

  function applyComponentResponse(component, payload, entry) {
    var effects = isObj(payload.effects) ? payload.effects : {};

    // 1. snapshot
    if (payload.snapshot) {
      var snap = decodeSnapshot(payload.snapshot);
      if (snap) {
        component.snapshot = snap;
        component.snapshotB64 = payload.snapshot;
        component.data = snap.data;
        component.originalData = deepCopy(snap.data);
        component.memo = snap.memo;
      }
    }

    // 2. errors -> $wire.$errors / wire:error / Live.on('error')
    component.errors = isObj(effects.errors) ? effects.errors : {};
    if (Object.keys(component.errors).length) {
      liveEmit('error', { id: component.id, name: component.name, errors: component.errors });
      setAttr(component.el, 'data-live-errors', '1');
    } else {
      removeAttr(component.el, 'data-live-errors');
    }

    // 3. returns -> call ke promises resolve
    var returns = Array.isArray(effects.returns) ? effects.returns : [];
    if (entry) {
      entry.calls.forEach(function (call, index) {
        if (call.resolve) call.resolve(index < returns.length ? returns[index] : null);
      });
    }

    // 4. dispatches -> DOM CustomEvent + Live.on + wire:on / $wire.$on
    if (Array.isArray(effects.dispatches)) {
      effects.dispatches.forEach(function (d) {
        if (d && d.name) fireDispatch(String(d.name), d.params || {});
      });
    }

    // 5. streams (extension) -> wire:stream="prop" me text append
    if (isObj(effects.streams)) {
      Object.keys(effects.streams).forEach(function (prop) {
        appendStream(component, prop, effects.streams[prop]);
      });
    }

    // 6. html morph - agar is component ka naya commit pehle se queue me hai to
    //    purana HTML wapas mat thopo (flicker + superseded update)
    if (typeof effects.html === 'string' && effects.html.length) {
      var superseded = entry ? component.generation !== entry.generation : false;
      if (superseded) {
        log('morph skip (superseded):', component.id);
      } else {
        morphComponent(component, effects.html);
      }
    }

    // 7. redirect
    if (effects.redirect) hardNavigate(String(effects.redirect));

    // 8. state (loading/dirty/show/hide/error elements)
    applyState(component);
  }

  function fireDispatch(name, params) {
    dispatchWindowEvent(name, params);
    callLiveListeners(name, params);
    for (var i = 0; i < components.length; i++) {
      var list = components[i].listeners[name];
      if (list) list.slice().forEach(function (cb) { safeCall(cb, params, name); });
    }
    triggerHook('dispatched', { name: name, params: params });
  }

  function appendStream(component, prop, chunk) {
    if (chunk === null || chunk === undefined) return;
    walkElements(component.el, function (el) {
      if (attr(el, 'wire:stream') === prop) {
        el.textContent = (el.textContent || '') + String(chunk);
      }
    });
  }

  function hardNavigate(url) {
    if (!url) return;
    var loc = root.location;
    if (loc && 'href' in loc) { loc.href = url; return; }
    log('redirect (location nahi hai):', url);
  }

  // ============================================================
  //  DOM morph - apna hi diff/morph (koi external DOM-diff library nahi)
  // ============================================================
  function parseHtml(html) {
    var holder = doc.createElement('div');
    holder.innerHTML = String(html);
    return holder;
  }

  function ignoreMode(el) {
    if (!el || !el.getAttribute) return '';
    var attrs = el.attributes || [];
    for (var i = 0; i < attrs.length; i++) {
      var n = attrs[i].name;
      if (n === 'wire:ignore' || n === 'data-live-ignore') return 'full';
      if (n === 'wire:ignore.self' || n === 'data-live-ignore.self') return 'self';
    }
    return '';
  }

  function keyOf(el) {
    var k = attr(el, 'wire:key');
    return k === null || k === '' ? null : k;
  }

  function importNode(node) {
    if (isFn(doc.importNode)) return doc.importNode(node, true);
    return node.cloneNode(true);
  }

  function replaceNode(from, to) {
    var parent = from.parentNode;
    if (!parent) return;
    var clone = importNode(to);
    parent.replaceChild(clone, from);
  }

  function morphNode(from, to, ctx) {
    if (!from || !to) return false;
    if (from.nodeType !== to.nodeType) { replaceNode(from, to); return true; }

    // text / comment
    if (from.nodeType === 3 || from.nodeType === 8) {
      if (from.nodeValue !== to.nodeValue) { from.nodeValue = to.nodeValue; return true; }
      return false;
    }
    if (from.nodeType !== 1) return false;

)NOVAJS",
    // chunk 7 (5953 bytes)
    R"NOVAJS(    var mode = ignoreMode(from) || ignoreMode(to);
    if (mode === 'full') return false;   // wire:ignore - poora subtree chhod do

    var changed = false;

    // ---- attributes ----
    var toAttrs = attrsOf(to);
    var fromAttrs = attrsOf(from);
    var toNames = Object.create(null);
    toAttrs.forEach(function (a) { toNames[a.name] = a.value; });

    fromAttrs.forEach(function (a) {
      if (!(a.name in toNames)) {
        from.removeAttribute(a.name);
        changed = true;
      }
    });

    var focused = doc.activeElement === from;
    toAttrs.forEach(function (a) {
      if (attr(from, a.name) === a.value) return;
      if (a.name === 'value' && focused && (tagOf(from) === 'input' || tagOf(from) === 'textarea')) {
        return;   // user type kar raha hai - mat cheeno
      }
      from.setAttribute(a.name, a.value);
      if (a.name === 'value' && 'value' in from && tagOf(from) === 'input') from.value = a.value;
      changed = true;
    });

    // ---- children ----
    if (mode !== 'self') {
      if (morphChildren(from, to, ctx)) changed = true;
    }
    return changed;
  }

  function morphChildren(from, to, ctx) {
    var changed = false;
    var fromKids = toArray(from.childNodes);
    var toKids = toArray(to.childNodes);
    if (!fromKids.length && !toKids.length) return false;

    // wire:key se lookup
    var keyed = Object.create(null);
    fromKids.forEach(function (kid) {
      if (kid.nodeType === 1) {
        var k = keyOf(kid);
        if (k !== null) keyed[k] = kid;
      }
    });

    var used = [];
    var cursor = 0;

    for (var i = 0; i < toKids.length; i++) {
      var toKid = toKids[i];
      var key = toKid.nodeType === 1 ? keyOf(toKid) : null;
      var match = null;

      if (key !== null && keyed[key] && used.indexOf(keyed[key]) === -1) {
        match = keyed[key];
      } else {
        for (var j = cursor; j < fromKids.length; j++) {
          var cand = fromKids[j];
          if (used.indexOf(cand) !== -1) continue;
          if (cand.nodeType !== toKid.nodeType) continue;
          if (cand.nodeType === 1) {
            if (keyOf(cand) !== null) continue;                      // keyed ko index se match mat karo
            if (tagOf(cand) !== tagOf(toKid)) continue;
          }
          match = cand;
          cursor = j + 1;
          break;
        }
      }

      var reference = from.childNodes[i] || null;
      if (match) {
        used.push(match);
        if (reference !== match) { from.insertBefore(match, reference); changed = true; }
        if (morphNode(match, toKid, ctx)) changed = true;
      } else {
        from.insertBefore(importNode(toKid), reference);
        changed = true;
      }
    }

    // bache hue purane nodes hata do
    for (var k = 0; k < fromKids.length; k++) {
      var kid = fromKids[k];
      if (used.indexOf(kid) !== -1) continue;
      if (kid.parentNode === from) { from.removeChild(kid); changed = true; }
    }
    return changed;
  }

  // ---- focus / selection / scroll bachao ----
  function captureFocus(el) {
    var info = { el: null, start: null, end: null };
    var active = doc.activeElement;
    if (!active || !isEl(active)) return info;
    if (!(active === el || (isFn(el.contains) && el.contains(active)))) return info;
    info.el = active;
    try {
      if (typeof active.selectionStart === 'number') {
        info.start = active.selectionStart;
        info.end = active.selectionEnd;
      }
    } catch (e) { /* kuch input types selection support nahi karte */ }
    return info;
  }

  function restoreFocus(info) {
    if (!info || !info.el) return;
    var el = info.el;
    if (doc.activeElement !== el && isFn(el.focus) && el.parentNode) {
      try { el.focus(); } catch (e) { /* ignore */ }
    }
    if (info.start !== null && isFn(el.setSelectionRange)) {
      try { el.setSelectionRange(info.start, info.end); } catch (e) { /* ignore */ }
    }
  }

  function captureScroll(el) {
    var map = new Map();
    walkElements(el, function (node) {
      if ((node.scrollTop || node.scrollLeft) && !map.has(node)) {
        map.set(node, { top: node.scrollTop, left: node.scrollLeft });
      }
    });
    return map;
  }

  function restoreScroll(map) {
    map.forEach(function (pos, node) {
      if (!node || !node.parentNode) return;
      try { node.scrollTop = pos.top; node.scrollLeft = pos.left; } catch (e) { /* ignore */ }
    });
  }

  function morphComponent(component, html) {
    var el = component.el;
    var parsed = parseHtml(html);
    var newRoot = parsed.firstElementChild || null;
    var source = null;
    if (newRoot && tagOf(newRoot) === tagOf(el)) {
      source = newRoot;
    } else {
      source = parsed;   // html me root element nahi tha - sirf children morph karo
    }

    triggerHook('morph', component, { el: el, to: source });

    var focus = captureFocus(el);
    var scroll = captureScroll(el);
    var changed = morphNode(el, source, { component: component });

    restoreFocus(focus);
    restoreScroll(scroll);

    bindTree(component, el);
    applyState(component);

    triggerHook('morph.updated', component, { el: el, changed: changed });
    return changed;
  }

  // ============================================================
  //  directives
  // ============================================================
  function defineDirective(name, handler) {
    directives[String(name)] = handler;
    return Live;
  }

  // "wire:click.prevent" -> { directive: 'click', modifiers: ['prevent'] }
  // "wire:on:post-created" -> { directive: 'on', modifiers: ['post-created'] }
  // "data-live-ignore" -> { directive: 'ignore', modifiers: [] }
  function parseWireAttr(name) {
    var directive, modifiers;
    if (name.indexOf('wire:') === 0) {
      var parts = name.slice(5).split('.');
      directive = parts[0];
      modifiers = parts.slice(1);
      var colon = directive.indexOf(':');
      if (colon !== -1) {
)NOVAJS",
    // chunk 8 (5983 bytes)
    R"NOVAJS(        modifiers.unshift(directive.slice(colon + 1));
        directive = directive.slice(0, colon);
      }
      return { directive: directive, modifiers: modifiers };
    }
    if (name === 'data-live-ignore') return { directive: 'ignore', modifiers: [] };
    if (name === 'data-live-ignore.self') return { directive: 'ignore', modifiers: ['self'] };
    return null;
  }

  function bindTree(component, node) {
    walkElements(node, function (el) {
      var attrs = attrsOf(el);
      for (var i = 0; i < attrs.length; i++) {
        var info = parseWireAttr(attrs[i].name);
        if (!info) continue;
        bindDirective(component, el, info.directive, info.modifiers, attrs[i].value);
      }
    });
  }

  function bindDirective(component, el, name, modifiers, value) {
    var owner = componentOf(el) || component;
    if (!owner) return;
    var store = el.__liveDirectives || (el.__liveDirectives = Object.create(null));
    var signature = String(value) + '|' + modifiers.join('.');
    var prev = store[name];
    if (prev && prev.signature === signature) return;      // pehle se bound
    if (prev && isFn(prev.cleanup)) {
      try { prev.cleanup(); } catch (e) { warn('directive cleanup error:', e); }
    }
    var handler = directives[name];
    var cleanup = null;
    if (isFn(handler)) {
      try {
        cleanup = handler(el, String(value === null || value === undefined ? '' : value), modifiers, owner);
      } catch (e) {
        warn('directive "wire:' + name + '" bind fail:', e);
      }
    }
    store[name] = { signature: signature, cleanup: isFn(cleanup) ? cleanup : null };
  }

  // ---- attribute lookup for state directives ----
  function wireInfo(el, directive) {
    var attrs = el && el.attributes ? el.attributes : [];
    var prefix = 'wire:' + directive;
    for (var i = 0; i < attrs.length; i++) {
      var n = attrs[i].name;
      if (n === prefix || n.indexOf(prefix + '.') === 0) {
        var mods = n.length > prefix.length ? n.slice(prefix.length + 1).split('.') : [];
        return { name: n, value: attrs[i].value, modifiers: mods };
      }
    }
    return null;
  }

  function targetMatches(el, targets) {
    var t = attr(el, 'wire:target');
    if (!t) return true;
    if (!targets || !targets.length) return false;
    var list = String(t).split(',').map(function (s) { return s.trim(); }).filter(Boolean);
    for (var i = 0; i < list.length; i++) {
      if (targets.indexOf(list[i]) !== -1) return true;
    }
    return false;
  }

  function applyLoadingState(component, el) {
    var info = wireInfo(el, 'loading');
    if (!info) return;
    var active = component.loading && targetMatches(el, component.loadingTargets);
    var mods = info.modifiers;
    var delay = parseDuration(modifierValue(mods, 'delay'), 0);

    if (active && delay > 0 && !el.__liveDelayDone) {
      if (!el.__liveDelayTimer) {
        el.__liveDelayTimer = setTimeout(function () {
          el.__liveDelayTimer = null;
          el.__liveDelayDone = true;
          if (component.loading) applyLoadingState(component, el);
        }, delay);
      }
      return;
    }
    if (!active) {
      el.__liveDelayDone = false;
      if (el.__liveDelayTimer) { clearTimeout(el.__liveDelayTimer); el.__liveDelayTimer = null; }
    }

    var hasClass = mods.indexOf('class') !== -1;
    var hasAttr = mods.indexOf('attr') !== -1;
    var isRemove = mods.indexOf('remove') !== -1;

    if (hasClass) {
      if (info.value) {
        if (active) classAdd(el, info.value); else classRemove(el, info.value);
      }
    }
    if (hasAttr) {
      String(info.value || 'disabled').split(',').map(function (s) { return s.trim(); })
        .filter(Boolean).forEach(function (n) {
          if (active) setAttr(el, n, n); else removeAttr(el, n);
        });
    }
    if (!hasClass && !hasAttr) {
      // default: sirf loading ke dauraan dikhao; .remove => loading me chhupao
      setDisplay(el, isRemove ? !active : active);
    }
  }

  function applyDirtyState(component, el) {
    var info = wireInfo(el, 'dirty');
    if (!info) return;
    var dirty = Object.keys(component.dirty);
    var active = false;
    if (dirty.length) {
      var t = attr(el, 'wire:target');
      if (!t) active = true;
      else {
        var list = String(t).split(',').map(function (s) { return s.trim(); }).filter(Boolean);
        active = list.some(function (n) { return dirty.indexOf(n) !== -1; });
      }
    }
    var mods = info.modifiers;
    var hasClass = mods.indexOf('class') !== -1;
    var hasAttr = mods.indexOf('attr') !== -1;
    var isRemove = mods.indexOf('remove') !== -1;

    if (hasClass) {
      if (info.value) { if (active) classAdd(el, info.value); else classRemove(el, info.value); }
    }
    if (hasAttr) {
      String(info.value || 'disabled').split(',').map(function (s) { return s.trim(); })
        .filter(Boolean).forEach(function (n) {
          if (active) setAttr(el, n, n); else removeAttr(el, n);
        });
    }
    if (!hasClass && !hasAttr) {
      setDisplay(el, isRemove ? !active : active);
    }
  }

  function applyShowHide(component, el, showMode) {
    var info = wireInfo(el, showMode ? 'show' : 'hide');
    if (!info) return;
    var value = readProp(component, String(info.value || '').trim());
    var visible = showMode ? !!value : !value;
    setDisplay(el, visible);
  }

  function applyErrorState(component, el) {
    var info = wireInfo(el, 'error');
    if (!info) return;
    var prop = String(info.value || '').trim();
    var list = prop ? component.errors[prop] : null;
    var message = Array.isArray(list) ? String(list[0] || '') : (list ? String(list) : '');
    if (el.textContent !== message) el.textContent = message;
    setDisplay(el, message !== '');
  }

  // saare state-based directives ko dobara lagao (boot, morph, data change par)
  function applyState(component) {
    if (!component || !component.el) return;
    walkElements(component.el, function (el) {
)NOVAJS",
    // chunk 9 (5993 bytes)
    R"NOVAJS(      if (wireInfo(el, 'loading')) applyLoadingState(component, el);
      if (wireInfo(el, 'dirty')) applyDirtyState(component, el);
      if (wireInfo(el, 'show')) applyShowHide(component, el, true);
      if (wireInfo(el, 'hide')) applyShowHide(component, el, false);
      if (wireInfo(el, 'error')) applyErrorState(component, el);
    });
  }

  // ---- confirm ----
  function passesConfirm(el) {
    var node = el;
    while (node && node.nodeType === 1) {
      var msg = attr(node, 'wire:confirm');
      if (msg !== null && msg !== '') {
        if (isFn(root.confirm)) return !!root.confirm(msg);
        return true;   // confirm() hi nahi hai -> block mat karo
      }
      node = node.parentNode;
    }
    return true;
  }

  function modifierKeysOk(event, modifiers) {
    if (!event) return true;
    if (modifiers.indexOf('ctrl') !== -1 && !event.ctrlKey) return false;
    if (modifiers.indexOf('shift') !== -1 && !event.shiftKey) return false;
    if (modifiers.indexOf('alt') !== -1 && !event.altKey) return false;
    if (modifiers.indexOf('meta') !== -1 && !event.metaKey) return false;
    return true;
  }

  function wrapTiming(listener, modifiers) {
    var ms = parseDuration(modifierValue(modifiers, 'debounce'), 0);
    if (ms > 0) return debounce(listener, ms);
    ms = parseDuration(modifierValue(modifiers, 'throttle'), 0);
    if (ms > 0) return throttle(listener, ms);
    return listener;
  }

  // ---------- built-in directives ----------

  defineDirective('click', function (el, value, modifiers, component) {
    var listener = function (event) {
      if (modifiers.indexOf('self') !== -1 && event.target !== el) return;
      if (!modifierKeysOk(event, modifiers)) return;
      if (modifiers.indexOf('prevent') !== -1 && isFn(event.preventDefault)) event.preventDefault();
      if (modifiers.indexOf('stop') !== -1 && isFn(event.stopPropagation)) event.stopPropagation();
      if (!passesConfirm(el)) return;
      var call = parseCall(value);
      if (!call.method) { scheduleFlush(); return; }
      callMethod(component, call.method, call.params);
    };
    var wrapped = wrapTiming(listener, modifiers);
    var options = modifiers.indexOf('once') !== -1 ? { once: true } : false;
    el.addEventListener('click', wrapped, options);
    return function () { el.removeEventListener('click', wrapped, options); };
  });

  defineDirective('submit', function (el, value, modifiers, component) {
    var listener = function (event) {
      if (modifiers.indexOf('prevent') === -1 && isFn(event.preventDefault)) event.preventDefault();
      if (!passesConfirm(el)) return;
      var call = parseCall(value);
      if (call.method) callMethod(component, call.method, call.params);
      else scheduleFlush();      // sirf dirty state bhejo
    };
    el.addEventListener('submit', listener);
    return function () { el.removeEventListener('submit', listener); };
  });

  defineDirective('model', function (el, value, modifiers, component) {
    var prop = value.trim();
    if (!prop) return null;

    var isLive = modifiers.indexOf('live') !== -1;
    var isBlur = modifiers.indexOf('blur') !== -1;
    var isChange = modifiers.indexOf('change') !== -1;
    var isNumber = modifiers.indexOf('number') !== -1;
    var isBoolean = modifiers.indexOf('boolean') !== -1;
    var isFill = modifiers.indexOf('fill') !== -1;
    var debounceMs = parseDuration(modifierValue(modifiers, 'debounce'), 0);
    var throttleMs = parseDuration(modifierValue(modifiers, 'throttle'), 0);

    var tag = tagOf(el);
    var type = String(attr(el, 'type') || '').toLowerCase();

    function readValue() {
      if (type === 'checkbox') return !!el.checked;
      if (type === 'radio') return el.value;
      if (tag === 'select' && el.multiple && el.selectedOptions) {
        return toArray(el.selectedOptions).map(function (o) { return o.value; });
      }
      var raw = el.value;
      if (isNumber) {
        if (raw === '' || raw === null || raw === undefined) return null;
        var n = Number(raw);
        return isNaN(n) ? raw : n;
      }
      if (isBoolean) return raw === '1' || raw === 'true' || raw === 'on' || raw === true;
      return raw;
    }

    function writeValue(v) {
      if (type === 'checkbox') { el.checked = !!v; return; }
      var text = v === null || v === undefined ? '' : String(v);
      if (el.value !== text) el.value = text;
    }

    var commitSoon = scheduleFlush;
    if (debounceMs > 0) commitSoon = debounce(scheduleFlush, debounceMs);
    else if (throttleMs > 0) commitSoon = throttle(scheduleFlush, throttleMs);

    var onInput = function () {
      setProp(component, prop, readValue());
      if (isLive || isFill) commitSoon();
    };

    var handlers = [];
    function add(eventName, fn) {
      el.addEventListener(eventName, fn);
      handlers.push([eventName, fn]);
    }

    if (isBlur) add('blur', function () { setProp(component, prop, readValue()); scheduleFlush(); });
    else if (isChange) add('change', function () { setProp(component, prop, readValue()); scheduleFlush(); });
    else if (isLive || isFill) add('input', onInput);
    else add('input', onInput);      // deferred: data turant, request agle commit par

    if (type === 'checkbox' || type === 'radio') add('change', onInput);
    if (tag === 'select') add('change', onInput);

    writeValue(readProp(component, prop));

    return function () {
      handlers.forEach(function (h) { el.removeEventListener(h[0], h[1]); });
    };
  });

  defineDirective('poll', function (el, value, modifiers, component) {
    var interval = config.pollDefault;
    modifiers.forEach(function (m) {
      if (/^\d+(?:\.\d+)?(ms|s)$/i.test(m)) interval = parseDuration(m, interval);
    });
    var keepAlive = modifiers.indexOf('keep-alive') !== -1;
    var expression = (value || '$refresh').trim();
    var call = parseCall(expression);
    var method = call.method || '$refresh';
    var params = call.method ? call.params : [];

)NOVAJS",
    // chunk 10 (5977 bytes)
    R"NOVAJS(    var timer = setInterval(function () {
      // default: tab hidden ho to poll ruk jaye; .keep-alive se chalta rahe
      if (!keepAlive && doc.visibilityState === 'hidden') return;
      callMethod(component, method, params);
    }, interval);
    component.timers.push(timer);
    return function () {
      clearInterval(timer);
      var i = component.timers.indexOf(timer);
      if (i !== -1) component.timers.splice(i, 1);
    };
  });

  defineDirective('init', function (el, value, modifiers, component) {
    if (el.__liveInitDone) return null;
    var call = parseCall(value);
    if (!call.method) return null;
    el.__liveInitDone = true;
    nextTick(function () { callMethod(component, call.method, call.params); });
    return null;
  });

  defineDirective('navigate', function (el, value, modifiers, component) {
    var listener = function (event) {
      if (event.metaKey || event.ctrlKey || event.shiftKey || event.altKey || event.button === 1) return;
      var href = attr(el, 'href') || value;
      if (!href) return;
      if (isFn(event.preventDefault)) event.preventDefault();
      navigate(href, { replace: modifiers.indexOf('replace') !== -1 });
    };
    el.addEventListener('click', listener);
    return function () { el.removeEventListener('click', listener); };
  });

  defineDirective('stream', function (el, value) {
    setAttr(el, 'data-live-stream', value.trim());
    return null;
  });

  // wire:on:event-name="method" - dusre component / dispatch ka listener
  defineDirective('on', function (el, value, modifiers, component) {
    var eventName = modifiers[0];
    if (!eventName) return null;
    var call = parseCall(value);
    return onComponentEvent(component, eventName, function (params) {
      if (call.method) callMethod(component, call.method, [params]);
    });
  });

  // ye directives sirf marker hain - state applyState() me lagti hai
  defineDirective('loading', function () { return null; });
  defineDirective('dirty', function () { return null; });
  defineDirective('show', function () { return null; });
  defineDirective('hide', function () { return null; });
  defineDirective('error', function () { return null; });
  defineDirective('ignore', function () { return null; });
  defineDirective('key', function () { return null; });
  defineDirective('confirm', function () { return null; });

  // ============================================================
  //  wire:navigate - SPA jaisa page swap
  // ============================================================
  function clearMarkers(node) {
    walkElements(node, function (el) {
      delete el.__liveDirectives;
      delete el.__liveComponent;
      delete el.__liveDelayDone;
      delete el.__liveDelayTimer;
      delete el.__liveInitDone;
      delete el.__liveDisplay;
    });
  }

  function teardownComponents() {
    components.forEach(function (c) {
      c.timers.forEach(function (t) { clearInterval(t); clearTimeout(t); });
      c.timers = [];
      c.calls.forEach(function (call) { if (call.resolve) call.resolve(null); });
      c.calls = [];
    });
    components.length = 0;
    byId.clear();
  }

  function navigate(url, options) {
    var opts = options || {};
    if (!isFn(root.fetch) || !isFn(root.DOMParser)) {
      hardNavigate(url);
      return Promise.resolve(false);
    }
    return root.fetch(url, {
      headers: { 'X-Live': 'navigate', 'Accept': 'text/html' },
      credentials: 'same-origin'
    }).then(function (response) {
      if (!response || !response.ok) throw new Error('navigate fail: HTTP ' + (response ? response.status : 0));
      return response.text();
    }).then(function (html) {
      var parsed = new root.DOMParser().parseFromString(html, 'text/html');
      var newBody = parsed && parsed.body;
      if (!newBody || !doc.body) { hardNavigate(url); return false; }

      if (parsed.title && doc.title !== parsed.title) doc.title = parsed.title;

      teardownComponents();
      clearMarkers(doc.body);
      morphNode(doc.body, newBody, { navigate: true });
      clearMarkers(doc.body);

      if (root.history && isFn(root.history.pushState)) {
        if (opts.replace) root.history.replaceState({ live: true }, '', url);
        else root.history.pushState({ live: true }, '', url);
      }

      Live.start();
      liveEmit('navigate', { url: url });
      return true;
    }).catch(function (err) {
      warn('navigate fallback:', err && err.message ? err.message : err);
      hardNavigate(url);
      return false;
    });
  }

  // ============================================================
  //  file upload
  // ============================================================
  function uploadFiles(component, property, files) {
    if (!isFn(root.FormData)) return Promise.reject(new Error('FormData available nahi hai'));
    var list = (files && typeof files.length === 'number' && !isFn(files)) ? toArray(files) : [files];
    var form = new root.FormData();
    form.append('_token', config.csrfToken || '');
    form.append('snapshot', component.snapshotB64);
    form.append('property', String(property));
    list.forEach(function (file) { if (file !== null && file !== undefined) form.append('file', file); });

    var headers = { 'X-Live': 'upload', 'Accept': 'application/json' };
    if (config.csrfToken) headers['X-CSRF-Token'] = config.csrfToken;

    log('upload ->', property);
    return root.fetch(config.uploadUri, {
      method: 'POST',
      body: form,
      headers: headers,
      credentials: 'same-origin'
    }).then(function (response) {
      if (!response || !response.ok) throw new Error('upload fail: HTTP ' + (response ? response.status : 0));
      return response.json();
    }).then(function (res) {
      applyResponse(res, [{ component: component, calls: [], generation: component.generation }]);
      return res;
    });
  }

  // ============================================================
  //  boot / start / stop
)NOVAJS",
    // chunk 11 (5985 bytes)
    R"NOVAJS(  // ============================================================
  var started = false;

  function readCsrfFromMeta() {
    if (config.csrfToken) return;
    try {
      if (!isFn(doc.querySelector)) return;
      var meta = doc.querySelector('meta[name="csrf-token"]') || doc.querySelector('meta[name="live-token"]');
      if (meta) {
        var v = attr(meta, 'content');
        if (v) config.csrfToken = v;
      }
    } catch (e) { /* ignore */ }
  }

  function bootComponent(el) {
    if (el.__liveComponent) return el.__liveComponent;
    var component = createComponent(el);
    if (!component) return null;
    return component;
  }

  function collectRoots(scope) {
    var found = [];
    if (isEl(scope) && hasAttr(scope, 'wire:id')) found.push(scope);
    if (scope && isFn(scope.querySelectorAll)) {
      try { found = found.concat(toArray(scope.querySelectorAll('[wire:id]'))); } catch (e) { /* ignore */ }
    }
    // document order (nested component pehle parent ke andar aata hai)
    return found.filter(function (el, i) { return found.indexOf(el) === i; });
  }

  function start(scope) {
    readCsrfFromMeta();
    if (root.LiveConfig && isObj(root.LiveConfig)) {
      for (var k in root.LiveConfig) {
        if (hasOwn(root.LiveConfig, k)) config[k] = root.LiveConfig[k];
      }
    }

    var roots = collectRoots(scope || doc);
    // phase 1: saare components banao (taaki componentOf() sabse nazdeeki component de)
    var fresh = [];
    roots.forEach(function (el) {
      var before = el.__liveComponent;
      var c = bootComponent(el);
      if (c && !before) fresh.push(c);
    });
    // phase 2: init hook
    fresh.forEach(function (c) { triggerHook('component.init', c); });
    // phase 3: directives bind + state
    components.forEach(function (c) {
      bindTree(c, c.el);
      applyState(c);
    });

    started = true;
    connectSocket();
    return Live;
  }

  function stop() {
    components.forEach(function (c) {
      c.timers.forEach(function (t) { clearInterval(t); clearTimeout(t); });
      c.timers = [];
      c.calls.forEach(function (call) { if (call.resolve) call.resolve(null); });
      c.calls = [];
      c.dirty = {};
      clearMarkers(c.el);
      if (c.el) delete c.el.__liveComponent;
    });
    components.length = 0;
    byId.clear();
    started = false;
    closeSocket();
    if (retryTimer) { clearTimeout(retryTimer); retryTimer = null; }
    retryAttempt = 0;
    return Live;
  }

  // ============================================================
  //  public API - window.Live
  // ============================================================
  var Live = {
    version: VERSION,

    start: function (scope) { return start(scope); },
    stop: function () { return stop(); },
    isStarted: function () { return started; },

    find: function (id) { return byId.get(String(id)) || null; },
    all: function () { return components.slice(); },

    on: function (event, cb) { return liveOn(event, cb); },
    off: function (event, cb) { liveOff(event, cb); },
    emit: function (event, detail) { liveEmit(event, detail); return Live; },

    hook: function (name, cb) { return liveHook(name, cb); },
    directive: function (name, handler) { return defineDirective(name, handler); },
    magic: function (name, fn) {
      if (isFn(fn)) magics[String(name)] = fn;
      return Live;
    },

    config: function (options) {
      if (isObj(options)) {
        for (var k in options) {
          if (hasOwn(options, k)) config[k] = options[k];
        }
      }
      return config;
    },

    upload: function (component, property, files) {
      var c = resolveComponent(component);
      if (!c || !c.snapshotB64) return Promise.reject(new Error('Live.upload: component nahi mila'));
      return uploadFiles(c, property, files);
    },

    batch: function (fn) {
      if (!isFn(fn)) return undefined;
      batchDepth++;
      var result;
      try {
        result = fn();
      } catch (e) {
        batchDepth--;
        throw e;
      }
      if (result && isFn(result.then)) {
        return result.then(function (value) {
          batchDepth--;
          if (batchDepth === 0) scheduleFlush();
          return value;
        }, function (err) {
          batchDepth--;
          if (batchDepth === 0) scheduleFlush();
          throw err;
        });
      }
      batchDepth--;
      if (batchDepth === 0) scheduleFlush();
      return result;
    },

    cancel: function (id) {
      if (id === undefined || id === null) {
        components.forEach(cancelComponent);
        return true;
      }
      var c = byId.get(String(id));
      return c ? cancelComponent(c) : false;
    },

    offline: function () { return offlineState; },

    navigate: function (url, options) { return navigate(url, options); },

    connect: function () { connectSocket(); return Live; },
    disconnect: function () { closeSocket(); return Live; },

    wire: function (idOrEl) { return wireLookup(idOrEl); }
  };

  // id / element / component / $wire proxy -> component
  function resolveComponent(x) {
    if (!x) return null;
    if (typeof x === 'string') return byId.get(x) || null;
    if (isEl(x)) return componentOf(x);
    if (typeof x.snapshotB64 === 'string' && x.el) return x;   // component object
    if (x.$el) return componentOf(x.$el);                      // $wire proxy
    return null;
  }

  function wireLookup(idOrEl) {
    if (idOrEl === undefined || idOrEl === null) {
      return components.length ? components[0].$wire : null;
    }
    if (isEl(idOrEl)) {
      var c = componentOf(idOrEl);
      return c ? c.$wire : null;
    }
    var found = byId.get(String(idOrEl));
    return found ? found.$wire : null;
  }

  // window.$wire - inline handlers ke liye ("<button onclick="$wire.increment()">")
  // $wire(id) -> us component ka proxy, seedha $wire.count -> pehla component.
  root.$wire = new Proxy(function (idOrEl) { return wireLookup(idOrEl); }, {
)NOVAJS",
    // chunk 12 (1395 bytes)
    R"NOVAJS(    get: function (target, prop) {
      if (typeof prop === 'symbol' || prop === 'then') return undefined;
      if (prop === 'length' || prop === 'name' || prop === 'prototype') return target[prop];
      var proxy = wireLookup();
      return proxy ? proxy[prop] : undefined;
    },
    set: function (target, prop, value) {
      if (typeof prop === 'symbol') return true;
      var proxy = wireLookup();
      if (proxy) proxy[prop] = value;
      return true;
    },
    apply: function (_target, _thisArg, args) { return wireLookup(args[0]); }
  });

  root.Live = Live;

  // ---- offline/online listeners (auto-retry) ----
  if (isFn(root.addEventListener)) {
    root.addEventListener('online', function () {
      offlineState = false;
      retryAttempt = 0;
      awaitingRetry = false;
      if (retryTimer) { clearTimeout(retryTimer); retryTimer = null; }
      if (hasPendingWork()) scheduleFlush();
      // window ka 'online' event yahi hai - dobara dispatch nahi karte, sirf Live.on listeners
      callLiveListeners('online', {});
    });
    root.addEventListener('offline', function () {
      offlineState = true;
      callLiveListeners('offline', {});
    });
  }

  // ---- auto boot ----
  if (doc.readyState === 'loading' && isFn(doc.addEventListener)) {
    doc.addEventListener('DOMContentLoaded', function () { start(doc); });
  } else {
    start(doc);
  }
})();
)NOVAJS",
};

const std::size_t kLiveJsChunkCount = sizeof(kLiveJsChunks) / sizeof(kLiveJsChunks[0]);

// ek baar banta hai, phir wahi string wapas milti hai (copy nahi hoti)
const std::string& liveJsText()
{
    static const std::string text = []() {
        std::string out;
        out.reserve(67157);
        for (std::size_t i = 0; i < kLiveJsChunkCount; ++i) {
            out += kLiveJsChunks[i];
        }
        return out;
    }();
    return text;
}

// configure kiya hua script URL (khali = default "/live/live.js")
std::string& configuredScriptUrl()
{
    static std::string url;
    return url;
}

} // namespace

std::string script()
{
    return liveJsText();
}

std::size_t scriptSize()
{
    return liveJsText().size();
}

std::string scriptTag()
{
    std::string out;
    out.reserve(liveJsText().size() + 17);
    out += "<script>";
    out += liveJsText();
    out += "<" "/script>";   // split rakha hai taaki is file me bhi script-close na aaye
    return out;
}

std::string scriptUrl()
{
    const std::string& url = configuredScriptUrl();
    return url.empty() ? std::string("/live/live.js") : url;
}

void setScriptUrl(const std::string& url)
{
    configuredScriptUrl() = url;
}

std::string scriptSrcTag()
{
    return "<script src=\"" + scriptUrl() + "\"><" "/script>";
}

} // namespace Live
} // namespace nova
