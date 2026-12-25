# Sound output

How the mixer's sound reaches the speakers, and what the enhanced build does to make that quicker (P0108). Addresses are the
Store build's; the original's file name for this code isn't known (`src/sound/snd_wasapi.cpp` here).

## The original

- The mixer has a thread of its own (`14265A120`, priority 15). Each turn (`142659AD0`) takes the game's commands (sounds
  started and stopped), mixes a block of 256 frames at 48 kHz (5.3 ms, 8 channels) and writes it (`1423453A0`, which also
  resamples and folds down to the device's rate and channels).
- `1423450B0` opens the default device: WASAPI, shared mode, event-driven, a 25 ms buffer, in the device's own mixing format
  (16-bit or float, 44.1 to 192 kHz). It starts full of silence.
- `142345BE0` says whether to mix another block: whenever one fits. The thread goes on until none does, then waits for the
  device's event (10 ms at most).

So the buffer is kept full, and each new sound waits behind 20 to 25 ms of others (B0160). On top of that come Windows' own
mixing period, the driver, and one more block for the parts of the mix that run on other threads (`142659AD0` uses their
last result).

## Less waiting (P0108)

`enhanced/sound/snd_wasapi.cpp` replaces those two functions.

**A shorter period.** On Windows 10 and later the device is asked through `IAudioClient3` for the shortest period its driver
has, but not less than half a block (128 frames, 2.7 ms), below which nothing is gained. Windows' own HD Audio driver goes
that low; others may have only the usual 10 ms. Every program on the device gets the shorter period while the game runs. If
another program has already fixed one, that one is used. A period whose buffer couldn't hold two blocks besides is passed
over for one twice as long. When nothing shorter works, the device is opened as the original does.

**Only what is needed waits.** A block, a period, and a margin of half a block:

| Period | Kept waiting, at most | The original |
| --- | --- | --- |
| 128 frames | 512 (10.7 ms) | 1,200 (25 ms) |
| 480 frames | 864 (18 ms) | 1,200 (25 ms) |

**When that is too little.** If the device has run dry, the margin grows by half a block, up to the whole buffer. If the
buffer of a short period isn't enough either, the device is opened again with a period twice as long, up to the usual one. If
the mixer was held up for longer than the buffer lasts, the original would have broken off too, so that doesn't count.

**The thread** joins Windows' "Pro Audio" class, so that other programs' work doesn't delay it.

`snd_lowLatency 0` in the console fills the whole buffer again, at once; the period stays until the device is next opened.

Exclusive mode would save a little more, but silences every other program on the device, so it isn't used.

## Quitting (P0109)

On the way out `14234AF20` runs what is queued and a last command (0x2F) that clears the mixer's flag (`14C767694`). The
original then gives the thread 50 ms and goes on whether it has ended or not, and never stops the one that reads and decodes
streamed sounds (`14265A350`). Without a sound device the mixer didn't stop at all: `142345BE0` paced it by the clock and always
asked for more, so its inner loop never ended. It hands work to the worker threads every fourth block, and work done while the C
runtime destroyed the queue's lock crashed (B0159).

Now `142345BE0` asks for nothing more once the flag is cleared, and `enhanced/sound/snd_quit.cpp` waits for both threads, and for
the work the mixer handed out last, before the quit goes on. Two seconds each at most, so that a stuck driver can't keep the game
from closing.

## What was tested

- The rebuilt originals against the exe: every kind of format, every step failing (tests/differential/test_snd_wasapi.py).
- The new ones on a WASAPI played by the test: drivers of every kind, every step failing with nothing left open, and a device
  that takes its periods while the mixer is on time, late, or held up (tests/enhanced/test_snd_wasapi.py).
- In the game, on Wine's WASAPI with a silent PulseAudio card, at the main menu. Sound
  waiting, by the sound server's own figures, 50 readings each:

  | | Least | Mean | Most |
  | --- | --- | --- | --- |
  | The original's way | 10.2 ms | 18.6 ms | 25.2 ms |
  | P0108 (a period of 256 frames; Wine's buffers are three periods) | 5.5 ms | 9.7 ms | 13.5 ms |

  The music was recorded from the card for a minute and more in both ways: no gaps in the new one, though the two processors
  here also draw the picture.

Not yet: a real sound card, or Windows.
