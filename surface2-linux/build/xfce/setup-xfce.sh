#!/bin/bash
# Switch the Surface 2 from Phosh to a light X11 desktop: XFCE without compositing on the
# modesetting driver with acceleration off (plain shadow framebuffer), Onboard as OSK.
# Run as root on the tablet after the packages are installed. Idempotent.
set -eu
U=surface; H=/home/$U
mkdir -p /etc/X11/xorg.conf.d /etc/lightdm/lightdm.conf.d
cat > /etc/X11/xorg.conf.d/20-surface2.conf <<'X'
# Tegra 4: no GPU driver. Never let Xorg use glamor (GL on llvmpipe) - draw straight to a shadow framebuffer.
Section "Device"
    Identifier "tegra-kms"
    Driver     "modesetting"
    Option     "kmsdev" "/dev/dri/card0"
    Option     "AccelMethod" "none"
    Option     "ShadowFB" "true"
EndSection
Section "ServerFlags"
    Option "BlankTime" "0"
    Option "StandbyTime" "0"
    Option "SuspendTime" "0"
    Option "OffTime" "0"
EndSection
X
cat > /etc/lightdm/lightdm.conf.d/50-surface2.conf <<X
[Seat:*]
autologin-user=$U
autologin-user-timeout=0
autologin-session=xfce
user-session=xfce
greeter-session=lightdm-gtk-greeter
X
C=$H/.config/xfce4/xfconf/xfce-perchannel-xml
mkdir -p $C $H/.config/autostart
cat > $C/xfwm4.xml <<'X'
<?xml version="1.0" encoding="UTF-8"?>
<channel name="xfwm4" version="1.0">
  <property name="general" type="empty">
    <property name="use_compositing" type="bool" value="false"/>
    <property name="theme" type="string" value="Default-hdpi"/>
    <property name="title_font" type="string" value="Sans Bold 11"/>
    <property name="box_move" type="bool" value="true"/>
    <property name="box_resize" type="bool" value="true"/>
    <property name="workspace_count" type="int" value="1"/>
  </property>
</channel>
X
cat > $C/xsettings.xml <<'X'
<?xml version="1.0" encoding="UTF-8"?>
<channel name="xsettings" version="1.0">
  <property name="Xft" type="empty">
    <property name="DPI" type="int" value="144"/>
  </property>
  <property name="Gtk" type="empty">
    <property name="CursorThemeSize" type="int" value="32"/>
    <property name="FontName" type="string" value="Sans 11"/>
  </property>
  <property name="Net" type="empty">
    <property name="ThemeName" type="string" value="Adwaita"/>
    <property name="IconThemeName" type="string" value="Adwaita"/>
    <property name="EnableEventSounds" type="bool" value="false"/>
  </property>
</channel>
X
cat > $C/xfce4-power-manager.xml <<'X'
<?xml version="1.0" encoding="UTF-8"?>
<channel name="xfce4-power-manager" version="1.0">
  <property name="xfce4-power-manager" type="empty">
    <property name="dpms-enabled" type="bool" value="false"/>
    <property name="blank-on-ac" type="int" value="0"/>
    <property name="blank-on-battery" type="int" value="0"/>
    <property name="lock-screen-suspend-hibernate" type="bool" value="false"/>
  </property>
</channel>
X
cat > $C/thunar.xml <<'X'
<?xml version="1.0" encoding="UTF-8"?>
<channel name="thunar" version="1.0">
  <property name="misc-single-click" type="bool" value="true"/>
</channel>
X
cat > $C/xfce4-desktop.xml <<'X'
<?xml version="1.0" encoding="UTF-8"?>
<channel name="xfce4-desktop" version="1.0">
  <property name="desktop-icons" type="empty">
    <property name="single-click" type="bool" value="true"/>
    <property name="icon-size" type="uint" value="64"/>
  </property>
</channel>
X
# first-start panel dialog: take the stock layout, but touch-sized
if [ ! -f $C/xfce4-panel.xml ] && [ -f /etc/xdg/xfce4/panel/default.xml ]; then
    sed -e 's|<property name="size" type="uint" value="[0-9]*"/>|<property name="size" type="uint" value="48"/>|g' /etc/xdg/xfce4/panel/default.xml > $C/xfce4-panel.xml
fi
cat > $H/.config/autostart/onboard.desktop <<'X'
[Desktop Entry]
Type=Application
Name=Onboard
Exec=onboard
X-GNOME-Autostart-enabled=true
X
cat > $H/.config/autostart/surface2-x.desktop <<'X'
[Desktop Entry]
Type=Application
Name=Surface2 X tweaks
Exec=sh -c "xset s off -dpms; xset s noblank"
X
chown -R $U:$U $H/.config
# Onboard: dock at the bottom, show itself when a text field gets focus, keep a floating toggle icon.
cat > /usr/share/glib-2.0/schemas/90_surface2.gschema.override <<'X'
[org.onboard]
start-minimized=false
show-status-icon=true
xembed-onboard=false
[org.onboard.window]
docking-enabled=true
force-to-top=true
[org.onboard.window.landscape]
dock-height=330
[org.onboard.auto-show]
enabled=true
[org.onboard.icon-palette]
in-use=true
[org.gnome.desktop.interface]
toolkit-accessibility=true
X
glib-compile-schemas /usr/share/glib-2.0/schemas 2>&1 | grep -v "^$" | head -5 || true
systemctl disable -q phosh.service 2>/dev/null || true
systemctl enable -q lightdm.service 2>/dev/null || true
echo /usr/sbin/lightdm > /etc/X11/default-display-manager
echo "setup-xfce: done"

# The Windows button under the screen is KEY_LEFTMETA on the "GPIO Buttons" device: one press
# shows the desktop, the next brings the windows back.  (Run inside the user's session.)
xfconf-query -c xfce4-keyboard-shortcuts -p "/xfwm4/custom/Super_L" -n -t string -s show_desktop_key 2>/dev/null || true
