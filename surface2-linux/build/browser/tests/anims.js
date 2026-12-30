(function(){
  if (!window.__h) { window.__h = 1; window.__raf = 0; var o = window.requestAnimationFrame;
    window.requestAnimationFrame = function (f) { window.__raf++; return o.call(window, f); }; }
  var v = document.querySelector('video');
  return JSON.stringify({ raf: window.__raf,
    v: v ? { t: Math.round(v.currentTime), paused: v.paused, ready: v.readyState, w: v.videoWidth } : null,
    anims: document.getAnimations().filter(function (a) { return a.playState === 'running'; }).slice(0, 10).map(function (a) {
      var t = a.effect && a.effect.target, r = t ? t.getBoundingClientRect() : {}, s = t ? getComputedStyle(t) : {};
      var c = a.effect && a.effect.getComputedTiming ? a.effect.getComputedTiming() : {};
      return (t ? t.tagName.toLowerCase() + '#' + t.id + '.' + String(t.className).slice(0, 30) : '?') + ' ' +
        (a.animationName || a.transitionProperty || '') + ' it=' + c.iterations + ' [' + [r.left, r.top, r.width, r.height].map(Math.round) + '] op=' + s.opacity + ' vis=' + s.visibility + ' disp=' + s.display; }) });
})()
