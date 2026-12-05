# Steamac VR on macOS with Pico 4 and full body tracking

A step-by-step guide for playing **VRChat in VR** on a Mac, wirelessly, with a **Pico 4** headset, **Pico Motion
Trackers** for full body tracking (FBT), and **hand tracking**.

You do not need to know anything about Linux, VMs or SteamVR: the app does all of that for you. Read the checklist
first, then follow the parts in order.

> **This is a development build.** It is signed "ad hoc" (not notarized by Apple), so macOS will ask you to confirm
> the first launch. It has no auto-update: to update, download a newer release and repeat Part 1.

Download: <https://github.com/onehe4d/steamac-vr/releases>

---

## What you need

- **Apple silicon Mac** (M1 or newer), macOS 15 or newer. 16 GB of RAM is the minimum, 24 GB or more is much better.
- **Pico 4 / Pico 4 Pro / Pico 4 Ultra** headset.
- **Pico Motion Trackers** for full body tracking. Two trackers cover the feet; the *Waist* version adds hips. More
  trackers (Pico 4 Ultra supports up to five) add chest, knees or elbows.
- A **5 GHz Wi-Fi** network with the Mac and the headset on it. A wired Mac is even better.
- A **Steam account** and **VRChat** (free) — the app installs Steam inside its own small Linux system.
- About **15 GB** free on the Mac for the system image, plus ~8 GB for VRChat inside it.

---

## Part 1 — Install the app on the Mac

1. Download the latest **.dmg** from the releases page and open it.
2. Drag **FX Steam Launcher** into the **Applications** folder, then open **Applications** and start it.
3. **First launch will be blocked by macOS** (the build is not notarized):
   - Right-click (or Control-click) the app → **Open** → **Open** again, **or**
   - *System Settings → Privacy & Security*, scroll down, click **Open Anyway**, **or**
   - In Terminal: `xattr -dr com.apple.quarantine "/Applications/FX Steam Launcher.app"`
4. Allow **Local Network** (the headset connects over Wi-Fi) and **Microphone** when macOS asks.
5. Open the app's settings:
   - **Settings → Advanced → Memory: 10 GB** (not *Automatic*). This was measurably smoother than 12 GB.
   - **Settings → Advanced → Graphics path: DXMT** (VR needs it).
6. Open **Settings → VR** and set:
   - **VR (experimental)**: on
   - **Let new headsets ask to pair**: on (needed for the first connection)
   - **Preset: Custom**
   - **Render resolution: 70 %**
   - **Upscaler: Bilinear** (MetalFX costs 12–15 ms of GPU per frame while VRChat runs)
   - **Sharpening: 0 %** (the headset sharpens instead, see Part 4)
   - **Codec: Automatic** (HEVC)
   - **Bitrate: 50 Mbit/s**
   - **Game audio in the headset**: on
7. Start the VM (the big button). The first boot takes a few minutes: it creates its system image.
8. Inside the VM: sign in to Steam, then install **VRChat** from the Steam store (it is free).

---

## Part 2 — Install WiVRn on the Pico

The Mac speaks the WiVRn protocol of **version 26.11 only** — the app on the headset must be exactly that version.

1. On the Pico, enable developer mode: *Settings → General → About*, tap the software version several times, or use
   the Pico Developer Center on a PC.
2. Download **WiVRn v26.11** (`WiVRn-release.apk`) from
   <https://github.com/WiVRn/WiVRn/releases/tag/v26.11>.
3. Install it on the headset with **SideQuest** (drag the APK into SideQuest's install box) or with
   `adb install WiVRn-release.apk`.
4. Do **not** update WiVRn afterwards. A different version will show *"server version not suitable"* and refuse to
   connect.

---

## Part 3 — Set up body tracking on the Pico

1. Pair the **Pico Motion Trackers** in the Pico settings (*Motion Tracking* / *Trackers*), and put them on: one on
   each foot, the *Waist* tracker on your hips if you have it.
2. Calibrate them as the Pico asks (stand still, then follow the on-screen steps).
3. Check that body tracking is available: open **WiVRn → Settings**. The **Body tracking** toggle is shown only when
   the headset reports body tracking. If it is missing, update Pico OS and make sure the trackers are paired and
   awake.

> On a Pico 4 or Pico 4 Pro the trackers mainly give the **feet**; the hips are estimated by the headset. A Pico 4
> Ultra with more trackers gives a fuller body. In every case VRChat receives ordinary SteamVR trackers with roles
> (waist, left foot, right foot, …) and does its own calibration.

---

## Part 4 — Connect the headset

1. Make sure the app is running with **VR** on (Part 1, step 6). The VR panel shows the server name and a PIN.
2. On the Pico, start **WiVRn**. Your Mac appears in the list (it is named after the Mac). Tap it.
3. The first time, the headset asks for a **6-digit PIN** — it is shown in the app's VR panel. Enter it. The headset
   is remembered; later connections do not ask again.
4. **Before playing**, change the WiVRn settings (disconnect first — WiVRn greys them out while streaming):
   - **Video → Hand tracking: on**
   - **Body tracking: on**
   - **Virtual body trackers**: tick the parts you want (Waist, Left foot, Right foot, and Chest / knees / elbows if
     your trackers cover them)
   - **Streaming → Foveated encoding: 30 %** (this is the stream size; lower percent = sharper picture)
   - **Bitrate: 50**
   - **Post-processing → Sharpening: Normal** (the headset sharpens the final picture, free for the Mac)
5. Reconnect.

---

## Part 5 — Play VRChat

1. In the VM: **Steam → VRChat → Play**. Choose **VR mode**.
2. Wait for VRChat to load into your home world; put the controllers down and try your hands — fingers should move.
   To check: *Main Menu → Settings → Controls → **Accurate** hands*. Fingertips should touch when you pinch.
3. **Full body tracking**: open the **Action Menu** and press **Calibrate FBT**. Little spheres show where VRChat
   sees your trackers; line them up with your body (the usual way: feet on the floor markers, waist at your hips) and
   pull both triggers to confirm. After that your avatar follows your legs and hips.
4. If VRChat does not offer *Calibrate FBT*, it does not see trackers: check Part 3 and the *Virtual body trackers*
   ticks in Part 4.

---

## Part 6 — Keep it smooth

- Keep the headset at **72 Hz**. 90 Hz does not fit the Mac's video encoder at this resolution.
- Do not raise the stream above **Foveated encoding 30 %** (≈70 % of the headset's resolution): the encoder is then
  at ~11.5 ms of its 13.9 ms budget.
- Keep **Render resolution 70 %** so the game draws exactly what is streamed.
- Close other apps on the Mac before playing, especially browsers. The Mac needs its memory for the VM.
- On fanless Macs the frame rate can drop after a few minutes (heat). A stand or a fan helps.

---

## If something does not work

| What you see | What to do |
|---|---|
| macOS refuses to open the app | Right-click → **Open**, or *System Settings → Privacy & Security → Open Anyway* |
| The Mac is not in WiVRn's list | Same Wi-Fi network? 5 GHz? Allow **Local Network** for the app; restart WiVRn on the headset |
| **"Server version not suitable"** | The WiVRn app is not **v26.11**. Install v26.11 from the link in Part 2 |
| The headset asks for a PIN every time | Turn on **Let new headsets ask to pair** in the app's VR panel |
| Black screen or the picture freezes | Wait 10–20 s (world loading); check the headset battery; look at the log `~/Library/Logs/es.fxgam.steamac/steamac-vrhost.log` |
| Hands do not track | WiVRn **Hand tracking** on; put the controllers down; on the headset allow hand tracking |
| No **Body tracking** toggle in WiVRn | Pico OS too old, or trackers not paired: pair and calibrate them, update Pico OS |
| FBT not detected by VRChat | **Body tracking** on, **Virtual body trackers** ticked, then **Calibrate FBT** in VRChat |
| Pixelated or stuttering picture | Lower **Bitrate** to 40, keep Foveated encoding at 30 %, close other Mac apps |
| Very low frame rate after a few minutes | Heat: cool the Mac, lower **Render resolution** to 60 % |

Logs: `~/Library/Logs/es.fxgam.steamac/steamac-vrhost.log` (the streaming host) and the app's own log window.
Questions and reports: <https://github.com/onehe4d/steamac-vr/issues>
