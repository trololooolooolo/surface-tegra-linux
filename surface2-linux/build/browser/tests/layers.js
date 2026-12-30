(function(){
  // layers.js: what inside the queue list creates render layers / is hidden but still laid out
  var sc = document.querySelector('ytmusic-tab-renderer#tab-renderer');
  var all = sc.getElementsByTagName('*'), c = { nodes: all.length, positioned: 0, opacity: 0, transform: 0, overflow: 0, willChange: 0, filter: 0, hiddenVis: 0, displayNone: 0, zero: 0 }, tags = {}, layerTags = {};
  for (var i = 0; i < all.length; i++) {
    var e = all[i], s = getComputedStyle(e), L = 0;
    if (s.display === 'none') { c.displayNone++; continue; }
    if (s.position !== 'static') { c.positioned++; L = 1; }
    if (s.opacity !== '1') { c.opacity++; L = 1; }
    if (s.transform !== 'none') { c.transform++; L = 1; }
    if (s.overflowX !== 'visible' || s.overflowY !== 'visible') { c.overflow++; L = 1; }
    if (s.willChange !== 'auto') { c.willChange++; L = 1; }
    if (s.filter !== 'none' || s.webkitMaskImage !== 'none') { c.filter++; L = 1; }
    if (s.visibility !== 'visible') c.hiddenVis++;
    if (e.offsetWidth === 0 && e.offsetHeight === 0) c.zero++;
    var t = e.tagName.toLowerCase(); tags[t] = (tags[t] || 0) + 1;
    if (L) layerTags[t + (e.id ? '#' + e.id : '') + (s.position !== 'static' ? ':' + s.position : '') + (s.opacity !== '1' ? ':op' + s.opacity : '') + (s.transform !== 'none' ? ':tf' : '') + (s.willChange !== 'auto' ? ':wc=' + s.willChange : '') + ((s.overflowX !== 'visible' || s.overflowY !== 'visible') ? ':ov' : '')] = (layerTags[t + (e.id ? '#' + e.id : '') + (s.position !== 'static' ? ':' + s.position : '') + (s.opacity !== '1' ? ':op' + s.opacity : '') + (s.transform !== 'none' ? ':tf' : '') + (s.willChange !== 'auto' ? ':wc=' + s.willChange : '') + ((s.overflowX !== 'visible' || s.overflowY !== 'visible') ? ':ov' : '')] || 0) + 1;
  }
  function top(o, n) { return Object.keys(o).sort(function (a, b) { return o[b] - o[a]; }).slice(0, n).map(function (k) { return k + '=' + o[k]; }); }
  return JSON.stringify({ counts: c, layerMakers: top(layerTags, 28), tags: top(tags, 14) });
})()
