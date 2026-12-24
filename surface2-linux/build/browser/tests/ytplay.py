#!/usr/bin/python3
# ytplay.py URL [ua-preset] [seconds]: load a page with a <video>, let it play and report progress.
# Run with the same environment as surface2-browser (grate libraries, Malloc=1).
import os, sys, json
import gi
gi.require_version('Gtk', '3.0')
gi.require_version('WebKit2', '4.1')
gi.require_version('Soup', '3.0')
from gi.repository import Gtk, GLib, WebKit2, Soup

UA = {
    'desktop': 'Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Safari/605.1.15',
    'tablet': 'Mozilla/5.0 (iPad; CPU OS 18_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Mobile/15E148 Safari/604.1',
}
url = sys.argv[1]
ua = sys.argv[2] if len(sys.argv) > 2 else 'desktop'
secs = int(sys.argv[3]) if len(sys.argv) > 3 else 40

JS = """(function(){var v=document.querySelector('video'); if(!v) return JSON.stringify({video:false});
var q=v.getVideoPlaybackQuality?v.getVideoPlaybackQuality():{};
return JSON.stringify({t:v.currentTime,paused:v.paused,ready:v.readyState,w:v.videoWidth,h:v.videoHeight,
total:q.totalVideoFrames,dropped:q.droppedVideoFrames,err:v.error?v.error.code:0,src:(v.currentSrc||'').slice(0,24)});})()"""

# YT_JS: an expression to evaluate every 5 s instead of the playback report
JS = os.environ.get('YT_JS', JS)
win = Gtk.Window(); win.set_default_size(1600, 950)
s = WebKit2.Settings()
s.set_media_playback_requires_user_gesture(False)
s.set_enable_webgl(False)
if ua in UA:
    s.set_user_agent(UA[ua])
if os.environ.get('WEBKIT_DISABLE_COMPOSITING_MODE') == '0':
    s.set_hardware_acceleration_policy(WebKit2.HardwareAccelerationPolicy.ALWAYS)
# nothing is kept; the cookie declines Google's consent screen so that the watch page opens
context = WebKit2.WebContext.new_ephemeral()
# YT_AVC=1: tell the page that only H.264 can be played (YouTube then serves avc1 instead of VP9/AV1);
# YT_Q=hd1080|hd720|large: quality the YouTube player should start with.
ucm = WebKit2.UserContentManager()
pre = ''
if os.environ.get('YT_AVC') == '1':
    pre += """(function(){var bad=/vp0?9|vp8|av01|av1/i;
if(window.MediaSource){var o=MediaSource.isTypeSupported.bind(MediaSource);MediaSource.isTypeSupported=function(t){return !bad.test(t)&&o(t);};}
var c=HTMLMediaElement.prototype.canPlayType;HTMLMediaElement.prototype.canPlayType=function(t){return bad.test(t)?'':c.call(this,t);};
if(navigator.mediaCapabilities){var d=navigator.mediaCapabilities.decodingInfo.bind(navigator.mediaCapabilities);
navigator.mediaCapabilities.decodingInfo=function(cfg){var t=(cfg.video&&cfg.video.contentType)||'';
if(bad.test(t))return Promise.resolve({supported:false,smooth:false,powerEfficient:false});return d(cfg);};}})();"""
if os.environ.get('YT_Q'):
    pre += """try{var now=Date.now();localStorage.setItem('yt-player-quality',JSON.stringify({data:JSON.stringify({quality:%d,previousQuality:%d}),expiration:now+864e5*30,creation:now}));}catch(e){}""" % (
        {'hd1080': 1080, 'hd720': 720, 'large': 480}[os.environ['YT_Q']],) * 2
# YT_PRE_FILE: a script file injected at document start into the top frame (e.g. ytembed/page.js);
# its rectangle reports are printed.
if os.environ.get('YT_PRE_FILE'):
    ucm.add_script(WebKit2.UserScript.new(open(os.environ['YT_PRE_FILE']).read(), WebKit2.UserContentInjectedFrames.TOP_FRAME,
                                          WebKit2.UserScriptInjectionTime.START, None, None))
    ucm.register_script_message_handler('s2yt')
    ucm.connect('script-message-received::s2yt',
                lambda m, r: print('RECT', r.get_js_value().to_string().replace('\n', ' | ')[-70:], flush=True))
if pre:
    ucm.add_script(WebKit2.UserScript.new(pre, WebKit2.UserContentInjectedFrames.ALL_FRAMES,
                                          WebKit2.UserScriptInjectionTime.START, None, None))
view = WebKit2.WebView(web_context=context, user_content_manager=ucm); view.set_settings(s)
win.add(view); win.show_all()
view.connect('web-process-terminated', lambda v, r: print('web process terminated:', r.value_nick, flush=True))
n = [0]

def done(v, res, _):
    try:
        r = v.evaluate_javascript_finish(res)
        print('%3ds %s' % (n[0], r.to_string()), flush=True)
    except GLib.Error as e:
        print('%3ds JS error %s' % (n[0], e.message), flush=True)

def tick():
    n[0] += 5
    view.evaluate_javascript(JS, -1, None, None, None, done, None)
    if n[0] >= secs:
        GLib.timeout_add(1500, Gtk.main_quit)
        return False
    return True

GLib.timeout_add_seconds(5, tick)
cookie = Soup.Cookie.new('SOCS', 'CAI', '.youtube.com', '/', -1)
cookie.set_secure(True)
context.get_cookie_manager().add_cookie(cookie, None, lambda cm, res: view.load_uri(url))
Gtk.main()
