# Geckon Display firmware

Firmware for Geckon, a lighting box for collectibles: an addressable LED strip, split into cells, that you control from the Geckon phone app over Bluetooth LE.

## Demo

<p align="center">
  <img src="docs/demo.gif" height="360" alt="Changing colours on the LED strip from the Geckon app">
  <img src="docs/hardware.jpg" height="360" alt="Pro Micro nRF52840 on a breadboard, wired to the lit WS2812B strip">
</p>

## Hardware

- Board: Pro Micro nRF52840 (built with the Nice!Nano board definition)
- LEDs: WS2812B SMD 5050 RGBIC strip, 144 LEDs, data on P0.06
- P0.13 switches the 3.3 V rail to the LEDs

## Board profiles

The LED layout is fixed at build time, one PlatformIO environment per enclosure:

| Profile | LEDs | Cells | Cells per row |
|---|---|---|---|
| `geckon_pro` (default) | 144 | 36 | 4 |
| `geckon_mini` | 64 | 16 | 8 |

`src/board_config.h` rejects a layout that does not add up at compile time.

## Build and flash

```
pio run -e geckon_pro              # build
pio run -e geckon_pro -t upload    # flash over USB (UF2 bootloader)
```

From firmware v5, units can also be updated over the air through the BLE DFU service.

## Bluetooth protocol

| | UUID |
|---|---|
| Service | `9e700001-98ab-4abb-8c58-e397652c7a4d` |
| RX, app to device (write) | `9e700002-98ab-4abb-8c58-e397652c7a4d` |
| TX, device to app (read, notify) | `9e700003-98ab-4abb-8c58-e397652c7a4d` |

Messages use the protobuf (proto3) wire format, encoded by hand in `src/geckon_proto.cpp`: SetColor, SetConfig, SetAnimation, SetBrightness, GetDeviceInfo and SetIdle. A cell index of `0xFFFF` targets every cell.

## Effects

Static, Breathing, Rainbow, Sweep, Fade-in, Comet, Twinkle, Fire and Aurora. Each can run in sync or offset by position (wave, mirror, scatter).

## License

MIT. See [LICENSE](LICENSE).
