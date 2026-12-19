# RP2350 USB DPRAM Alignment Issue: A HardFault Caused by a 3-Byte Isochronous Feedback Transfer

## Introduction

While porting a USB Audio Class 2 asynchronous playback device from RP2040 to
the Raspberry Pi Pico 2 (RP2350, `rp2350-arm-s`), the firmware hit a HardFault
immediately when USB Feedback IN traffic started. The device is a custom
UAC2 output with a 3-byte asynchronous feedback endpoint (EP `0x81`) and a
16-bit stereo isochronous OUT endpoint (EP `0x01`), built with Pico SDK
2.3.1 and the ARM toolchain 14.2.

This article describes the verified crash evidence, the fix that worked, and
clearly separates what was directly observed from hypotheses about the
underlying silicon behavior.

## Verified facts from this project

- **Crash site:** stacked PC `0x10005D3C`, inside newlib `memcpy()`.
- **Faulting instruction:** `strh r3, [r0, #0]`.
- **Destination:** `0x50100180`, an endpoint buffer in USB DPRAM.
- **Transfer length:** 3 bytes (UAC2 Feedback IN, EP `0x81`).
- **Failure mode:** BusFault escalated to HardFault.
- **Original crashing ELF:** overwritten by later working builds; the evidence
  is preserved from the original crash diagnostic capture under
  `evidence/original_crash/`.

The original transmit path copied an IN packet directly into the endpoint
buffer:

```c
memcpy((void*)ep->buf, buf, len);
```

For the 3-byte feedback transfer, newlib's runtime-length `memcpy()` used a
16-bit store for the remaining bytes. On this RP2350 target, that halfword
store into USB DPRAM faulted.

## Fix: aligned 32-bit DPRAM access

The working fix replaces direct `memcpy()` on USB DPRAM with two helpers:

- `usb_dpram_write()` stages bytes into a 32-bit word without reading past
  `len`, then writes an aligned `uint32_t` to DPRAM.
- `usb_dpram_read()` reads aligned 32-bit words from DPRAM and unpacks only
  the requested bytes into a normal aligned buffer.

Because endpoint buffers are 64-byte aligned and the last partial word index is
`floor((len - 1) / 4)`, the zero-padded final 32-bit write remains within the
same 4-byte word and therefore inside the endpoint's 64-byte DPRAM buffer slot.
Adjacent endpoint buffers are never touched.

After this change, the project test results were:

- Immediate enumeration in USB Tree Viewer and Windows Sound.
- Active 3-byte Feedback IN on EP `0x81`.
- Working isochronous OUT EP `0x01` and USB String Descriptors.
- Full playback: USB OUT -> ring buffer -> Core 1 ASRC -> I2S DMA -> I2S
  output, tested up to 192 kHz.
- Normal LED behavior: blinking when idle/buffering, solid ON while playing.

Additional RP2350 bring-up fixes retained in the firmware include clearing
`USB_MAIN_CTRL_PHY_ISO_BITS`, deferred `usb_device_connect()`, EP0 transfer
state tracking, event queue length 128, feedback packet size 4, CP10/CP11 FPU
enable via `CPACR`, GPIO 23 PWM DC-DC configuration, and `__dmb()` barriers in
the two-core ring buffer.

## What is hypothesis rather than verified fact

- **Silicon-level mechanism:** the exact RP2350 USB DPRAM bus rule that rejects
  the halfword store is inferred from the observed HardFault and from the fix
  working. The working model is that USB DPRAM requires aligned 32-bit
  accesses in this path, but this archive does not claim a complete errata
  characterization.
- **Scope:** the test matrix covered this firmware's UAC2 endpoints and this
  toolchain/newlib version. Other transfer lengths, other compilers, or other
  COPY routines may exercise different store widths and are not covered by the
  direct measurements here.
- **Other peripherals:** only USB DPRAM traffic was changed. I2S/DMA/Core 1
  audio was verified separately on the fixed firmware.

## Practical recommendation

On RP2350, treat USB DPRAM as a strictly 32-bit-accessed region in application
code. Do not pass USB DPRAM pointers to general-purpose functions such as
`memcpy()`, `memset()`, or structure copies where the compiler/library may
choose 8-bit or 16-bit accesses. Use explicit aligned 32-bit load/store
helpers and keep partial-word padding inside the endpoint's aligned DPRAM slot.

## Archive contents

- `evidence/original_crash/` — preserved crash evidence and disassembly fragment.
- `evidence/fixed/` — fixed ELF, linker map, disassembly, and `SHA256SUMS`.
- `source/` — extracted fixed helpers and the pre-fix transfer snippet.
- `results/test_results.txt` — verified project test results.
