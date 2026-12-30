(function(){
  // jsprof.js: attribute main-thread JavaScript time on a live page.  Wraps timers, rAF, a few
  // layout-forcing getters and measures event dispatch (window capture -> window bubble) per type.
  // Call again to read and reset: returns JSON.
  if (window.__jp) { var out = JSON.stringify(window.__jp.report()); window.__jp.reset(); return out; }
  var P = window.__jp = { t: {}, n: {}, stacks: {}, ev: {}, evn: {} };
  function add(k, ms) { P.t[k] = (P.t[k] || 0) + ms; P.n[k] = (P.n[k] || 0) + 1; }
  function tag(f) { return String(f).replace(/\s+/g, ' ').slice(0, 70); }
  function wrapCb(kind, f) {
    if (typeof f !== 'function') return f;
    var k = kind + ' ' + tag(f);
    return function () { var t0 = performance.now(); try { return f.apply(this, arguments); } finally { add(k, performance.now() - t0); } };
  }
  ['setTimeout', 'setInterval', 'requestAnimationFrame'].forEach(function (n) {
    var o = window[n]; window[n] = function (f) { var a = Array.prototype.slice.call(arguments); a[0] = wrapCb(n, f); return o.apply(window, a); };
  });
  function wrapGetter(proto, prop) {
    var d = Object.getOwnPropertyDescriptor(proto, prop); if (!d || !d.get) return;
    Object.defineProperty(proto, prop, { configurable: true, enumerable: d.enumerable, set: d.set, get: function () {
      var t0 = performance.now(); var v = d.get.call(this); var ms = performance.now() - t0;
      var k = 'get ' + prop; add(k, ms);
      if (ms > 2) { var s = (new Error().stack || '').split('\n').slice(1, 7).map(function (l) { return l.split('@')[0] + ':' + (l.match(/:(\d+:\d+)$/) || [])[1]; }).join(' < ');
        P.stacks[k + ' | ' + s] = (P.stacks[k + ' | ' + s] || 0) + Math.round(ms); }
      return v; } });
  }
  ['scrollLeft', 'scrollTop', 'scrollWidth', 'scrollHeight', 'clientWidth', 'clientHeight'].forEach(function (p) { wrapGetter(Element.prototype, p); });
  ['offsetWidth', 'offsetHeight', 'offsetTop', 'offsetLeft'].forEach(function (p) { wrapGetter(HTMLElement.prototype, p); });
  var gbcr = Element.prototype.getBoundingClientRect;
  Element.prototype.getBoundingClientRect = function () { var t0 = performance.now(); var v = gbcr.call(this); add('getBoundingClientRect', performance.now() - t0); return v; };
  var gcs = window.getComputedStyle;
  window.getComputedStyle = function () { var t0 = performance.now(); var v = gcs.apply(window, arguments); add('getComputedStyle', performance.now() - t0); return v; };
  var open = {};
  ['touchstart', 'touchmove', 'touchend', 'pointermove', 'pointerdown', 'pointerup', 'pointerover', 'pointerout', 'mousemove', 'mouseover', 'mouseout', 'wheel', 'mousewheel', 'click'].forEach(function (n) {
    window.addEventListener(n, function () { open[n] = performance.now(); }, true);
    window.addEventListener(n, function () { if (open[n]) { P.ev[n] = (P.ev[n] || 0) + performance.now() - open[n]; P.evn[n] = (P.evn[n] || 0) + 1; open[n] = 0; } }, false);
  });
  P.reset = function () { P.t = {}; P.n = {}; P.stacks = {}; P.ev = {}; P.evn = {}; P.since = performance.now(); };
  P.report = function () {
    function top(o, cnt, n) { return Object.keys(o).sort(function (a, b) { return o[b] - o[a]; }).slice(0, n).map(function (k) { return Math.round(o[k]) + ' ms ' + (cnt ? '(' + cnt[k] + 'x) ' : '') + k; }); }
    return { wallMs: Math.round(performance.now() - P.since), callbacks: top(P.t, P.n, 14), events: top(P.ev, P.evn, 14), stacks: top(P.stacks, null, 8) };
  };
  P.since = performance.now();
  return 'installed';
})()
