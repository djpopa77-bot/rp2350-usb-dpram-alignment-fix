# RP2350 USB DPRAM Alignment Issue: A HardFault Caused by a 3-Byte Isochronous Feedback Transfer

This repository archive documents a HardFault found while bringing up a custom
USB Audio Class 2 asynchronous playback device on the Raspberry Pi Pico 2
(RP2350, `rp2350-arm-s`) with Pico SDK 2.3.1. The crash was triggered by a
3-byte USB Feedback IN transfer, and was resolved by replacing direct
`memcpy()` calls on USB DPRAM with explicit aligned 32-bit word accesses.

## Status

- **Verified in this project:** the original crash was a BusFault escalated to
  HardFault with stacked PC `0x10005D3C`, faulting instruction
  `strh r3, [r0, #0]` inside newlib `memcpy()`, destination USB DPRAM
  `0x50100180`, and transfer length 3 bytes (Feedback IN EP `0x81`).
- **Verified in this project:** replacing the direct DPRAM copy with the
  aligned 32-bit helpers `usb_dpram_write()` / `usb_dpram_read()` eliminated
  the crash. Enumeration in USB Tree Viewer and Windows Sound is immediate,
  Feedback IN is active, audio OUT EP `0x01` and string descriptors work, and
  full USB -> ASRC (Core 1) -> I2S DMA playback works up to 192 kHz.
- **Hypothesis / not fully characterized at silicon level:** the exact RP2350
  USB DPRAM bus rule that rejects the halfword store. The observed behavior is
  consistent with USB DPRAM requiring aligned 32-bit accesses, but no
  independent silicon errata analysis is claimed here.

## Root cause summary

The UAC2 Feedback IN endpoint sends a 3-byte, 10.14 fixed-point feedback value.
The original transmit path used:

```c
memcpy((void*)ep->buf, buf, len);   // len == 3
```

Because `len` is only known at run time, the toolchain selected newlib's
general `memcpy()`. For the odd tail, newlib emitted a 16-bit store
(`strh r3, [r0, #0]`) with `r0` pointing at USB DPRAM (`0x50100180`). That
BusFault escalated to HardFault.

## Fix

Transmit data is now assembled into 32-bit words in software without reading
past `len`, then written to DPRAM with aligned 32-bit stores. Reads from DPRAM
likewise use aligned 32-bit loads and unpack bytes into an aligned local
buffer. A partial final word write stays within its 4-byte word and therefore
within the 64-byte-aligned DPRAM buffer slot, without touching adjacent
endpoint buffers.

See:

- `source/usb_dpram_write.c` — exact fixed helpers extracted from `usb.c`.
- `source/usb_start_transfer_before.c` — failure context before the fix.
- `evidence/original_crash/hardfault_evidence.txt` and
  `disassembly_fragment.txt` — preserved crash diagnostic capture.
- `evidence/fixed/` — fixed ELF, map, disassembly, and `SHA256SUMS`.
- `results/test_results.txt` — project test results.

## Provenance note

The original crashing ELF was overwritten by later working builds. The crash
evidence in `evidence/original_crash/` is preserved from the original crash
diagnostic capture and is not regenerated from the fixed binary.

## Other verified RP2350 bring-up fixes retained

- Clearing `USB_MAIN_CTRL_PHY_ISO_BITS` before USB PHY setup.
- Deferring `usb_device_connect()` until interfaces and callbacks are registered.
- EP0 state tracking (`ep0_status_in_pending`, `ep0_generation`).
- Event queue length 128 (`USB_QUEUE_LENGTH`).
- `AUDIO_FEEDBACK_PACKET_SIZE == 4` for Windows `usbaudio2.sys`.
- CP10/CP11 FPU enable via CPACR (`0xE000ED88`).
- GPIO 23 PWM mode configuration for the RT6150 DC-DC regulator.
- `__dmb()` barriers in the lock-free ring buffer shared by Core 0 and Core 1.
## Acknowledgments & Collaborative Problem Solving

This investigation was a collaborative engineering effort involving the project author and three AI assistants: **OpenAI's ChatGPT**, **Google's Gemini**, and **DeepSeek**.

- **Project author:** Led the practical hardware testing, firmware experiments, verification, and final implementation.
- **ChatGPT (OpenAI):** Played a key role in systematic debugging, logical analysis, tracing the HardFault, and identifying the underlying USB DPRAM alignment issue.
- **Google Gemini:** Contributed rapid technical research, cross-checking, diagnostic tooling, and alternative perspectives during the investigation.
- **DeepSeek:** Executed the rapid code modifications, firmware builds, disassembly checks, and repository structuring directly inside the IDE.

The root cause and proposed fix were validated through practical project testing.
