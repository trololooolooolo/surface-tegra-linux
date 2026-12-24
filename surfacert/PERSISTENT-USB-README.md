# USB stick with persistent storage (persistence) — Ubuntu 26.04.1 LTS

Goal: a live USB that **remembers settings across restarts** (SSH key, packages,
configuration), so you don't have to run `prepare-live.sh` from scratch every time.
Optionally, a faster start by loading the system into RAM (`toram`).

The newest stable release today is **Ubuntu 26.04.1 LTS "Resolute Raccoon"** — and that's
what I recommend (a newer kernel = better card-reader support than on 24.04, supported until 2031).

---

## What to download (on the Windows laptop)

1. **Ubuntu 26.04.1 LTS Desktop ISO (amd64)** — https://ubuntu.com/download/desktop
   (~6 GB file, named something like `ubuntu-26.04.1-desktop-amd64.iso`)
2. **Rufus** (portable version, installs nothing) — https://rufus.ie

USB stick: **16 GB minimum, 32 GB recommended** (persistent storage eats up space).
NOTE: the entire contents of the USB stick will be **erased**.

---

## Variant A — Rufus + persistent partition  (quickest to set up, RECOMMENDED)

1. Insert the USB stick, launch Rufus.
2. **Device** = your USB stick (make sure it's the right one!).
3. **Boot selection** → `SELECT` → point to the downloaded Ubuntu ISO.
4. A **"Persistent partition size"** slider will appear → set it to e.g. **8–16 GB**
   (this is the space for remembered changes; the rest goes to the system).
5. Partition scheme: **GPT**, Target system: **UEFI** (fine for this laptop).
6. `START`. Rufus will ask about the write mode:
   - choose **"Write in ISO Image mode"** — ⚠️ persistent storage works ONLY in this mode;
     in "DD mode" the persistence slider will not work.
7. Wait until it finishes, remove it, insert it into the target laptop, boot from USB.
8. In the GRUB menu choose **"Try or Install Ubuntu"** → **"Try Ubuntu"**.
   From now on, changes (SSH key, packages) **persist** across restarts.

> If persistence won't save on the newest Ubuntu (it happens with casper),
> switch to Variant B — it's the most reliable.

---

## Variant B — Full installation on a USB stick  (most reliable + fastest in use)

This isn't "live" — it's a normal Ubuntu installed ONTO a USB stick. It remembers everything
100%, runs faster (ext4 instead of squashfs), and survives updates.
You need 2 USB sticks: one with the installer (make it with Rufus as above, without persistence),
the other as the installation target (≥16 GB).

1. Boot from the installer USB stick → **"Try Ubuntu"** (or go straight to "Install").
2. Launch the installer, and when it asks about the disk — **point to the second USB stick**
   (check the size/name so you do NOT hit the laptop's disk!).
3. "Erase disk and install Ubuntu" on that USB stick. Finish the installation, restart,
   remove the installer, boot from the target USB stick.
4. You set up the `ubuntu` account once, run `prepare-live.sh` once — and you're set forever.

---

## Faster: start from RAM (`toram`) — optional

The laptop has enough RAM (verified ~15 GB), so you can load the whole system into memory:
the reader/USB is then free and the system is very responsive.

In the GRUB menu, at "Try or Install Ubuntu" press **`e`**, find the line starting with
`linux ...`, append a space and **`toram`** at its end, then **Ctrl+X** to boot.

> `toram` + persistence (Variant A): usually works, but if changes stop being
> saved — drop `toram`. In Variant B, `toram` is unnecessary.

---

## After booting (done ONCE with persistent storage)

1. Connect to the network (should be `192.168.x.x`).
2. Terminal (Ctrl+Alt+T):
   ```
   bash prepare-live.sh
   ```
   (copy `prepare-live.sh` to the USB stick, or paste its contents into the terminal)
3. Give me the IP address from the last line (user: `ubuntu`).

With persistent storage, the host SSH key also stays the same, so the
"REMOTE HOST IDENTIFICATION HAS CHANGED" error on subsequent logins goes away.

---

## Which option to choose

- **You have 5 minutes and one USB stick** → Variant A (Rufus + persistence).
- **You want peace of mind once and for all / A won't save** → Variant B (full installation).
- For working pace with the card, a **good SD card** is key regardless — it's still our
  only real blocker. A persistent USB stick just saves us from repeating the configuration.
