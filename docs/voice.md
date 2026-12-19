# Voice and the recording devices

The Store build (`BlackOps3_MSStore`) still has the PC voice layer's winmm mixer code, and it still runs: the game
changes the Windows recording devices on every start. Addresses are the Store build's; names are
black-ops-2-decomp's (its server PDB), as modern-warfare-3-decomp uses them (records/names.tsv has the evidence).

## What the original does

- **At start-up:** the startup function (142215250, which prints the build line and registers the client's dvars)
  calls `Voice_Init` (141EE8070).
- **Dvars:** `Voice_Init` registers `winvoice_mic_mute` (hash 0xB44DF883, off) and `winvoice_mic_reclevel`
  (0x63D3B49C, 0 to 65535, default 65535).
- **Saving and setting the devices:** `Voice_Init` calls `Mixer_InitWaveInLineInfo` (141EEA680). For each winmm
  mixer with a wave-in destination line, it saves the mixer, the line, the line's volume and its mute state in
  `s_waveInLineInfo` (1548F7460, eight entries of 20 bytes). Every saved line's volume is then set to
  `winvoice_mic_reclevel`, which is 100% by default (`Mixer_SetRecordLevel`, 141EEAA00). Its mute is set to
  `winvoice_mic_mute` (`Mixer_SetMuteState`, 141EEAB60).
- **Every frame** (141EE9F50, called from 141F45730): the level is set again whenever `winvoice_mic_reclevel`
  changes. The settings menu's microphone level slider (14171DF60, option 0x35) writes that dvar, so moving it
  moves the Windows microphone level.
- **At shutdown and on a voice restart** (`Voice_Shutdown` 141EE8580, from 142219A10 and 1413F3360): the saved
  volume and mute are put back, then the table is cleared. Nothing restores them after a crash or a forced exit.
- **Past the table:** nothing stops `Mixer_InitWaveInLineInfo` after eight lines, so a ninth line is written past
  the table (B0100).

Every one of these loops walks only the lines `Mixer_InitWaveInLineInfo` saved.

## The enhanced build (P0057)

`Mixer_InitWaveInLineInfo` saves no line (enhanced/win32/win_voice.cpp), so none of the loops changes a device and
the table can't overflow. This is the same fix as black-ops-2-decomp's P0001 and modern-warfare-3-decomp's P0021.

Tests:

- The faithful function is verified first: `tests/differential/test_win_voice.py` runs it on model mixers, with
  every winmm call logged and compared (64 cases).
- `tests/enhanced/test_voice.py` checks that the enhanced one makes no winmm call and leaves the table empty.

## What is sent: GameChat2's data frames

The Store build's voice is GameChat2's: GameChat2.dll captures from the device, encodes and decodes on its own, and
the exe only moves its packets.

- **Taking the frames:** once a frame, `sub_141EE98E0` takes GameChat2's data frames
  (`ChatManagerStartProcessingDataFrames`), under critical section 0x6E. It returns at once while
  `s_voiceChatInitialized` (1548A63CF) is false.
- **Guaranteed frames** (GameChat2's control traffic) are queued for each target endpoint in `s_voiceEndpoints`
  (14B605290, 18 queues), and `sub_141EE9650` sends them reliably.
- **Best-effort frames** are the audio. They go into one queue for everyone (`s_voiceSendQueue`, 14A860848), but only
  while local client 0 holds +talk (`playersKb[0][48]`) or `winvoice_open_mic` (hash 0x75DE62DC) is set. The client's
  voice send (`sub_141FF5C30`) drains that queue through `sub_141EE91E0`, which also marks the player as talking.
- **Mute in the original:** `winvoice_mic_mute` plays no part here. Its only effect was muting the Windows device.

## The enhanced build's mute (P0058)

With P0057 leaving the devices alone, mute had to move into the game (B0101). The enhanced `sub_141EE98E0` queues no
audio packet while `winvoice_mic_mute` is set, whether +talk is held or the mic is open. Guaranteed packets are
queued as before.

Muting at the queue, rather than at the send as modern-warfare-3-decomp's P0021 does, means nothing piles up while
muted. Unmuting sends only new speech, and the drain doesn't mark a muted player as talking.

Tests:

- The faithful function is verified first. `tests/differential/test_win_voice.py` runs it on model GameChat2
  frames, with the queues in every state (new, grown, preset maps) and the thread-safe static's first use (50 cases).
- `tests/enhanced/test_voice.py` checks three things:
  - unmuted, the enhanced function is the original;
  - muted, it queues exactly what the original queues when nobody is talking;
  - reliable packets still go out while muted.

Still open (B0102): the menu's microphone level (`winvoice_mic_reclevel`) does nothing now. It should scale what is
captured, but GameChat2's flat API, as the exe imports it, has no capture gain. So it belongs in whatever captures
audio for the enhanced build.

Voice itself is offline in the enhanced build: its GameChat2 stand-in captures nothing and sends no frames
(docs/enhanced-build.md). The mute takes effect as soon as there is voice to send.
