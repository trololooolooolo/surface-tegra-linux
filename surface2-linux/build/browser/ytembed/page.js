// Injected at document start into top-level youtube.com pages by surface2-browser.
// 1. The page's own player is switched off: decoding inside the page stalls on this tablet and
//    takes every core.  The page keeps working as a catalogue (search, lists, comments).
// 2. The place where the player would be is reported to the browser, which puts mpv there.
(function () {
  if (window.top !== window) return;
  var no = function () { return false; };
  try { if (window.MediaSource) MediaSource.isTypeSupported = no; } catch (e) {}
  try { if (window.ManagedMediaSource) ManagedMediaSource.isTypeSupported = no; } catch (e) {}
  var P = HTMLMediaElement.prototype;
  P.canPlayType = function () { return ''; };
  P.play = function () { return Promise.reject(new DOMException('disabled', 'NotAllowedError')); };
  P.load = function () {};
  try {
    Object.defineProperty(P, 'src', { set: function () {}, get: function () { return ''; }, configurable: true });
    Object.defineProperty(P, 'srcObject', { set: function () {}, get: function () { return null; }, configurable: true });
  } catch (e) {}
  if (navigator.mediaCapabilities) {
    navigator.mediaCapabilities.decodingInfo = function () {
      return Promise.resolve({ supported: false, smooth: false, powerEfficient: false });
    };
  }
  // Nothing inside the switched-off player is painted (its spinner alone kept the page
  // compositing 60 frames/s under the film); the box keeps its size, which is what is measured.
  var css = document.createElement('style');
  css.textContent = '#movie_player *, #player-container-id *, ytm-player *, #shorts-player * ' +
    '{ visibility: hidden !important; animation: none !important; transition: none !important; }';
  (document.head || document.documentElement).appendChild(css);
  var SEL = ['#movie_player', 'ytd-player', '#player-container-id', 'ytm-player', '.player-container',
             '#shorts-player', '#player', 'video'];
  var last = '';
  function find() {
    for (var i = 0; i < SEL.length; i++) {
      var list = document.querySelectorAll(SEL[i]);
      for (var j = 0; j < list.length; j++) {
        var r = list[j].getBoundingClientRect();
        if (r.width > 150 && r.height > 80) return r;
      }
    }
    return null;
  }
  // Endless animations (YouTube's spinners; one sits outside the player) keep the page
  // compositing every frame, which takes a core away from the film: they are paused.
  var count = 0, lastTick = 0, onTime = 0, href = '';
  function calm() {
    if (!document.getAnimations) return;
    document.getAnimations().forEach(function (a) {
      try {
        var t = a.effect && a.effect.getComputedTiming && a.effect.getComputedTiming();
        if (t && t.iterations === Infinity && a.playState === 'running') a.pause();
      } catch (e) {}
    });
  }
  function tick() {
    if (document.visibilityState !== 'visible') return;
    var watch = /^\/(watch|shorts\/|live\/)/.test(location.pathname);
    if (watch && count++ % 4 === 0) calm();
    // "calm": the page has loaded and its main thread has been free for two seconds (this timer
    // fired on time eight times in a row).  The browser holds the film until then.
    var now = Date.now();
    if (location.href !== href) { href = location.href; onTime = 0; }
    onTime = (document.readyState === 'complete' && now - lastTick < 400) ? onTime + 1 : 0;
    lastTick = now;
    var r = watch ? find() : null;
    var m = location.href + '\n' + (r ? [r.left, r.top, r.width, r.height].map(Math.round).join(' ') : 'none') +
            '\n' + innerWidth + ' ' + innerHeight + '\n' + (onTime >= 8 ? 'calm' : 'busy');
    if (m === last) return;
    last = m;
    try { webkit.messageHandlers.s2yt.postMessage(m); } catch (e) {}
  }
  setInterval(tick, 250);
  addEventListener('scroll', tick, { passive: true, capture: true });
  addEventListener('resize', tick);
  document.addEventListener('visibilitychange', function () { last = ''; tick(); });
})();
