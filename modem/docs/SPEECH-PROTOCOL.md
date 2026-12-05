# MT6771 (Cosmo) circuit-switched speech: what the Android HAL tells the modem

Scope: Planet Cosmo Communicator, Android 9, MD1 generation 6293, firmware
MOLY.LR12A.R3.MP.V145.3. Goal: reproduce from Linux what
`audio.primary.mt6771.so` does so that call audio flows over the AFE PCM
interface. Written 2026-12-01 from static analysis only (nothing executed,
nothing tested on the device).

Confidence tags used below:
- **[bin]** read directly from the Cosmo vendor binaries (strings, disassembly with
  `/usr/bin/objdump`, vtables resolved through the APS2 packed relocations).
- **[k44]** vendor kernel 4.4 source in `src-kernel-4.4/`.
- **[md]** modem source of an older build on the same branch,
  MOLY.LR12A.R3.MP.V110.6 (ours is V145.3), from
  https://github.com/junkyard-2327/TK_MD_BASIC_MOLY.LR12A.R3.MP.V110.6 (branch `master`),
  path `mcu/common/driver/audio/src/v1/`. Close but not identical to our firmware.
- **[hdr]** MediaTek's open HAL headers,
  https://github.com/PotatoDevices/vendor_mediatek_opensource/tree/dumaloo-release/hardware/audio/common/include
  (`SpeechMessageID.h`, `SpeechType.h`, `SpeechCCCIType.h`, `SpeechDriverNormal.h`).
- **[prior]** working Linux reimplementations on newer MediaTek chips (not gen93):
  `q25_speech.c` (https://github.com/patrickjquinn/Marathon-Shell/blob/main/packaging/packages/q25-modem/userspace/speech/q25_speech.c)
  and `ccci_audd.c` + `docs/modem-full-bringup.md` for MT6789
  (https://github.com/sysretq0/advan-x1-mainline).
- **GUESS**: not established; marked inline.

Abbreviations for binaries: HAL = `android/aven/lib64/hw/audio.primary.mt6771.so`,
UTIL = `android/aven/lib64/libccci_util.so`, RIL = `android/aven/lib64/libmtk-ril.so`.

---

## 1. Transport

### 1.1 Character device and CCCI channels

| Item | Value | Source |
|---|---|---|
| Node opened by the HAL | `/dev/ccci_aud`, `O_RDWR` | [bin] `SpeechMessengerNormal::openCcciDriver` (0x9e638): reads `/sys/kernel/ccci/version`, picks from a table where ECCCI versions 3, 5, 6 give `/dev/ccci_aud` (1, 2 give the legacy `/dev/ccci_pcm_rx`), then `open(name, 2)` |
| Vendor port | `{CCCI_PCM_TX, CCCI_PCM_RX, txq 0, rxq 0, ack 0xFF/0xFF, MD1_NORMAL_HIF, PORT_F_USER_HEADER \| PORT_F_WITH_CHAR_NODE, char_port_ops, minor 1, "ccci_aud"}` | [k44] `eccci/port/port_cfg.c:99-100` |
| TX channel (AP to MD) | 5 (`CCCI_PCM_TX`) | [k44] `eccci/inc/ccci_core.h:209`; [bin] HAL writes 5 into the header itself (`speechMessageToCcciMessage` 0x9fa44, 0x9fa94) |
| RX channel (MD to AP) | 4 (`CCCI_PCM_RX`) | [k44] `ccci_core.h:208` |
| HIF / ring queue | CCIF (`MD1_NORMAL_HIF = CCIF_HIF_ID` for 6293), ring queue 0 in both directions (the same queue as control/system msgs, `MD1_Q_CTRL` in our driver) | [k44] `port_cfg.c:34-48, 99` |
| Queue-0 ring sizes | rx 80 KiB, tx 128 KiB (non-legacy branch) | [k44] `eccci/hif/ccci_hif_ccif.c:126-131` |
| RX while port closed | vendor keeps (queues) ch 4 packets even if nobody has the node open | [k44] `port/port_char.c:167-171` (`CCCI_PCM_RX` exempt from the drop) |

### 1.2 Framing (16-byte CCCI header supplied by userspace)

`struct ccci_header { u32 data[0]; u32 data[1]; u16 channel; u16 seq:15, assert:1; u32 reserved; }`
([k44] `include/mt-plat/mtk_ccci_common.h:77-83`).

Kernel rule for `PORT_F_USER_HEADER` writes ([k44] `port/port_proxy.c:219-259`):
if the write is exactly 16 bytes, the kernel forces `data[0] = 0xFFFFFFFF`;
otherwise it overwrites `data[1] = count` (total bytes including the header).
`channel` is always forced to the port's tx channel. Max write `CCCI_MTU + 16`
= 3472. Our driver already mirrors this (`cosmo-md1.c:1920-1930`).

The HAL builds two kinds of message ([bin] `SpeechMessengerNormal::speechMessageToCcciMessage` 0x9fa08, matches [prior] and [hdr] `SpeechCCCIType.h`):

**Mailbox** (16 bytes, no data):
```
data[0]  = 0xFFFFFFFF
data[1]  = (msg_id << 16) | param16
channel  = 5
reserved = param32
```

**Payload** (16 + 6 + N bytes, N <= 3434):
```
data[0]  = 0
data[1]  = N + 6          (HAL value; vendor kernel rewrites it to N + 22)
channel  = 5
reserved = (msg_id << 16) | (N + 6)
u16 sync = 0xA2A2, u16 data_type, u16 data_size = N, then N bytes
```
Limit 0xd6a (3434) checked at 0x9fadc. [bin]

**From the modem** ([bin] `ccciMessageToSpeechMessage` asserts; [hdr] `SpeechCCCIType.h`):
mailbox has `data[0] == 0xFFFFFFFF`, id in `data[1] >> 16`, param16 in
`data[1] & 0xffff`, param32 in `reserved`. Payload has id in `reserved >> 16`,
then a 10-byte MD header starting `u16 sync = 0x1234`, `u16 type`, `u16 size`,
`u16 idx`, `u16 total_idx`, with `message_size == 16 + 10 + data_size`.
(Field order after `sync` is a GUESS from `sph_msg_t` in [hdr] `SpeechType.h`;
only sync and the size equation are asserted in the binary.)

Modem side ([md] `spc_io.c:631-704`): a mailbox is queued as
`SPC_MSG_FROM_CCCI` with `reserved` as msgData32; a stream (payload) packet
becomes `ccciMsg = (reserved & 0xFFFF0000) | (len - 16)` and the data is copied
into an internal buffer. In V110.6 that stream branch is compiled only under
`__SDIO_DEVICE_CONNECTIVITY__ || __CCCI_OVER_SDIO_SUPPORT__`, otherwise
`ASSERT(0)`. The shipping HAL sends SPH_ON as a payload, so our V145.3 build
must have the stream path enabled. **GUESS (high confidence)**; if wrong, the
first payload would crash the modem, so test SPH_OFF (a mailbox) first.

### 1.3 Speech shared memory

| Item | Value | Source |
|---|---|---|
| Who maps it | `SpeechExtMemCCCI::openShareMemory` calls `ccci_smem_get(md, 65, &base, &len)` | [bin] 0xa071c-0xa072c |
| What UTIL does | opens a `/dev/ccci_raw_*` node (`/dev/ccci_raw_audio` is in its string table), `ioctl(CCCI_IOC_SMEM_BASE = 0x80044330)`, `CCCI_IOC_SMEM_LEN`, then `mmap` | [bin] UTIL strings 590-627, `ccci_smem_get` disasm (0x21ec ioctl constant). That user 65 maps to `ccci_raw_audio` is a GUESS by name; the ioctl and mmap are certain |
| Kernel side | smem port `ccci_raw_audio`, `SMEM_USER_RAW_AUDIO` (= 9 in `enum SMEM_USER_ID`), mmap is non-cached `remap_pfn_range` of the whole region | [k44] `port_cfg.c:195-196`, `mtk_ccci_common.h:426-456`, `port/port_smem.c:439-458` |
| Location | non-cacheable MD1 smem, offset 108 KiB, size 52 KiB (0xD000), flag `SMF_NCLR_FIRST` | [k44] `ccci_modem.c:61` (`md1_6293_noncacheable_fat`) |
| Announced to MD | runtime feature `AUDIO_RAW_SHARE_MEMORY` (26), MUST for 6293, data = {MD view addr, size} | [k44] `ccci_modem.c:783, 1133-1139`; **our driver already sends this** (`cosmo-md1.c:4830-4834`, `SMEM_AUDIO`) |
| HAL requirement | length >= 0xD000 (`sizeof(sph_shm_t)`) | [bin] 0xa06dc, 0xa0788 |
| Modem use | at audio init the MD reads the feature, sets `md_flag = ALIVE` and sends MD_ALIVE | [md] `spc_io.c:1638-1651` |

Layout the HAL writes once per boot (`SpeechExtMemCCCI::formatShareMemory` 0xa0900, [bin]; struct from [md] `inc/spc_io.h:301-365`):

| Offset | Content |
|---|---|
| 0x0000 | guard, 32 bytes of 0x0A |
| 0x0020 | `ap_flag` (bit0 READY, bit1 SPH_PARAM_WRITE); HAL writes 0 then sets bit0 last |
| 0x0024 | `md_flag` (bit0 ALIVE, bit1 SPH_PARAM_READ); HAL writes 0 |
| 0x0028 | `sph_param_region` {offset 0x80, size 0x3000, read 0, write 0} |
| 0x0038 | `ap_data_region` {0x3080, 0x2000, 0, 0} |
| 0x0048 | `md_data_region` {0x5080, 0x7F60, 0, 0} |
| 0x0058 | reserve_1, reserve_2 (zero), 0x78 reserve (zero) |
| 0x007C | `struct_checksum = 0x7C` (MD checks `== sizeof(sph_shm_t) - 4`) |
| 0x0080 .. 0xCFDF | param / AP data / MD data rings, zeroed |
| 0xCFE0 | guard, 32 bytes of 0x0A |

The shared memory carries (a) the speech parameter blob the HAL builds from
`etc/audio_param/Speech*.xml` and (b) bulk data. It is **not** needed to start a
call if no parameters are sent (section 2.2).

---

## 2. Messages

IDs from [hdr] `SpeechMessageID.h`; each one marked [bin] is used by the Cosmo
HAL (constant found in the named `SpeechDriverNormal` method). M2A ack id =
`0x8000 | A2M id`.

### 2.1 Table

| Purpose | A2M id | Form | Params | MD reply | Source |
|---|---|---|---|---|---|
| Speech on (call) | 0x2F20 `SPH_ON` | payload, type 25 `SPH_INFO`, N = 128 | `sph_info_t` (2.2) | mailbox 0xAF20, param16 = bytes of params consumed | [bin] `SpeechOnByApplication` 0x96d98-0x96db0; [md] `spc_drv.c:4738-4746` |
| Speech off | 0x2F21 `SPH_OFF` | mailbox | 0, 0 | 0xAF21 | [bin] `SpeechOffByApplication`; [md] `spc_drv.c:4748-4753` |
| Device / mode change during a call | 0x2F2B `SPH_DEV_CHANGE` | payload, type 25, same `sph_info_t` | | 0xAF2B | [bin] `SetSpeechMode` 0x96af4 (sent only when an application is already on); [md] `spc_drv.c:4818-4822` |
| DL digital gain | 0x2F00 | mailbox | param16 = gain (s16; unit 0.25 dB per [md] comment on the sibling ENH_REF call) | none | [bin] `SetDownlinkGain`; [md] `spc_drv.c:4576-4580, 4697` |
| UL digital gain | 0x2F01 | mailbox | param16 = gain | none | [bin] `SetUplinkGain` |
| Mute UL | 0x2F02 | mailbox | param16 bit0 | 0xAF02 | [bin] `SetUplinkMute`; [md] `spc_drv.c:4703-4706` |
| Mute DL | 0x2F03 | mailbox | param16 bit0 | 0xAF03 | [bin] `SetDownlinkMute` |
| Mute UL source / DL codec | 0x2F08 / 0x2F09 | mailbox | bit0 | 0xAF08 / none | [bin] |
| Update params in shm | 0x2F7B `DYNAMIC_PAR_IN_STRUCT_SHM` | mailbox, param16 = length, param32 = index in param ring | | 0xAF7B | [bin] `updateSpeechParam`; [hdr] |
| Ack MD alive | 0x2FA0 | mailbox | 0, 0 | | [bin] `processModemAlive` |
| Ack EPOF (modem power-off) | 0x2F78 | mailbox | | | [bin] `processModemEPOF`; [md] `spc_io.c:1489-1500` |
| Ack NW codec info | 0x2F90 | mailbox | | | [bin] `processNetworkCodecInfo` |

Modem-initiated messages to expect on ch 4:

| M2A id | Meaning | Answer |
|---|---|---|
| 0xAFA0 `MD_ALIVE` | sent at modem audio init (named `AUD_ALIVE_NOTIFY` in [md]); payload type 26 `MdAliveInfo` (32 B) per [hdr] | 0x2FA0 [bin] |
| 0xAF70 `EM_DATA_REQUEST` | sent at init ([md] `spc_io.c:1685`) | [hdr] says "93 removed, MD no need". [prior] q25 acks it with 0x2F70 at most every 10 s because acking at once makes its (newer) modem ask again in a loop |
| 0xAF75 network status, 0xAF90 NW codec info, 0xAF78 EPOF | during calls / shutdown | ack with `id & 0x7FFF` as in [prior] q25 `auto_ack[]` |

Note: [prior] `docs/modem-full-bringup.md` swaps 0xAF70 and 0xAFA0 and calls
0x2F2B "SET_SPEECH_MODE". [hdr] and [bin] agree with q25: 0xAFA0 = MD alive,
0x2F2B = DEV_CHANGE.

### 2.2 `sph_info_t` (128 bytes, little endian)

Layout [hdr] `SpeechType.h`, confirmed by the field order of the HAL log string
at 0x19c1a8 and the store offsets in `configSpeechInfo` (0x920b8) [bin]. The
V110.6 modem reads only the first 64 bytes (`spc_sph_on_info_t`) and logs a
size mismatch for 128, which is harmless ([md] `spc_drv.c:1300-1325, 1450-1462`).

| Off | Field | Value the HAL uses for a plain earpiece/speaker call |
|---|---|---|
| 0 | application | 0 NORMAL (1 VT, 2 LOOPBACK, 3 ROUTER, 5 HOLD_CALL) |
| 1 | bt_info | 0 (BT: 1 PCM or 3/4 CVSD/mSBC) |
| 2 | sample_rate_enum | from `mSampleRateEnum`; 0 = 8k, 1 = 16k, **2 = 32k**, 3 = 48k |
| 3 | opendsp_flag | 0 |
| 4 | sph_param_path | `getShareMemoryType()`, 1 = via CCCI shm, when params were written; 0 when writing failed |
| 5 | sph_param_valid | 1 if param length != 0 (0 if `mIsParseFail`) |
| 6 | sph_param_length | bytes written to `sph_param_region` |
| 8 | sph_param_index | write index in that region |
| 10 | ext_dev_info | 0 default; 3/5/6 for smart-PA / USB / earphone cases |
| 12 | loopback_flag, 13 loopback_delay | 0 for calls |
| 14 | echo_ref_delay_ms | BT only |
| 16 | mic_delay_ms | smart-PA only |
| 17 | mute_info | current mute bits (bit0 UL, bit1 DL, bit3 UL source, bit4 DL codec) |
| 18 | enh_dynamic_ctrl | from `speechEnhancementMaskWrapper` |
| 20..127 | usip fields, drv_common_param, debug, reserved | 0 here |

**Are parameters mandatory?** No, as far as the sources show. With
`param_path != SHM` the modem skips parameter parsing
([md] `spc_drv.c:1489-1505`), and `Spc_SpeechOn` falls back to default
enhancement data when none was loaded ("checking speech usage parameter. if
Not, use the default value", [md] `spc_drv.c:1404-1409`). [prior] q25 sends
`valid = 0, path = 0` and passes a modem loopback tone test (on a newer modem).
What the default gains and enhancement sound like on V145.3 is unknown.

Sending the real parameters means reimplementing `SpeechParserGen93` (XML
to binary blob) plus `writeSphParamToShareMemory`; out of scope here.

### 2.3 Sample rate and PCM interface on the modem side

`Spc_SpeechOn_withData` calls `SP_SetDevicePath(bt_info, sample_rate_enum)`
([md] `spc_drv.c:1487`), which feeds `AFE_SetVoice8KMode`; for MT6771 the modem
then programs its own PCM block: mode 0 = 8 kHz, 1 = 16 kHz, 2 = 32 kHz,
3 = 48 kHz (`AFE_PCM_CON0 = 0x8400000A / 0x8400400A / 0x8400800A / 0x8400A00A`,
then bit0 enable) ([md] `afes/afe_6771.c` `AFE_TurnOn8K`). There is no separate
"select PCM1/PCM2" message for gen93 (`SET_SAMPLE_RATE 0x2F10` is marked "93
removed" in [hdr]; the Cosmo HAL never sends it). The AP-side rate must match
the enum sent in SPH_ON.

---

## 3. Call sequence

### 3.1 Once, after the modem is up

1. Open `/dev/ccci_aud` and keep it open for the whole session; start a reader
   that answers 0xAFA0 with 0x2FA0 (and the other notifications in 2.1).
   [bin] `SpeechDriverNormal::createThreads` / `readSpeechMessageThread`.
2. Wait for the modem to be ready (`CCCI_IOC_GET_MD_STATE == 2`), map the audio
   smem, format it as in 1.3 (only if not already formatted this boot:
   guarded by `vendor.audiohal.speech.shm_init`). [bin] `formatShareMemoryThread`,
   `checkModemReady`, 0xa09bc-0xa0b30.

### 3.2 Call becomes active (`AudioALSASpeechPhoneCallController::open`, 0xccb28, [bin])

1. Choose the rate: 32000 Hz unless BT (BT: 8000 or 16000 by the BT WB flag).
   [bin] 0xccf38-0xccf88.
2. Open both directions of the `Voice_MD1_PLayback` ALSA PCM (tinyalsa
   `pcm_open`, out flags 0, in flags `PCM_IN`), then `pcm_start` both; no data
   is ever written or read (hostless). [bin] 0xcd004-0xcd308; the device key
   comes from the HAL's PCM name table (strings around `Voice_MD1_PLayback`).
   In the vendor kernel this DAI's `prepare` wires the AFE (section 4).
3. On the speech driver, in this order [bin] 0xcd440-0xcd53c with vtable
   slots resolved:
   - `SetModemSideSamplingRate(32000)` (stores `mSampleRateEnum = 2`, sends nothing);
   - `SetSpeechMode(in_dev, out_dev)` (stores devices; sends 0x2F2B only if
     speech is already on);
   - `SpeechOn()` then `SpeechOnByApplication(NORMAL)` (0x96c38):
     parse params for the current device, `configSpeechInfo` (which writes the
     param blob into shm via `writeAllSpeechParametersToModem`), then
     **send 0x2F20 payload, type 25, 128 bytes**, wait for 0xAF20;
   - `TtyCtmOn` if TTY; `SetUplinkMute(current mic mute)` (0x2F02).
4. Volume is applied later through the parameter set and 0x2F00/0x2F01 or
   0x2F7B. GUESS: the exact volume path on gen93 was not traced.

Minimal reproduction without parameters (bytes, little endian):

```
SPH_ON (150 bytes written to /dev/ccci_aud):
  00 00 00 00   86 00 00 00   05 00 00 00   86 00 20 2f
  a2 a2 19 00 80 00
  00 00 02 00 00 00 00 00 ...(128 bytes, all zero except byte 2 = 2 for 32 kHz)
expect on read: ff ff ff ff  pp pp 20 af  04 00 qq qq  00 00 00 00   (0xAF20; pp = param16, qq = seq)
  (data[1] above is the HAL's 0x86; the vendor kernel and cosmo-md1.c rewrite it to 0x96 = 150)

SPH_OFF (16 bytes):
  ff ff ff ff   00 00 21 2f   05 00 00 00   00 00 00 00
expect 0xAF21
```

### 3.3 Hang-up (`AudioALSASpeechPhoneCallController::close`, 0xce158, [bin])

`SpeechOff()` sends 0x2F21 (mailbox) and waits for 0xAF21; the two
`Voice_MD1` PCMs are `pcm_stop`/`pcm_close`d, which in the vendor kernel turns
off PCM2 and the ADDA paths (`mtk_voice_close`, [k44]
`common_int/mtk-soc-pcm-voice-md1.c:293-330`). The relative order of SpeechOff
and pcm_close inside `close()` was not pinned down from the disassembly.
GUESS: send SPH_OFF first, then stop the PCMs (what [prior] q25 does).

### 3.4 Modem-side constraints worth knowing

- Starting a second speech application (for example LOOPBACK) while NORMAL is
  on hits `ASSERT(0)` in `spc_mainAppOnCheck` ([md] `spc_drv.c:888-913`): always
  send SPH_OFF before a different SPH_ON.
- `ASSERT(header.syncWord == 0xA2A2)` and
  `ASSERT(header.length == length - 6)` in `Spc_SpeechOn_withData` ([md]
  `spc_drv.c:1465-1469`): a malformed payload crashes the modem.
- [prior] q25 reports that with nobody serving `ccci_aud` its modem rejected
  incoming calls as busy. Not verified for gen93; keeping a reader on ch 4 from
  boot is cheap insurance.

---

## 4. AFE side the HAL expects

From the vendor ALSA driver behind `Voice_MD1_PLayback` ([k44]
`sound/soc/mediatek/common_int/mtk-soc-pcm-voice-md1.c`, `mt6771/mt6771-sound.c`):

| Item | Value | Source |
|---|---|---|
| Interface | **MD1 uses PCM 2** (`PCM2_INTF_CON`, AFE offset 0x53C). PCM 1 (`PCM_INTF_CON1`, 0x530) is for MD2/external modem | `mt6771-sound.c:950-997` |
| PCM2 config | PCM mode B (fmt 3), 16-bit, async FIFO (bit6 = 1), dual mic on TX (bit7 = 0), no L-ch repeat, VBT16k off, `mode = rate` (0 8k, 1 16k, 2 32k, 3 48k at bits 4:3). At 32 kHz: `PCM2_INTF_CON = 0x56`, then bit0 enable = 0x57 | `voice-md1.c:96-110, 421-426`; `mt6771-sound.c:953-964`; enum values `common_int/mtk-soc-digital-type.h:530-580` |
| Rates allowed | 8000, 16000, 32000, 48000 | `common_int/mtk-soc-pcm-common.h:151-153` |
| Uplink | `ADDA_UL -> MODEM_PCM_2_O` (mic to modem); with a second mic, `ADDA_UL2 -> MODEM_PCM_2_O_CH3` | `voice-md1.c:382-404` |
| Downlink | `MODEM_PCM_2_I_CH1 -> I2S1_DAC` and `-> I2S1_DAC_2` (modem mono to both ADDA DL channels); `SetI2SDacOut(rate)` sets the ADDA DL rate to the call rate | `voice-md1.c:399-408` |
| Clocking | AP PCM2 is slave with async FIFO; the modem side sets its own PCM block (2.3) | as above, [md] `afe_6771.c` |
| Codec controls (vendor kernel names) | receiver: `Voice_Amp_Switch`; speaker: `Speaker_Amp_Switch`; mic1: `Audio_MicSource1_Setting = ADC1`, `Audio_ADC_1/2_Switch`, `Audio_Preamp1/2_Switch = IN_ADC1`; headset mic: ADC2 | `android/aven/etc/audio_device.xml` (these are 4.4 MT6358 control names, not mainline ones) |

Mainline equivalent: the existing `work/voice/snd-build/mt6771-cosmo.c` already
has a `Hostless_Speech` FE and a `PCM 2` BE on the MT8183 AFE driver; mainline
`mt8183-dai-pcm.c` programs `PCM2_INTF_CON` with the same fields (mode B, async
FIFO, dual mic) (`src-linux-mt6771-affenull/sound/soc/mediatek/mt8183/mt8183-dai-pcm.c:190-230`).
Routes to enable: `PCM_2_PB_CH1/CH2 <- ADDA_UL_CH1/CH2` (uplink) and
`ADDA_DL_CH1/CH2 <- PCM_2_CAP_CH1` (downlink), run the hostless PCM at the same
rate as `sample_rate_enum` ([prior] q25 `routes[]`, advan doc stage 2).

---

## 5. What `cosmo-md1.c` needs

Already there: CCIF ring queues incl. queue 0 (`MD1_Q_CTRL`), user-header char
ports (`md1_cport_new`, write path matches PROX:218-259), and the
`AUDIO_RAW_SHARE_MEMORY` runtime feature pointing the MD at `SMEM_AUDIO`
(108 KiB, 52 KiB).

To add:
1. **`/dev/ccci_aud` port**: `md1_cport_new(md, "ccci_aud", 4, 5, MD1_Q_CTRL, true)`;
   add ch 4 to `md1_cport_of()` and `md1_dispatch()` (today ch 4 falls into
   "no port in this draft: dropped"). Queue ch 4 even while closed, like the
   vendor (bounded by `MD1_PORT_QLEN`). Writes must be allowed after HS2 (the
   existing `hs2_seen` gate is fine). Max write 3472.
2. **Shared memory access** (only needed for parameters or bulk data): either an
   `mmap` on a `ccci_raw_audio`-style node over `smem + SMEM_AUDIO`, 0xD000,
   non-cached (vendor: `port_smem.c:439-458`), or let the kernel format the
   header itself after HS2. Keep it uncleared across MD restarts if mirroring
   `SMF_NCLR_FIRST`.
3. Optional: `CCCI_IOC_GET_MD_STATE` on the port if a ported HAL is ever used;
   a Linux daemon can use the driver's own state instead.
4. Userspace daemon (ModemManager call state to SPH_ON/OFF), as in [prior]
   `ccci_audd.c` / q25 `serve`.

RIL side: no AT command switches the speech path. RIL only sets reporting:
`AT+ECPI=4294967295`, `AT+EAIC=2`, `AT+EVOCD=1` (codec reports, when HD voice
is on), `AT+CMUT`, and listens for `+ESPEECH`, `+EVOCD`, `+ECPI`, `+EAIC`
([bin] RIL strings in `RmcCCReqHandler` / `RmcCCUrcHandler`). GUESS: `+ESPEECH`
is the modem's own speech-on/off indication and could serve as a trigger, but
Android does not drive audio from it (audio follows `AudioManager` mode).

---

## 6. Open risks and unknowns

1. **Firmware drift**: modem facts come from V110.6, ours is V145.3. In
   particular the stream (payload) path being compiled in is inferred from the
   HAL behaviour, not seen.
2. **No parameters**: call audio may be quiet, unbalanced or without echo
   cancellation; tuning would need the gen93 parameter blob.
3. **Unexpected payloads crash the modem** (ASSERTs listed in 3.4). Test
   SPH_OFF on a fresh boot first, then SPH_ON with application LOOPBACK
   (2) and no call, then a real call.
4. **EM_DATA_REQUEST storm** reported on a newer modem ([prior] q25); on gen93
   [hdr] says the MD does not need the ack. Watch the ch 4 rate.
5. **AFE details on mainline**: rate pairing between the hostless FE, ADDA and
   PCM2 at 32 kHz, and which MT6358 controls feed the earpiece, are untested
   here. The vendor runs ADDA DL at the call rate (`SetI2SDacOut(rate)`).
6. **Hang-up order** inside `close()` not pinned down (3.3).
7. The `ccci_smem_get` user id 65 to `/dev/ccci_raw_audio` mapping is by name
   only; irrelevant for Linux since the region is known from the LK layout.
