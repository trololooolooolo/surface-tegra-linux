(function(){
  var v = document.querySelector('video'); if (!v) return 'no video';
  if (!window.__vl) {
    window.__vl = [];
    ['pause','play','playing','waiting','stalled','seeking','ratechange','emptied','ended','suspend'].forEach(function (n) {
      v.addEventListener(n, function () { window.__vl.push(Math.round(performance.now()) + ' ' + n + ' t=' + v.currentTime.toFixed(1)); }, true);
    });
    var op = HTMLMediaElement.prototype.pause;
    HTMLMediaElement.prototype.pause = function () { window.__vl.push(Math.round(performance.now()) + ' pause() called from ' + (new Error().stack || '').split('\n').slice(1, 4).join(' < ').slice(0, 260)); return op.apply(this, arguments); };
    ['touchstart','touchmove','touchend','pointerdown','click'].forEach(function (n) { window.__tc = window.__tc || {};
      window.addEventListener(n, function (e) { window.__tc[n] = (window.__tc[n] || 0) + 1; if (n === 'click') window.__vl.push(Math.round(performance.now()) + ' click on ' + e.target.tagName + '.' + String(e.target.className).slice(0, 40)); }, true); });
    var last = performance.now();
    setInterval(function () { var n = performance.now(); if (n - last > 400) window.__vl.push(Math.round(n) + ' main thread blocked ' + Math.round(n - last - 100) + ' ms'); last = n; }, 100);
  }
  window.__vl.length = 0; window.__tc = {};
  return 'logging, t=' + v.currentTime.toFixed(1) + (v.paused ? ' PAUSED' : '');
})()
