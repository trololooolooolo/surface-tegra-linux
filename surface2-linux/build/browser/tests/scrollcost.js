(function(){
  // scrollcost.js: scroll the queue list one step per frame, down and back, and report per-frame
  // main-thread cost: [ms flushing pending layout, ms in scrollTop setter, ms in forced layout, ms frame-to-frame].
  var item = document.querySelector(window.__scSel || 'ytmusic-player-queue-item');
  var sc = null;
  for (var e = item; e; e = e.parentElement || (e.getRootNode && e.getRootNode().host)) {
    if (e.nodeType !== 1) continue;
    var s = getComputedStyle(e);
    if (/(auto|scroll)/.test(s.overflowY) && e.scrollHeight > e.clientHeight + 20) { sc = e; break; }
  }
  if (!sc) return 'no scroller';
  sc.scrollTop = 0;
  var r = window.__sc = { set: 0, layout: 0, frames: 0, total: 0, max: 0 };
  var n = 0, dir = 1, last = 0;
  function step(now) {
    if (last) { var d = now - last; r.total += d; r.frames++; if (d > r.max) r.max = Math.round(d); }
    last = now;
    var tp = performance.now();
    void document.body.offsetHeight;                 // flush whatever style/layout was already pending
    r.pending = (r.pending || 0) + performance.now() - tp;
    var t0 = performance.now();
    if (window.__scNoScroll) void 0; else sc.scrollTop += 60 * dir;
    var t1 = performance.now();
    void sc.offsetHeight;
    var t2 = performance.now();
    r.set += t1 - t0; r.layout += t2 - t1;
    if (++n === 40) dir = -1;
    if (n < 80) requestAnimationFrame(step); else { r.done = 1; r.msPerFrame = Math.round(r.total / r.frames); r.set = Math.round(r.set / n * 10) / 10; r.layout = Math.round(r.layout / n * 10) / 10; r.pending = Math.round(r.pending / n * 10) / 10; r.total = Math.round(r.total); }
  }
  requestAnimationFrame(step);
  return 'started';
})()
