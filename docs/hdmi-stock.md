# HDMI out — stock behaviour and mainline plan

Read 2026-12-07 from the stock source tree `~/Build/ref/cosmo-linux-kernel-4.4`
(Planet 4.4). The vendor SiI9022 driver itself (`sii902xA`, see
`stock-reference.md`) is **not** in the released tree; only its DT, the
GPIO tables and the right-port Type-C code are.

## Signal path

```
OVL_2L1 -> RDMA1 -> DPI0 --12-bit DDR RGB--> SiI9022 (i2c3 @0x39, EDID @0x50)
        --TMDS--> high-speed switch (GPIO177 enable, GPIO176 select)
        --> right USB-C port --> Planet USB-C "HDMI" adapter
```

The output is HDMI TMDS on the right USB-C port, not DisplayPort alt mode.
A standard USB-C to HDMI (DP alt mode) adapter cannot work with this
hardware. That is why the Planet adapter is "non-standard".

## Pins (stock DT receipts)

| GPIO | Stock name | Role | Receipt |
|---|---|---|---|
| 13-24 | `DBPI_D0`-`D11` | DPI data, 12 bits, dual edge (24 bpp) | `sil9024a.dtsi` `sil9022_dpi_func1` |
| 25 / 26 | `DBPI_HSYNC` / `VSYNC` | DPI sync | same |
| 27 / 28 | `DBPI_DE` / `DBPI_CK` | DPI data enable / pixel clock | same |
| 159 | `sil9022_rst` | SiI9022 reset (active low) | `sil9024a.dtsi` |
| 78 | `sil9022_eint` | SiI9022 interrupt (input, no bias, as int) | `sil9024a.dtsi` |
| 160 | `sil9022_1v2_en` / `sil9022_hdmi_pwren` | SiI9022 1.2 V enable | `sil9024a.dtsi`, `aeon_gpio.dtsi:627` |
| 170/171/172/173 | `I2S3_BCK/LRCK/DO/MCK` | HDMI audio into the SiI9022 | `sil9024a.dtsi` `sil9022_i2s_func1` |
| 165 / 169 / 174 | `CMMCLK2` / `CMMCLK3` / `I2S0_DI` | in the same stock audio pin group | same |
| 54 | `sil9022_hdmi_det_stat` / `hdmi_det-gpio` | HDMI adapter detect (input, pull-down) | `mt6771.dts:2033`, `aeon_gpio.dtsi:641` |
| 178 | `sil9022_hdmi_hplg` | right-port 5 V (shared with keyboard backlight) | `aeon_gpio.dtsi:648` |
| 177 | `fusb301a_sw_en` | TMDS/USB switch enable, **low = HDMI** | `aeon_gpio.dtsi:592`, `usb_typec.c:175,338` |
| 176 | `fusb301a_sw_sel` | switch select, **high = HDMI** | `aeon_gpio.dtsi:606`, `usb_typec.c:176,339` |
| 166 | FUSB301A ID / IRQ | right-port attach (low = attached) | `mt6771.dts` `fusb301a-pin` |

The DPI pin set matches mainline `mt8183-pumpkin.dts` `dpi_func_pins`
(GPIO13-28) exactly.

## Stock plug sequence (`usb_typec.c` `fusb300_eint_work`, lines 305-380)

1. GPIO166 goes low (right attach). Read FUSB301A status, CC bits `& 0x30`.
2. If the CC state is attached on CC1 (0x10) or CC2 (0x20):
   GPIO178 high (5 V out to the adapter), wait 100 ms.
3. GPIO54 high means an HDMI adapter. Set GPIO177 low and GPIO176 high (switch
   to HDMI), mute both external speaker amplifiers, and report `usb_hdmi`
   switch state 1. GPIO176 goes high for both CC orientations.
4. If GPIO54 is low, it is a USB OTG device (right-port host path).
5. Detach (or CC error): `fusb300_gpio_init()` sets GPIO177 high, GPIO176
   low, and GPIO178 low unless the keyboard light is on. The speaker
   amplifiers are restored.

Reading of the above: the adapter is powered from the right-port 5 V, and
something in it drives GPIO54 high once powered (probably a loop-back through
a USB-C pin). This is an inference that still needs a measurement.

## Mainline coverage (v6.18.58)

- `mt8183.dtsi` already has the ext path OVL_2L1 -> RDMA1 -> DPI0 wired
  (`dpi0` disabled, `dpi_out` endpoint empty), and
  `mt8183_mtk_ddp_ext[]` in `mtk_drm_drv.c` drives it.
- `mtk_dpi.c` MT8183 outputs only `RGB888_2X12_LE/BE` (dual edge), as the
  stock 12-pin wiring needs.
- `bridge/sii902x.c` accepts bus-width 16/18/24 only and always programs
  TPI reg 0x08 with `BUS_24BIT`. **Gap:** it needs a 12-bit dual-edge input
  (`bus-width = <12>` -> `RGB888_2X12_LE`, clear `BUS_24BIT`, edge select)
  plus the matching binding enum. This is a small, upstreamable patch.
- GPIO178 is already owned by `cosmo-fusb301a` as the `right-vbus`
  regulator. GPIO54 is read by `leds-cosmo-kbd`. GPIO159, 78, 160, 176 and
  177 are unclaimed.

## DDC through the STM32 data switch (measured 2026-12-07, h1b)

The monitor's DDC (EDID) is routed through the right-port data switch that
the cover-display STM32 controls, not only the SoC GPIOs above. STM32
command `SYNC_RIGHT_USB_OTG_STATUS` (144, u16 type) sent through
`cosmo-codi`'s `raw` control, adapter attached, EDID read on the SiI9022
DDC mux (i2c-12 @0x50):

| type | EDID |
|---|---|
| 0 | reads (`00 ff ff ff ff ff ff 00 ...`) |
| 2 | NACK |
| 1 | NACK (the USB state `cosmo-codi` normally leaves) |

TMDS reaches the monitor in every state (SiI9022 RxSense set). With type 0
and a replug: EDID 256 bytes, picture at 1440x900@60. Likely wiring (not
measured): TMDS on the four USB-C high-speed pairs, DDC on the D+/D- pair
through the STM32 switch, adapter detect (GPIO54) once the adapter is
powered from the right-port 5 V.

Video limit: mainline `mt8183_conf.max_clock_khz = 100000` filters out
1920x1080@60 (148.5 MHz). H2 raises it to 150000 (Cosmo delta, as
mt8186/mt8192); 1920x1080@60 at 141.11 MHz is clean once the DPI pins
use stock drive strength (16 mA; at the 2 mA default it showed colour
stripes).

Plug-and-play (H2): cosmo-fusb301a notifies sysfs `hdmi`; cosmo-codi
(gemini-debian) then sends STM32 type 0 and writes `replug`, so the
monitor raises hotplug again with DDC in place.

## Template for a third-party adapter (what the software expects)

- CC: presents as a sink (Rd) on the right port, so the FUSB301A reports a
  sink attach.
- Powered from the right-port 5 V; GPIO54 must read high within 100 ms of
  5 V (the Planet adapter does this; the pin it uses is not yet measured).
- TMDS on the high-speed pairs through the GPIO176/177 switch, DDC through
  the STM32 switch in type 0, HPD to the SiI9022.
The pin-level map (which USB-C contact carries which HDMI signal) still
needs a continuity test of the Planet adapter.

## Open (needs the adapter)

- Which USB-C pins carry TMDS D0/D1/D2/CLK, DDC, HPD and the GPIO54 detect?
  Continuity-test the adapter: USB-C plug pins (breakout) to HDMI receptacle
  pins.
- What termination the adapter presents on CC (FUSB301A type register when
  plugged).
- Whether GPIO176 really selects orientation or something else (stock sets
  it high for both CC1 and CC2).
