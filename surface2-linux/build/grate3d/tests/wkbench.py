#!/usr/bin/python3
# wkbench: przewija strone w WebKitGTK (GTK 3) przez 8 s i podaje liczbe klatek/s (requestAnimationFrame).
# Uzycie: wkbench.py URL [szer wys];  porownanie: WEBKIT_DISABLE_COMPOSITING_MODE=1 (CPU) / =0 (GL).
import gi, sys
gi.require_version('Gtk', '3.0'); gi.require_version('WebKit2', '4.1')
from gi.repository import Gtk, WebKit2, GLib
url = sys.argv[1]
W, H = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 3 else (1600, 950)
w = Gtk.Window(); w.set_default_size(W, H); w.move(100, 60)
v = WebKit2.WebView(); w.add(v); w.show_all()
JS = """(function(){var n=0,t0=performance.now(),y=0,late=0,last=t0;
function f(){var t=performance.now(); if(t-last>50) late++; last=t; n++; y+=40;
 var m=Math.max(1,document.documentElement.scrollHeight-innerHeight); window.scrollTo(0,y%m);
 if(t-t0<8000) requestAnimationFrame(f); else window.__r=(n/((t-t0)/1000)).toFixed(1)+' fps, '+late+' frames >50ms, page height '+document.documentElement.scrollHeight;}
requestAnimationFrame(f);})(); 'started'"""
def show(view, res):
    try: print(view.evaluate_javascript_finish(res).to_string(), flush=True)
    except Exception as e: print("JS error", e, flush=True)
    Gtk.main_quit()
def poll():
    v.evaluate_javascript("String(window.__r)", -1, None, None, None, show); return False
started = [False]
def start():
    # ciezkie strony (reklamy, sledzenie) potrafia nie zglosic konca ladowania: start najpozniej po 30 s
    if not started[0]:
        started[0] = True
        GLib.timeout_add(4000, lambda: v.evaluate_javascript(JS, -1, None, None, None, None) and False)
        GLib.timeout_add(20000, poll)
    return False
def loaded(view, ev):
    if ev == WebKit2.LoadEvent.FINISHED:
        start()
v.connect('load-changed', loaded)
v.connect('web-process-terminated', lambda view, reason: print('web process terminated:', reason.value_nick, flush=True))
v.load_uri(url)
GLib.timeout_add_seconds(30, start)
GLib.timeout_add_seconds(100, Gtk.main_quit)
Gtk.main()
