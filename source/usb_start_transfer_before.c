// Before fix: usb_start_transfer() in usb.c (reconstructed excerpt).
//
// The original code copied an IN packet directly into the endpoint buffer in
// USB DPRAM using newlib memcpy(). That was correct on RP2040 for many cases,
// but on RP2350 a 3-byte transfer (UAC2 Feedback IN, EP 0x81) made newlib's
// memcpy() emit a 16-bit store path:
//
//     STACKED_PC = 0x10005D3C
//     strh r3, [r0, #0]
//     r0 = 0x50100180 (USB DPRAM endpoint buffer)
//     len = 3 bytes
//
// The halfword store to USB DPRAM triggered a BusFault which escalated to
// HardFault. Replacing this with usb_dpram_write() stages bytes into 32-bit
// words and performs only aligned 32-bit stores to DPRAM.

static void usb_start_transfer_before(struct endpoint_config *ep, bool in,
                                      const uint8_t *buf, size_t len) {
  uint32_t val = len | USB_BUF_CTRL_AVAIL;

  // TX (IN) path
  if (in) {
    memcpy((void*)ep->buf, buf, len);  // len == 3 -> strh to DPRAM on RP2350
    val |= USB_BUF_CTRL_FULL;
    val |= USB_BUF_CTRL_LAST;
  }

  // ... PID selection and buffer-control writes omitted ...
}
