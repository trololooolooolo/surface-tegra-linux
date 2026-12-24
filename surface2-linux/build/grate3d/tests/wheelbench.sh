#!/bin/sh
# wheelbench.sh URL [seconds to wait for the page]: scroll a page with mouse-wheel events (what a finger or
# a wheel does: scrolling handled by the compositor) and report the frames the window process showed per second.
# Needs /tmp/uifps.py and a driver with GRATE_READ_MAP_LOG.  Extra environment is passed through.
export DISPLAY=:0; . /opt/grate/env; cd /tmp
cat > /tmp/wheelbench.py <<'PY'
import gi, sys
gi.require_version('Gtk', '3.0'); gi.require_version('WebKit2', '4.1')
from gi.repository import Gtk, WebKit2
w = Gtk.Window(); w.set_default_size(1600, 950); w.move(100, 60)
s = WebKit2.Settings(); s.set_hardware_acceleration_policy(WebKit2.HardwareAccelerationPolicy.ALWAYS)
s.set_user_agent('Mozilla/5.0 (iPad; CPU OS 18_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Mobile/15E148 Safari/604.1')
v = WebKit2.WebView(); v.set_settings(s); w.add(v); w.show_all(); v.load_uri(sys.argv[1]); Gtk.main()
PY
: > /tmp/wheel.log
GRATE_READ_MAP_LOG=1 Malloc=1 WEBKIT_DISABLE_COMPOSITING_MODE=0 GST_PLUGIN_FEATURE_RANK=v4l2slh264dec:NONE python3 /tmp/wheelbench.py "$1" >> /tmp/wheel.log 2>&1 &
B=$!
sleep ${2:-25}
xdotool mousemove 900 600
echo MARK >> /tmp/wheel.log
i=0; while [ $i -lt 200 ]; do xdotool click 5; sleep 0.03; i=$((i+1)); done
sleep 1
kill $B 2>/dev/null
sed -n '/MARK/,$p' /tmp/wheel.log > /tmp/wheel2.log
python3 /tmp/uifps.py /tmp/wheel2.log
