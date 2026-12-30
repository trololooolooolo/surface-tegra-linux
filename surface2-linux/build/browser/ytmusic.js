// Injected into music.youtube.com at document start by surface2-browser
// (SURFACE2_BROWSER_YTMUSIC=0 turns it off).
// While a finger scrolls the side panel (queue, lyrics, related), YouTube Music's own handlers for
// pointer moves, touch moves and wheel steps run on every event: about 17 ms + 4 ms + 5 ms each,
// with forced layout, on top of the scroll itself.  The page's main thread then falls seconds
// behind the finger and the audio buffer is not refilled.  Scrolling is done by the browser, not
// by those handlers, so during such a gesture (and its momentum) they are skipped.  Touches that
// start anywhere else - sliders, buttons, the player bar - reach the page unchanged.
(function () {
  if (window.top !== window) return;
  var quiet = 0;                                   // performance.now() until which events are skipped
  var MOVES = ['touchmove', 'pointermove', 'pointerover', 'pointerout', 'pointerenter', 'pointerleave',
               'mousemove', 'mouseover', 'mouseout', 'mouseenter', 'mouseleave', 'wheel', 'mousewheel'];
  function inPanel(el) {
    return !!(el && el.closest && el.closest('#side-panel, ytmusic-player-queue, ytmusic-tab-renderer'));
  }
  window.addEventListener('touchstart', function (e) {
    quiet = (e.touches.length === 1 && inPanel(e.target)) ? Infinity : 0;
  }, true);
  function lifted() { if (quiet === Infinity) quiet = performance.now() + 1500; }   // momentum scrolling
  window.addEventListener('touchend', lifted, true);
  window.addEventListener('touchcancel', lifted, true);
  MOVES.forEach(function (type) {
    window.addEventListener(type, function (e) {
      if (quiet && performance.now() < quiet) e.stopImmediatePropagation();
    }, true);
  });
})();
