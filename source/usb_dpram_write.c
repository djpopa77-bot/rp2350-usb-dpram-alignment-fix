// Extracted from usb.c (fixed RP2350 firmware build).
//
// USB DPRAM endpoint buffers are placed in 64-byte-aligned slots by
// usb_setup_endpoints()/usb_device_enable_endpoint(). Both helpers access
// USB DPRAM strictly with aligned 32-bit words, avoiding byte/halfword
// (strb/strh/ldrb/ldrh) accesses that can fault on RP2350.
//
// In usb_dpram_write(), a partial final word is padded with zero bytes up to
// the end of its 32-bit word. Because the destination buffer is 64-byte
// aligned and the last word index is floor((len - 1) / 4), this final store
// remains inside the same 4-byte word and therefore inside the 64-byte DPRAM
// buffer slot; it cannot touch an adjacent endpoint buffer.

static void usb_dpram_write(volatile void *dst, const uint8_t *src,
                            size_t len) {
  volatile uint32_t *d = (volatile uint32_t *)dst;
  for (size_t i = 0; i < len; i += 4) {
    uint32_t w = 0;
    for (size_t b = 0; b < 4 && (i + b) < len; ++b) {
      w |= ((uint32_t)src[i + b]) << (b * 8);
    }
    d[i >> 2] = w;
  }
}

// Read aligned 32-bit words from USB DPRAM and unpack only the requested
// bytes into the (SRAM/stack) destination buffer. This avoids calling memcpy()
// directly on USB DPRAM for setup packets and incoming OUT packets.

static void usb_dpram_read(uint8_t *dst, const volatile void *src,
                           size_t len) {
  uint8_t *d = dst;
  const volatile uint32_t *s = (const volatile uint32_t *)src;
  for (size_t i = 0; i < len; i += 4) {
    const uint32_t w = s[i >> 2];
    for (size_t b = 0; b < 4 && (i + b) < len; ++b) {
      d[i + b] = (uint8_t)((w >> (b * 8)) & 0xFFu);
    }
  }
}
