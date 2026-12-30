// Injected into every page by surface2-browser (SURFACE2_BROWSER_CALM=0 turns it off).
// An endless CSS animation on an element nobody can see (YouTube Music keeps a spinner with
// visibility:hidden running) makes WebKit composite every frame: half a core for identical
// pictures.  Such animations are paused, and started again when their element becomes visible.
(function () {
  if (!document.getAnimations) return;
  var held = [];
  function shown(el) {
    var r = el.getBoundingClientRect();
    if (r.width < 1 || r.height < 1) return false;
    if (r.bottom < 0 || r.right < 0 || r.top > innerHeight || r.left > innerWidth) return false;
    for (var e = el; e && e.nodeType === 1; e = e.parentElement || (e.getRootNode && e.getRootNode().host)) {
      var s = getComputedStyle(e);
      if (s.display === 'none' || s.visibility !== 'visible' && e === el || parseFloat(s.opacity) === 0) return false;
    }
    return true;
  }
  function tick() {
    if (document.visibilityState !== 'visible') return;
    held = held.filter(function (a) {
      var t = a.effect && a.effect.target;
      if (!t || !t.isConnected || a.playState !== 'paused') return false;
      if (!shown(t)) return true;
      try { a.play(); } catch (e) {}
      return false;
    });
    document.getAnimations().forEach(function (a) {
      if (a.playState !== 'running') return;
      var t = a.effect && a.effect.target;
      if (!t || !a.effect.getComputedTiming || a.effect.getComputedTiming().iterations !== Infinity) return;
      if (shown(t)) return;
      try { a.pause(); held.push(a); } catch (e) {}
    });
  }
  setInterval(tick, 1000);
})();
