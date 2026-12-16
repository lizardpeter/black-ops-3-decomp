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

Still open (B0101): `winvoice_mic_mute` and the menu's microphone level now do nothing. They belong on the game's
own capture: mute what is sent, as modern-warfare-3-decomp's P0021 does, and scale the captured samples. That needs
the capture and send path, which isn't identified yet.

Voice itself is offline in the enhanced build: its GameChat2 stand-in has no voice (docs/enhanced-build.md).
