# Sending the board to another application

Pedalboard can play its output to a **second** audio device at the same time as
the one you monitor on. Point that second device at a virtual audio cable and
any other application -- Discord, OBS, a game, a conferencing tool -- can take
the board as its microphone while you still hear yourself on your interface.

This is the job people normally keep Voicemeeter running for. It needs no
driver from us and no code signing.

Audio Devices -> **SEND**.

## The one rule that is not obvious

**The send does not resample.** It opens the second device at whatever rate the
board is already running at, and refuses outright if that device cannot run at
that rate. Sending audio at the wrong pitch is worse than not sending it.

Everything below is a consequence of that rule.

## Windows

Install [VB-CABLE](https://vb-audio.com/Cable/) (free). After the reboot you
get two endpoints: `CABLE Input` (a playback device) and `CABLE Output` (a
recording device). Anything played to the first appears on the second.

| Set | To |
| --- | --- |
| Pedalboard: Driver | Windows Audio |
| Pedalboard: Format | 48 kHz |
| Pedalboard: SEND | CABLE Input |
| `CABLE Input` (Playback -> Advanced) | 2 channel, 48000 Hz |
| `CABLE Output` (Recording -> Advanced) | 2 channel, 48000 Hz |
| Your interface (Playback and Recording -> Advanced) | 48000 Hz |
| The other application's microphone | CABLE Output |

### Three things must agree, and one of them is invisible

1. **The board's rate and the send device's rate.** Pedalboard tells you when
   these differ, in the panel, in so many words.
2. **Both ends of the cable, including the channel count.** `CABLE Input` at
   stereo with `CABLE Output` at mono is a real and common mistake: Windows
   presents them as two unrelated devices, and nothing warns you. It breaks up
   the audio.
3. **The cable's own engine rate**, which no dialog shows. VB-CABLE runs an
   internal rate set at install, independent of the two endpoint formats. If
   the endpoints say 44100 and the engine says 48000, Windows resamples on both
   sides however carefully you set the rest.

   It lives in `HKLM\SOFTWARE\VB-Audio\Cable\VBAudioCableWDM_SR` and is
   normally changed through `VBCABLE_ControlPanel.exe` (run as administrator).
   **48000 is its default**, which is the simplest reason to run the whole
   chain at 48 kHz rather than 44.1.

**Bit depth does not need to match anywhere.** Windows converts it cheaply and
transparently. Only sample rate is worth being careful about. 24-bit on an
interface and 16-bit on a cable is fine.

### Windows Audio or ASIO?

The question is who else needs the interface, not which sounds better.

| | ASIO | Windows Audio |
| --- | --- | --- |
| Latency | 5-15 ms lower | higher |
| Interface access | effectively exclusive | shared |
| Game audio, voice chat, a browser playing through the same interface | no | yes |
| Buffer size | driver-global, so it follows into your DAW | per application |

**Use Windows Audio for an always-on send.** Under ASIO, Pedalboard holds the
interface and nothing else can play through it -- which defeats the point if
you are gaming or in a call.

**Use ASIO when Pedalboard is the only thing using the interface**: practising,
playing through amp sims, recording. There the lower latency is something you
feel. For speech it is irrelevant, and the other application's own buffering is
larger anyway.

## Not hearing yourself

Tick **Mute my output while sending**. The board still feeds the send; your own
output goes silent.

This is deliberately not the master mute. Master mute is applied inside the
graph, so it would mute the send as well -- you would go quiet for the other
application too. The monitor mute is applied after the send has taken its copy.

It only applies while the send is running, so turning the send off always gives
your monitoring back.

## When it breaks up

**Isolate first: take the other application out of the loop.** Windows Sound ->
Recording -> `CABLE Output` -> Properties -> **Listen** -> "Listen to this
device", played through your interface. That is the cable itself, with nothing
downstream.

- **Clean there** -- the audio is leaving Pedalboard intact and the fault is in
  whatever reads the cable. See below.
- **Breaking up there** -- check the three agreements above, then watch the
  SEND status line with the Audio Devices panel **open** (the counters only
  update while it is on screen). "Sending" with no numbers means the ring never
  ran dry; clock corrections are normal and inaudible; dropouts are not.

### Voice chat applications are the usual cause

Discord, Teams and Zoom apply noise suppression, automatic gain control, echo
cancellation and voice-activity detection tuned for a headset microphone in a
room. Fed a processed board, they treat effects tails as noise and chop at
them. The symptom is fluttering or gating rather than clicks.

In Discord: **Voice & Video** -> turn off **Noise Suppression**, **Echo
Cancellation**, **Automatic Gain Control**, and switch off **Automatically
determine input sensitivity**.

This was the cause of the last of the break-up in the setup this guide was
written from, after every rate in the chain already agreed.

### A failed driver instance

If `VBCABLE_ControlPanel.exe` reports that no cable is installed while the
endpoints plainly exist, look for a duplicate device node:

```powershell
Get-PnpDevice -Class MEDIA | Where-Object { $_.FriendlyName -match 'VB-Audio' }
```

A second `VB-Audio Virtual Cable` in `Error` / `CM_PROB_FAILED_START` is an
install that ran twice. Free VB-CABLE supports one cable, so the second
instance can never start. Remove it with
`pnputil /remove-device "<InstanceId>"`, or uninstall and reinstall the driver.

## macOS and Linux

The feature is not Windows-only -- the send opens any output device the system
offers -- but the virtual cable is.

- **macOS**: [BlackHole](https://github.com/ExistentialAudio/BlackHole) is the
  usual free choice and needs no kernel extension.
- **Linux**: no cable and no send needed. `install.sh` creates **Pedalboard
  OUT**, an input other applications can pick, and on the JACK driver the board
  feeds it directly: one PipeWire graph, one clock, no added latency (#163).
  Leave SEND off; on Linux it only plays the board a second time.

Neither has been through the hardware testing the Windows path above has.

## What the send is not

It is not a mixer. It carries the board's output, in stereo, to one device. It
does not sum other applications, route per channel, or provide a second
independent bus. If you need that, a mixer is the right tool and Voicemeeter is
a good one.
