#!/usr/bin/python3
# probe.py URL JS [seconds]: load URL in the temporary profile, evaluate JS after a delay and print it
import os, sys, gi
gi.require_version('Gtk', '3.0'); gi.require_version('WebKit2', '4.1')
from gi.repository import Gtk, GLib, WebKit2
url, js = sys.argv[1], sys.argv[2]; secs = int(sys.argv[3]) if len(sys.argv) > 3 else 60
D = '/tmp/s2prof/surface2-browser'
m = WebKit2.WebsiteDataManager(base_data_directory=D, base_cache_directory='/tmp/s2prof/cache/surface2-browser')
ctx = WebKit2.WebContext.new_with_website_data_manager(m)
m.get_cookie_manager().set_persistent_storage(D + '/cookies.sqlite', WebKit2.CookiePersistentStorage.SQLITE)
s = WebKit2.Settings()
s.set_user_agent('Mozilla/5.0 (iPad; CPU OS 18_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Mobile/15E148 Safari/604.1')
if os.environ.get('WEBKIT_DISABLE_COMPOSITING_MODE') == '0':
    s.set_hardware_acceleration_policy(WebKit2.HardwareAccelerationPolicy.ALWAYS)
win = Gtk.Window(); win.set_default_size(1500, 950)
view = WebKit2.WebView.new_with_context(ctx); view.set_settings(s); win.add(view); win.show_all()
def done(v, res, _):
    try: print('RESULT', v.evaluate_javascript_finish(res).to_string(), flush=True)
    except GLib.Error as e: print('JS error', e.message, flush=True)
    GLib.timeout_add(500, Gtk.main_quit)
GLib.timeout_add_seconds(secs, lambda: view.evaluate_javascript(js, -1, None, None, None, done, None) and False)
view.load_uri(url); Gtk.main()
