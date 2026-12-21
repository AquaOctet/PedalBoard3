# Our own "Pedalboard OUT" device on every platform

Status: Linux built (#163). Windows and macOS are notes for later.

People want the board as a microphone in Discord, Zoom, OBS or a browser call.
Today that takes a third-party virtual cable on Windows (VB-CABLE) and on macOS
(BlackHole), and the send (`engine/SendBus`) to reach it. That route has three
costs:

- **An install that isn't ours.** It is one more thing to download, with its
  own failure modes (see "A failed driver instance" in
  `docs/guides/send-to-another-app.md`).
- **A second clock.** The cable runs on its own clock, so the send has to carry
  a ring buffer and drift correction (`SendCorrection.h`).
- **A generic name.** The device is called "CABLE Output" or "BlackHole 2ch",
  not something a user recognises as the board.

The goal everywhere is one input called **Pedalboard OUT**, installed with the
app and fed by it.

## Linux: done

PipeWire can host a virtual source with no driver at all: a
`support.null-audio-sink` node with `media.class = Audio/Source/Virtual`.

- `installer/linux/90-pedalboard-out.conf` declares it. `install.sh` copies it
  to `~/.config/pipewire/pipewire.conf.d/` and creates the node at once with
  `pw-cli`, so nobody has to restart their audio. `--uninstall` removes both.
- On the JACK driver, which on PipeWire is the same graph, the engine connects
  the board's main pair to `Pedalboard OUT:input_FL/FR`. It does this on every
  device open and change (`AudioEngine::linkVirtualMic`,
  `platform/VirtualMic*`).
- **Clock and latency:** one graph and one clock, so no ring and no added
  latency.
- **Name:** the board's own JACK client is named "Pedalboard 3"
  (`JUCE_JACK_CLIENT_NAME`), so a patchbay reads properly.

Not done yet: the board on the ALSA driver doesn't feed Pedalboard OUT. Use
JACK; under PipeWire it is the same thing with less in the way.

## macOS: feasible, and the better first target

A virtual device on macOS is an **AudioServerPlugIn** (a Core Audio HAL
plug-in). It is a user-space bundle in `/Library/Audio/Plug-Ins/HAL/` that
`coreaudiod` loads. BlackHole is exactly this, and it needs no kernel extension.

What building our own takes:

- **The plug-in.** Either fork BlackHole or write one on Apple's HAL plug-in
  sample or the MIT-licensed libASPL.
  - BlackHole is GPL-3.0. That is compatible with our AGPL-3.0: each licence's
    section 13 allows combining the two. Being mindful of that is enough.
  - Expose a single two-channel device called "Pedalboard OUT", with an output
    side the app writes and an input side other apps read.
- **Install.** A `.pkg` (it needs admin to write `/Library`) that restarts
  `coreaudiod`. That briefly drops all audio, so do it at install time, never
  at launch.
- **Signing.** Developer ID signing and notarization, which the release
  pipeline already does for the app.
- **Feeding it.**
  - *Step one:* the board sends to it through the existing send, exactly as
    with BlackHole. That ships the branding and the install with no new audio
    code.
  - *Step two:* the plug-in reads a shared-memory ring that the app writes and
    takes its timestamps from the app's device. That makes it one clock: no
    drift correction and the lowest latency.

Rough size: step one is days, step two is weeks, mostly testing sleep and wake,
device changes and sample-rate changes.

## Windows: possible, but it costs money and risk

Windows has no user-mode way to create an audio endpoint. A device that apps can
pick as a microphone is a **kernel-mode audio driver**. VB-CABLE is one.

What building our own takes:

- **The driver.** Two starting points:
  - Microsoft's **SysVAD** sample (MS-PL): a PortCls virtual audio device.
  - The newer **ACX** (Audio Class Extensions) framework on KMDF, which is
    Windows 11 only.

  Either way it is a virtual capture endpoint, "Pedalboard OUT", plus a private
  path for the app to write into it, such as a shared section the driver
  exposes.
- **Signing**, which is the real cost:
  - Since Windows 10 1607, Windows loads a kernel driver only once Microsoft
    has signed it through the Hardware Dev Center.
  - Attestation signing is enough for Windows 10 and 11 client machines.
  - It needs an **EV code-signing certificate**, a paid yearly certificate
    issued to a registered organisation, plus a Partner Center account.
  - Test signing only works on a machine put into test mode, so it is for
    development, never for users.
- **Risk.** A bug is a blue screen, not a crash report. Every Windows feature
  update is a compatibility test, and the driver needs its own install,
  upgrade and uninstall flow.
- **The cheaper alternative.** VB-Audio licenses branded cable drivers to other
  vendors. That would give users "Pedalboard OUT" without us owning a kernel
  driver. Ask them what it costs before building.

Rough size: weeks for a SysVAD-based capture device, plus the EV certificate and
signing set-up, plus a test matrix of Windows versions. Not for 1.0. Keep
VB-CABLE and the send through 1.0, and decide after it between licensing and
building.

## Order

1. Linux: done (#163).
2. macOS step one (bundled, branded loopback fed by the send) after the v1.0.0
   release, once BlackHole testing confirms the send path.
3. Windows: price VB-Audio's licensing against an EV certificate and an ACX
   driver, then decide.
4. macOS step two (one clock) if latency or drift shows up in use.
