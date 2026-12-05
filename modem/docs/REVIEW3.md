# cosmo-md1 3차 초안 검토 문서 (LK 태그 대체, ADC 응답, CLDMA, ccmni0)

작성일 2026-11-30. 대상은 같은 디렉터리의 `cosmo-md1.c` 하나입니다. `cosmo-md1.dtsi`, `Makefile`, `ref/` 아래 파일은 바꾸지 않았습니다. 장치 트리 변경은 필요 없습니다(기존 노드의 `cldma-ao`, `cldma-pdn`, `cldma` 인터럽트, `cldma-bclk` 클럭, `cldma-ao`/`cldma-pd` 리셋만 씁니다). 컴파일하지 않았고 기기에 올린 적도 없습니다. 아래 줄 번호는 새 `cosmo-md1.c`(5722줄) 기준입니다.

## 0. 개요

### 0.1 출처 약칭

1차, 2차 약칭(PLAT, SYS1, CREG, MODEM, HIFC, HIFI, PCFG, PROX, PRPC, PRPCH, COMH, CORE, DTBO 등)은 그대로 씁니다. 벤더 파일은 모두 `src-kernel-4.4/drivers/misc/mediatek/` 아래입니다.

| 약칭 | 파일 |
|---|---|
| CLD | eccci/hif/ccci_hif_cldma.c |
| CLDH | eccci/hif/ccci_hif_cldma.h |
| PNET | eccci/port/port_net.c |
| CCMNI | ccmni/ccmni.c |
| CCMH | ccmni/ccmni.h |
| ADC | auxadc/mtk_auxadc.c |
| ADCH | auxadc/mt6771/mtk_auxadc_hw.h |
| UTIL | ccci_util/ccci_util_lib_fo.c |
| FSM | eccci/fsm/ccci_fsm.c |
| MRE | `work/lte-prior-art/nixos-agm-m7/docs/MODEM-RE.md` |
| PCL | `work/lte-prior-art/nixos-agm-m7/docs/CLDMA.md` (선행 연구의 CLDMA 정리) |
| IIO | 메인라인 `drivers/iio/adc/mt6577_auxadc.c` (6.4 트리 `src-linux-mt6771-affenull`) |

### 0.2 새 모듈 매개변수

| 이름 | 기본값 | 뜻 |
|---|---|---|
| `cldma_early` | 0 | 1이면 1b 안의 벤더 위치(SYS1:407, 412)에서 `cldma_reset`과 `cldma_start`를 함. 링은 1b 첫머리에서 아무것도 쓰기 전에 할당 |
| `allow_net` | 0 | `net` 단계를 허용 |
| `cldma_dma_bits` | 36 | CLDMA DMA 마스크 폭(32에서 36). 로드할 때만 정할 수 있음(0444). 3절 참고 |
| `net_log_pkts` | 16 | CLDMA 시작 뒤 방향마다 처음 N개 패킷을 로그로 남김 |
| `adc_raw` | 모두 -1 | AUXADC 채널 0에서 15의 원시 코드(0에서 4095). -1은 "주지 않음". 5절 참고 |

### 0.3 새 단계와 순서

| 명령 | 조건 | 하는 일 |
|---|---|---|
| `net` | `allow_net=1`, 1d 이후(fs, at 완료 상태여도 됨), HS2 수신, 예외와 WDT 없음 | CLDMA가 아직 시작되지 않았으면(`cldma_early=0`) 링 할당, `cldma_reset`, `cldma_start`. 그 다음 `ccmni0`(raw IP) 등록. 인터페이스는 down이고 carrier off |
| `off` | 언제든 | 맨 먼저 ccmni0 송신 차단과 등록 해제, 이어서 2차의 끄기 순서, 그리고 벤더 위치(SYS1:549)에서 CLDMA 정리(대기, 정지, 하드웨어 리셋, 해제) |

`net`은 `md->stage`를 바꾸지 않습니다. 그래서 `1d`, `net`, `fs`, `at` 순서도 되고 `1d`, `fs`, `at`, `net` 순서도 됩니다.

`cldma_early`를 기본 0으로 둔 이유: 벤더는 MD를 풀어 준 직후, HS1 전에 CLDMA를 리셋하고 시작합니다(SYS1:404-412). 그러나 이 기기에서 모뎀은 CLDMA 없이 HS1, HS2까지 이미 왔습니다(NOTES.md 1b, fs 둘째 실행). 이미 동작하는 경로를 건드리지 않는 쪽이 가장 덜 침습적이므로 기본은 늦은 시작(`net`)이고, 벤더 순서를 그대로 재현하고 싶을 때만 `cldma_early=1`을 씁니다. 늦은 시작을 모뎀이 받아들이는지는 아직 모릅니다(7절).

## 1. 기존 코드에서 바뀐 곳

새로 추가한 함수와 정의는 기존 경로와 섞이지 않습니다. 아래는 이미 동작하던 코드 안에서 바뀐 곳 전부입니다. "같음"이라고 쓴 곳은 새 매개변수를 쓰지 않으면 동작이 이전과 같다는 뜻입니다.

| 줄 | 위치 | 바뀐 내용 | 이유와 영향 |
|---|---|---|---|
| 13-31 | 파일 머리 주석 | `net` 단계, `lk_tags_live`, CLDMA 설명 추가. "No net device and no CLDMA queue is ever started" 문장 교체 | 주석만 |
| 68-75 | 출처 목록 | 새 약칭 | 주석만 |
| 79-128 | `#include` | build_bug, ctype, dma-mapping, firmware, if_arp, ip, ipv6, netdevice, rcupdate, skbuff, tcp, net/ipv6 추가 | 새 코드용 |
| 441-531 | 상수 | LK 펌웨어 이름, ADC, CLDMA 레지스터와 비트, 큐 수, ccmni 상수 | 새 정의만, 기존 값 변경 없음 |
| 566-590 | 모듈 매개변수 | 0.2절의 다섯 개 | 기본값에서는 기존 동작과 같음 |
| 620 | 전방 선언 | `struct md1_cldma;` | |
| 697-719 | `struct cosmo_md1` 끝 | LK 출처, CLDMA 상태, ccmni0 포인터와 매핑 필드 | 기존 필드 위치는 그대로 |
| 2047 | RPC 앞 | `md1_net_remap` 전방 선언 | |
| 2255-2323 | RPC | ADC 채널 표와 `md1_adc_channel_num`, `md1_adc_val`, `md1_adc_sum` (새 함수) | T2 |
| 2325-2386 | `md1_rpc_gpio_adc` | 인자에 `md` 추가. ADC 부분을 벤더(PRPC:420-443, 483-506) 그대로 구현. 이전에는 "값만" 요청일 때 `0 - count`만 썼음 | T2. ADC 채널 이름이 표에 있거나 `adc_raw`가 주어지면 응답이 이전과 달라짐. GPIO 부분은 그대로 |
| 2437-2449 | `md1_rpc_helper`, op 0x4003 | `FS_FUNC_FAIL` 대신 표 검색 결과 | T2. 이전 응답은 항상 -5였음 |
| 2489-2500 | 같은 함수, op 0x4007 | `md1_adc_val` 결과. 0x4006(GPIO)은 이전과 같이 -1 | T2. 값이 없으면 이전과 같은 -1에 큰 오류 로그 |
| 2517 | 같은 함수, op 0x4009 | 호출 인자 `md` 추가 | |
| 2530-2536 | 같은 함수, op 0x400d | 매핑을 `md1_net_remap`에 넘김 | 응답(0, 0)은 이전과 같음(PRPC:945-951) |
| 2853-4132 | 새 절 | CLDMA와 ccmni0 전체 | 새 코드 |
| 4227-4231 | `md1_power_off` 시작 | `md1_net_teardown` 호출 | T4. 넷 장치가 없으면 할 일 없음(매핑 기본값만 되돌림) |
| 4245-4249 | 같은 함수, MTCMOS 끄기 실패 경로 | `md1_cldma_clear` 호출 | T4. CLDMA를 할당하지 않았으면 즉시 반환하므로 이전과 같음 |
| 4283-4284 | 같은 함수, SYS1:549 자리 | 주석 대신 `md1_cldma_clear` 호출 | 벤더와 같은 위치. CLDMA 없으면 같음 |
| 4412, 4421-4430 | `md1_stage_1b` 첫머리 | `cldma_early`이면 링 할당. 실패하면 아무것도 쓰지 않고 반환 | `cldma_early=0`이면 같음 |
| 4475-4487 | 같은 함수, SYS1:407/412 자리 | `cldma_early`이면 `md1_cldma_reset`, `md1_cldma_start`. 아니면 경고 문구만 바뀜 | 같음(로그 문구만 다름) |
| 5013-5085 | `md1_stage_net`(앞 주석 포함) | 새 단계 | |
| 5142-5153 | `md1_stage_dump` | CLDMA 레지스터 한 줄(읽기만, 클럭이 켜져 있을 때만) | 클럭이 꺼져 있으면 읽지 않음 |
| 5218-5287 | 새 함수 | `md1_lk_check`, `md1_lk_from_firmware` | T1 |
| 5326-5345 | `md1_parse_lk` | 살아 있는 블록을 `lk_live`로 복사, 검증, 실패하면 펌웨어 파일. 출처를 로그로 남김 | 블록이 정상이면 같은 데이터로 같은 결과. 다만 이제 `smem_layout`이 없는 블록은 `tags_ok`가 거짓(이전에는 참이고 `have_smem_layout`만 거짓이었음). 1a가 거부하는 결과는 같음 |
| 5432-5433 | `md1_run_write` | `net` 명령 | |
| 5463-5466 | `md1_status_show` | LK 출처 표시 | |
| 5504-5531 | 같은 함수 끝 | CLDMA와 ccmni0 상태. 이 부분은 `md->lock`을 잡음 | 단계가 도는 동안(1b의 HS1 대기는 잠금을 풀므로 제외) `cat status`가 그 단계가 끝날 때까지 기다림. 이전에는 기다리지 않았음 |
| 5626-5656 | `md1_probe` | CLDMA 두 영역 `devm_ioremap`(접근 없음), `cldma` IRQ를 꺼진 상태로 요청, DMA 마스크 설정. 실패하면 경고만 하고 넷 경로만 막음 | probe 실패 조건은 늘지 않음 |
| 5664-5669 | 같은 함수 | debugfs `lk_tags_live`(0400 blob) | T1 |
| 5686-5687 | `md1_remove` | `md1_net_teardown`, `md1_cldma_clear`(둘 다 멱등) | T4 |

전원, PLL, 리셋, HS1, 1c, 링 송수신, fs, at 경로의 코드는 한 줄도 바뀌지 않았습니다. RPC는 0x4003, 0x4007, 0x4009의 ADC 부분과 0x400d의 부수 효과만 바뀌었습니다.

## 2. CLDMA 레지스터 순서와 디스크립터

AO는 `cldma-ao`(0x10014000), PD는 `cldma-pdn`(0x1021b000)입니다. 레지스터 오프셋은 CREG:44-132입니다. 모든 접근은 32비트입니다. 벤더의 "dummy read"(쓴 뒤 같은 레지스터 읽기)도 그대로 둡니다.

### 2.1 리셋 (`md1_cldma_reset`, 벤더 `cldma_reset` 6293 분기)

| 순서 | 쓰기 | 값 | 벤더 |
|---|---|---|---|
| 0 | (1a에서 이미) INFRA 0x140/0x144 bit 6, 0x150/0x154 bit 2, 0xc00 bit 1 | 리셋 컨트롤러 | PLAT:74-110, SYS1:385 |
| 1 | 소프트웨어 순번 초기화 | 0 | CLD:1696 |
| 2 | AO+0x418 `DL_MTU_SIZE` | 3584 | CLD:1718 |
| 3 | AO+0x400 `SO_CFG` | 읽은 값 OR 0x1 | CLD:1721-1722 |
| 4 | (추가) 읽기만: SO_CFG, DL_MTU 로그 | | CLD:1781-1782의 확인과 같은 뜻 |

6293에서는 SO_CFG bit 2, bit 6과 UL_CFG bit 6을 쓰지 않습니다(CLD:1701-1716은 6292 이하 전용).

### 2.2 시작 (`md1_cldma_start`, 벤더 `cldma_start` CLD:1726-1769)

| 순서 | 쓰기 | 값 | 벤더 |
|---|---|---|---|
| 1 | IRQ 켜기 | `enable_irq` | CLD:1733 |
| 2 | TX q=0..3: PD+0x000+4q | 첫 TGPD 하위 32비트 | CLD:1738-1739, CREG:189 |
| 3 | PD+0x010 `UL_START_ADDR_4MSB` | q*4 위치 니블에 비트 35:32 | CREG:190, 165-175 |
| 4 | AO+0x004+4q `UL_START_ADDR_BK` | 같은 주소 | CLD:1740-1741, CREG:195 |
| 5 | AO+0x014 `UL_START_ADDR_BK_4MSB` | 니블 | CREG:196 |
| 6 | AO+0x404 `SO_START_ADDR_0` | 첫 RGPD 하위 32비트 | CLD:1745-1746, CREG:201 |
| 7 | AO+0x40c `SO_START_ADDR_4MSB` | 니블 0 | CREG:202 |
| 8 | `wmb()` | | CLD:1749 |
| 9 | `txq_started = 0`, `txq_active |= 0xf` | 소프트웨어 | CLD:1751-1752 |
| 10 | PD+0x404 `SO_START_CMD` | 0xf, 다시 읽기 | CLD:1753-1754 |
| 11 | `rxq_active |= 0xf` | 소프트웨어 | CLD:1755 |
| 12 | PD+0x808 `L2TIMCR0` | 0xfff (TX done, empty, error 해제) | CLD:1758-1759 |
| 13 | AO+0x808을 읽어 0x7을 지우고 다시 씀, 그 다음 AO+0x804 `L2RIMCR0` | 0x7 | CLD:1761-1762, CLD:124-141(6293 ao_misc 특례) |
| 14 | PD+0x820, 0x824, 0x848, 0x84c (L3 마스크 해제) | 0xffffffff | CLD:1764-1767 |
| 15 | (추가) 읽기만: SO_STATUS, UL_STATUS, L2TIMR0, L2RIMR0, SO_CFG 로그 | | |

TX 큐는 여기서 시작하지 않습니다. 첫 송신 때 시작합니다(2.3).

### 2.3 송신 한 패킷 (`md1_cl_send`, 벤더 `md_cd_send_skb` CLD:2189-2383, `cldma_gpd_bd_handle_tx_request` CLD:2069-2137)

| 순서 | 동작 | 벤더 |
|---|---|---|
| 1 | 링 잠금 안에서 `tx_xmit` 요청이 비어 있고 budget > 0인지 확인. 아니면 넷 큐 정지(TX_FULL), UL_STATUS bit q가 0이면 PD+0x034 = 1<<q, `-EBUSY` | CLD:2243-2248, 2306-2358 |
| 2 | 순번 증가(채널 22 또는 ACK 채널 64), assert bit 1 | CLD:2249, HIFI:93-108 |
| 3 | 데이터 매핑 `DMA_TO_DEVICE` (실패하면 버림. 벤더는 budget을 줄인 뒤 실패를 무시함) | CLD:2108-2113 |
| 4 | TBD: data 포인터(하위 32비트와 msb 니블), len, dbg 1, EOL 1 | CLD:2105-2121 |
| 5 | TGPD: len(psn 0), netif = ccmni 번호(data[0]), dbg 1 | CLD:2122-2128 |
| 6 | `dma_wmb()` 뒤, `cl_lock` 안에서 `txq_active`이면 HWO 1 | CLD:2129-2133 |
| 7 | `tx_xmit` 전진 | CLD:2255 |
| 8 | 처음이면 PD+0x030 `UL_START_CMD` = 0xf와 다시 읽기, 이후에는 UL_STATUS bit q가 0일 때 PD+0x034 `UL_RESUME_CMD` = 1<<q, 그리고 0x034 다시 읽기 | CLD:2268-2292 |

송신 완료(`md1_cl_tx_work`, `md1_cl_tx_collect`, 벤더 CLD:789-897, 1032-1095): HWO가 0이고 skb가 있는 TGPD를 차례로 거두어 매핑을 풀고 해제, budget이 링 길이의 1/8을 넘으면 넷 큐 깨움(CLD:841-844), 바로 앞 TGPD가 아직 HWO 1이고 UL_STATUS bit q가 0이면 RESUME. 끝으로 PD+0x860 `IP_BUSY`가 0이 아니면 읽은 값을 다시 씀(CLD:885-893). 그 다음 PD+0x800을 읽어 empty 비트가 있으면 empty 처리, done 비트가 있으면 그 비트만 지우고 1 jiffy 뒤에 다시 돌고(CLD:1066-1072), 없으면 PD+0x808 = done|empty 비트로 마스크 해제(CLD:1074-1083).

### 2.4 수신 (`md1_cl_rx_collect`, 벤더 `cldma_gpd_rx_collect` CLD:464-730)

| 순서 | 동작 | 벤더 |
|---|---|---|
| 1 | `tr_done` RGPD의 HWO가 0이고 버퍼가 있으면 처리, 아니면 끝 | CLD:509-514 |
| 2 | 새 3584바이트 skb 할당과 `DMA_FROM_DEVICE` 매핑. 실패하면 LOW_MEMORY로 반환(10 ms 뒤 재시도) | CLD:516-521, 609-620 |
| 3 | 옛 버퍼 매핑 해제, 길이 = RGPD `data_buff_len`, 위로 전달 | CLD:526-584 |
| 4 | 같은 칸을 새 버퍼로 채움: data 포인터, len 0, `dma_wmb()`, flags 0x81 | CLD:607-629 |
| 5 | AO+0x414 `SO_STATUS` bit 0이 0이면 PD+0x408 `SO_RESUME_CMD` = 1과 다시 읽기 | CLD:650-657 |
| 6 | 512개 또는 2 jiffy마다 끊고 다시 예약 | CLD:663-669, 2394-2395 |
| 7 | 끝에서 한 번 더 resume 확인, PD+0x830을 모아(gather) done이면 PD+0x830 = bit 8, bit 0 순서로 쓰고 PD+0x860 정리 후 다시 처음부터 | CLD:679-708 |
| 8 | 다 비우면 AO misc 방식으로 L2RIMCR0 = 0x3(마스크 해제) | CLD:2401-2404 |

벤더는 RX q0을 hi 태스크릿으로 처리합니다(CLD:1298-1311). 여기서는 순서 보장 워크큐(`cosmo-md1-cldma`, WQ_HIGHPRI)의 지연 작업입니다. 과제 지시("work item with a budget")대로입니다.

### 2.5 인터럽트 (`md1_cl_isr`, 벤더 `cldma_irq_work_cb` CLD:1312-1430)

| 순서 | 동작 | 벤더 |
|---|---|---|
| 1 | PD+0x800 `L2TISAR0`, PD+0x830 `L2RISAR0`, PD+0x804 `L2TIMR0`, AO+0x800 `L2RIMR0` 읽기 | CLD:1318-1321 |
| 2 | TX = 상태 AND NOT 마스크. RX = gather(상태) AND NOT 마스크, 쓸 값은 scatter | CLD:1331-1336, 435-460 |
| 3 | 오류 비트면 PD+0x810/0x814 또는 PD+0x838/0x83c와 UL_ERROR/SO_ERROR를 로그(제한) | CLD:1342-1349 |
| 4 | TX가 있으면 PD+0x800 = TX 값. 큐마다 done이면 PD+0x80c = done|empty 비트(마스크), 1 jiffy 뒤 TX 작업 예약. empty면 empty 처리 | CLD:1372-1404 |
| 5 | RX가 있으면 PD+0x830 = scatter 값, PD+0x860 = 읽은 값. done 또는 empty면 AO misc 방식으로 L2RIMSR0 = 0x3(마스크), 다시 읽기, RX 작업 예약 | CLD:1407-1428 |
| 6 | (추가) 마스크되지 않은 상태가 하나도 없는 인터럽트가 1000번 이어지면 줄을 끄고 오류 로그 | 폭주 방지. 2차의 CCIF와 같은 방식 |

empty 처리(`md1_cl_tx_empty`, CLD:990-1030): PD+0x800 = 1<<(q+4), 기다리는 TGPD가 있으면 RESUME, 없고 UL_STATUS bit q가 0이며 IP_BUSY가 0이 아니면 IP_BUSY를 다시 씀.

### 2.6 정지와 정리 (`md1_cldma_stop`, `md1_cldma_clear`)

| 순서 | 동작 | 벤더 |
|---|---|---|
| 1 | (넷 장치 먼저 내림, 1.1절 off 행) | FSM:339 WAITING_TO_STOP |
| 2 | MD 전원 끔(기존 코드) | SYS1:546 |
| 3 | 최대 5번, 20 ms 간격으로 AO+0x414 & 0xf == 0이고 PD+0x860 == 0인지 확인 | CLD:2001-2014 (mdelay 대신 msleep) |
| 4 | `running = 0`, `txq_active` 지움, PD+0x038 `UL_STOP_CMD` = 0xf와 다시 읽기 | CLD:1471-1474 (6293은 상태를 기다리지 않음, CLD:1475-1477) |
| 5 | `rxq_active` 지움, PD+0x40c `SO_STOP_CMD` = 0xf와 다시 읽기 | CLD:1502-1508 |
| 6 | PD+0x800, 0x830, 0x810, 0x838, 0x814, 0x83c = 0xffffffff | CLD:1534-1543 |
| 7 | PD+0x80c = ~0, AO misc L2RIMSR0 = ~0, PD+0x828, 0x850, 0x82c, 0x854 = ~0 | CLD:1545-1554 |
| 8 | `disable_irq`(동기), RX와 TX 작업 취소(동기) | CLD:1562-1571 |
| 9 | (추가) UL_STATUS, SO_STATUS 읽어 로그 | |
| 10 | 하드웨어 리셋(기존 `md1_cldma_hw_reset`, INFRA 0x140/0x144, 0x150/0x154, 0xc00) | CLD:2064 = PLAT:74-110 |
| 11 | 리셋 뒤 상태를 다시 읽어 로그. 리셋이 실패했고 큐가 아직 활성이면 링을 해제하지 않고 일부러 남김(누수) | 추가 |
| 12 | TX skb와 RX 버퍼 매핑 해제, 디스크립터와 구조체 해제 | 벤더는 해제하지 않고 다음 부팅에 재사용. 여기서는 끌 때 해제 |

이 순서는 `off`의 정상 경로(SYS1:549 자리), MTCMOS 끄기 실패 경로, 1a/1b 실패 경로(모두 `md1_power_off`를 거침), 모듈 제거, `shutdown`에서 모두 같습니다. CLDMA가 시작된 상태에서 클럭이 꺼져 있으면(정상 흐름에서는 생기지 않음) 레지스터를 건드리지 않고 IRQ와 작업만 끈 뒤 메모리를 남깁니다. 하드웨어가 해제된 메모리에 쓰는 일은 어떤 경로에서도 없게 했습니다.

### 2.7 디스크립터 배치 (모두 16바이트, 리틀 엔디언)

TGPD (CLDH:252-265)

| 바이트 | 필드 | 값 |
|---|---|---|
| 0 | flags | bit 0 HWO, bit 1 BDP, bit 7 IOC. 초기값 0x82 (CLD:1170) |
| 1 | non_used | 예전 checksum 자리. 6293에서는 디버그: 1 송신 대기, 2 완료 (CLDH:254, CLD:823, 2128) |
| 2 | msb | [3:0] data/BD 포인터 비트 35:32, [7:4] next 포인터 비트 35:32 (CLD:143-168) |
| 3 | netif | ccmni 번호(5비트) = ccci_header data[0] (CLD:2126) |
| 4-7 | next_gpd_ptr | 하위 32비트 |
| 8-11 | data_buff_bd_ptr | 첫 TBD 주소 하위 32비트(BDP가 1일 때) |
| 12-13 | data_buff_len | 패킷 길이. 벤더는 32비트로 써서 psn이 0이 됨 (CLD:2124) |
| 14-15 | psn | 0 |

RGPD (CLDH:267-280): 0 flags(0x81 = IOC|HWO, CLD:1126), 1 non_used, 2-3 data_allow_len(3584, CLD:1125), 4-7 next, 8-11 data, 12-13 data_buff_len(하드웨어가 씀), 14 msb, 15 예비.

TBD (CLDH:282-295): 0 bd_flags(bit 0 EOL), 1 디버그(1/2), 2 msb, 3 예비, 4-7 next_bd_ptr, 8-11 data_buff_ptr, 12-13 data_buff_len.

체크섬: 6293 경로에서 GPD나 BD 체크섬을 계산하는 코드는 없습니다. 바이트 1은 디버그 표시로만 씁니다. 네트워크 체크섬도 하드웨어가 하지 않으므로 RX는 `CHECKSUM_NONE`입니다(CCMNI:1115).

링 구성(6293, CLD:67-91, CLDH:32-38): TX 4큐 x 256 TGPD, 각 TGPD에 TBD 1개(벤더는 `MAX_SKB_FRAGS + 2`개를 엮지만 선형 skb에서는 첫 번째만 쓰고 EOL을 붙임, CLD:1180-1193, 2092-2121). RX 1큐 x 512 RGPD, 버퍼 3584바이트. 링은 닫힌 고리이고 마지막 next가 처음을 가리킵니다. 디스크립터는 일관(coherent) DMA 메모리 한 덩어리에 16바이트 간격으로 둡니다(벤더 `dma_pool` 16바이트 정렬, CLD:2519-2520). TX 넷 장치는 SG를 켜지 않고 `skb_linearize`를 씁니다. 벤더는 `mediatek,cldma_capability = <6>`(DTS:1292, TXBUSY_STOP|SGIO)로 SG를 켭니다. 이 차이는 성능만의 문제입니다.

## 3. DMA 마스크

결정: 기본 36비트(`cldma_dma_bits=36`), 매개변수로 32까지 낮출 수 있음.

근거

| 근거 | 위치 |
|---|---|
| 벤더가 이 플랫폼 장치에 36비트 마스크를 줌 | SYS1:1178-1179 `cldma_dmamask = DMA_BIT_MASK(36)`, SYS1:1216-1217 |
| 시작 주소마다 4비트 상위 주소 레지스터가 있고, 큐마다 니블 하나 | CREG:49, 60, 73, 78, 89, 165-203 |
| GPD/BD의 msb 바이트에 비트 35:32를 씀 | CLD:143-251 (`CONFIG_ARCH_DMA_ADDR_T_64BIT`, arm64에서는 항상 켜짐) |
| 출시 커널(같은 SoC, 같은 6 GB 기기)이 이 설정으로 데이터 통신을 함 | 위 코드가 Cosmo 4.4 커널 그 자체 |

반대 근거와 위험: 6292 이하에서는 36비트 주소를 쓰려면 UL_CFG와 SO_CFG의 bit 6을 켜는데(CLD:1708-1713), 6293 분기는 이 비트를 쓰지 않습니다. 6293 하드웨어가 이 비트 없이 상위 니블을 늘 쓰는지는 소스만으로는 확정할 수 없습니다. 출시 커널이 6 GB에서 동작했다는 사실이 유일한 근거입니다. 만약 틀리면 4 GB 위 버퍼에 대한 DMA가 4 GB 아래 별칭 주소에 써져 아무 커널 메모리나 망가뜨릴 수 있습니다. 그래서 첫 실험에서는 `cldma_dma_bits=32`로 로드하는 것을 권합니다. 이때 DMA API가 4 GB 아래에 일관 메모리를 할당하고 스트리밍 매핑은 swiotlb로 바운스하므로, 상위 니블은 항상 0이고 하드웨어의 해석과 상관없이 안전합니다. 대가는 복사 비용뿐입니다. 36비트 검증은 그 다음에 합니다(`status`와 `CLDMA: rings allocated` 로그의 링 주소가 4 GB 위에 있을 때 정상 통신이 되는지).

36비트로 충분한지: RAM 6 GB가 0x40000000에서 시작한다면 끝은 0x1_c000_0000으로 2^36(0x10_0000_0000)보다 훨씬 아래입니다. 실제 배치는 `/proc/iomem`의 System RAM 줄로 확인하십시오(확인하지 않았음).

메모리 수명: 디스크립터는 `dma_alloc_coherent`, 버퍼는 `dma_map_single`. 해제는 `md1_cldma_clear`에서 정지 명령, IRQ 동기 끄기, 작업 동기 취소, 하드웨어 리셋을 모두 마친 뒤에만 합니다. 선행 드라이버의 결함(PORTING-PLAN A.4 1번 "모듈을 내리면 DMA가 해제된 메모리에", 16번 "32비트 고정 마스크와 msb 0")은 이렇게 피했습니다.

## 4. 큐와 채널

| 항목 | 값 | 근거 |
|---|---|---|
| TX 큐 수 / RX 큐 수 | 4 / 1 | CLDH:32-38 |
| 넷 큐 마스크 | TX 0xf, RX 0x1, 모두 넷 큐 | CLD:84-91 |
| ccmni0 RX 채널 / TX 채널 / DL ACK 채널 | 20 / 22 / 64 (소프트웨어 안에서만 쓰임) | CORE:224, 226, 263, PNET:46-53 |
| ccmni0 TX 큐 / ACK TX 큐 / RX 큐 | 0 / 1 / 0 | PCFG:37-39, 54 |
| ACK 판정 | TCP, SYN/FIN/RST 없음, 페이로드 없음, IP 전체 길이 112 이하 | CCMNI:94-131, 335-348, PNET:53, 311 |
| 넷 장치 TX 큐 | 2개(0 일반, 1 ACK) | CCMH:200-201, CCMNI:916 |
| RX 분배 | lhif_header.netif(바이트 3의 하위 5비트)로 ccmni 번호를 찾음. 채널 번호가 아님 | CLD:558-562, PROX:905-910, COMH:85-92 |
| TX 헤더 | 벤더는 16바이트 ccci_header를 붙이지만(PNET:264-269) 6293 HIF가 떼어 내고 data[0]만 TGPD netif로 보냄(CLD:2082-2085, 2125-2127). 하드웨어에는 IP 패킷만 감 | |
| 순번 | `ccci_md_inc_tx_seq_num`을 CLDMA용 별도 배열로 적용(채널 22/64, assert bit 1). 헤더가 떼어지므로 모뎀은 보지 못함. RX 순번 검사는 6293에서 하지 않음 | CLD:2249, HIFI:93-108, CLD:602-605 |
| RPC 0x400d `{net_if, lhif_q}` | lhif_q 2(`LHIF_HWQ_AP_UL_Q0`): TX 0, ACK 1. lhif_q 3(`LHIF_HWQ_AP_UL_Q1`, IMS): TX 3, ACK 3. 그 밖은 오류 로그만. 응답은 언제나 0, 0 | PRPC:509-534, 925-951, PRPCH:90-98 |

MRE:338에 따르면 모뎀은 PDN 활성화 뒤 `{net_if 0, lhif_q 2}`를 보냅니다. 이는 기본값(TX 0, ACK 1)과 같습니다. ccmni0 말고 다른 netif로 온 패킷은 버리고 로그를 남깁니다(TODO, 과제 범위 밖).

넷 장치 형식: `ccmni%d`(보통 ccmni0), `ARPHRD_RAWIP`, `IFF_POINTOPOINT | IFF_NOARP`, 헤더 없음, MTU 1500, 최대 1500(CCMH:47, CCMNI:545-555), `tx_queue_len` 1000(CCMH:48). 벤더 ccmni는 이더넷 장치에 헤더 연산을 비우고 RX마다 가짜 이더넷 헤더를 앞에 써 넣습니다(CCMNI:65-92, 835-878, 1080-1105). 그건 벤더 사용자 공간이 이더넷 형식을 기대해서입니다. 메인라인 WWAN 드라이버처럼 헤더 없는 raw IP로 두면 ARP와 가짜 MAC이 필요 없고 패킷이 그대로 오갑니다. 그래서 raw IP를 골랐습니다. 프로토콜은 첫 바이트의 버전 니블로 정합니다(0x6이면 IPv6, 아니면 IPv4, CCMNI:1102-1113).

송신 정책: 등록할 때 carrier off, down. 사용자 공간이 `ip link set ccmni0 up`을 해야 carrier on과 큐 시작(CCMNI:350-383). HS2 전, 예외 뒤, WDT 뒤, `off` 중에는 패킷을 버립니다(벤더는 이때 BUSY를 돌려 재시도 고리를 만들지만, 버리는 편이 안전함). 링이 차면 해당 넷 큐를 링 잠금 안에서 멈추고 `NETDEV_TX_BUSY`, 완료 처리에서 같은 잠금 안에서 깨웁니다. 주의: 인터페이스를 올리면 커널 자체가 IPv6 링크 로컬 주소를 만들고 RS/MLD를 보냅니다. 모뎀에 아무것도 보내지 않으려면 올리기 전에 `sysctl -w net.ipv6.conf.ccmni0.disable_ipv6=1`을 하고, NetworkManager나 systemd-networkd가 이 장치를 관리하지 않게 하십시오.

## 5. ADC 응답과 사용자 공간이 줄 값

채널 표(벤더 `g_adc_info[]`, ADC:1761-1852 순서, ADC_CHANNEL_MAX 16 = ADCH:47). 이 기기의 overlay(DTBO:1542-1548)에 세 속성이 있고 기본 DTS에는 `mediatek,adc_channel` 노드가 없습니다.

| 순번 | 이름 | 채널 | 출처 |
|---|---|---|---|
| 0 | `ADC_RFTMP` | 0 | DTBO:1544 `mediatek,temperature0`, ADC:1763-1768 |
| 1 | `ADC_APTMP` | 1 | DTBO:1545 `mediatek,temperature1`, ADC:1770-1775 |
| 2 | `ADC_FDD_Rf_Params_Dynamic_Custom` | 2 | DTBO:1546, ADC:1777-1786 |
| 3-15 | 빈 이름 | 0 | 정적 0 초기화 |

이름 검색은 벤더와 같이 `strncmp(요청, 표 이름, 요청 길이)`이고 처음 일치한 항목을 돌려줍니다(ADC:517-535). 그래서 요청 길이가 0이면 0번 항목, 이름 앞부분만 보내도 일치합니다. 요청이 NUL 바이트로 시작하면 빈 이름 항목(채널 0)과 일치합니다. 모두 벤더와 같습니다.

RPC 응답

| op | 벤더 동작 | 이 드라이버 |
|---|---|---|
| 0x4003 GET_ADC_NUM | `get_md_adc_info(name, len)`, 음수면 -5. 응답 두 칸 모두 같은 값 (PRPC:592-608) | 표 검색. 없으면 -5 |
| 0x4007 GET_ADC_VAL | `get_md_adc_val(num)` 한 번 (PRPC:818-831) | `adc_raw[num]`. 없거나 0..4095 밖이면 -1과 `dev_err`. num이 16 이상이면 -1(벤더는 배열 밖을 읽음) |
| 0x4009 GET_GPIO_ADC, ADC 부분 | PIN과 VALUE 둘 다: 이름으로 채널을 찾고, 찾으면 adcChNum과 adcChMeasCount번 읽은 합. PIN만: 채널. VALUE만: 요청의 adcChNum으로 합 (PRPC:420-443, 483-506). 출력 초기값은 0x0f로 채움 (PRPC:864, 878) | 같음. 합은 `값 x 횟수`(u32, 2^32로 나눈 나머지). 횟수만큼 반복하지 않음 |

값의 단위: `get_md_adc_val`이 돌려주는 것은 `IMM_GetOneChannelValue`의 `*rawdata`, 즉 AUXADC 데이터 레지스터의 12비트 원시 코드 한 개입니다(ADC:347-350, PRPC:82-90). 보정(cali)은 `data[]`에만 들어가고 원시값에는 들어가지 않습니다(ADC:351). 밀리볼트가 아닙니다. 0x4009는 이 원시 코드를 모뎀이 정한 횟수만큼 더한 합입니다. 드라이버가 없으면 벤더는 -1을 돌려줍니다(PRPC:84-90).

사용자 공간이 할 일: 메인라인 `mt6577_auxadc`(auxadc@11001000, `mediatek,mt8183-auxadc`)는 원시값을 내보내지 않고 `in_voltageN_input`(처리값)만 냅니다. 처리값은 `원시 x 1500 / 4096`을 내림한 밀리볼트입니다(IIO:91-92, 193-207; mt8183은 mt8173 호환이라 보정 없음으로 읽힘, 6.18에서 다시 확인 필요). 그러므로 채널 N마다

```
mv=$(cat /sys/bus/iio/devices/iio:deviceX/in_voltageN_input)
raw=$(( (mv * 4096 + 1499) / 1500 ))     # 올림, 오차 약 2.7코드 이내
```

로 원시 코드를 되돌리고, 1c 전에(모뎀이 RPC를 1d에서 받으므로 늦어도 1d 전에)

```
echo <raw0>,<raw1>,<raw2> > /sys/module/cosmo_md1/parameters/adc_raw
```

를 씁니다. `iio:deviceX`는 `name` 파일이 auxadc인 장치입니다. 채널 0은 RF 온도 NTC, 1은 AP 온도, 2는 RF 매개변수 선택용 전압으로 보입니다(이름에서의 추정이며 회로도로 확인하지 않음). 지금까지 기록(md1-fs2.txt 등)에서 모뎀이 0x4003/0x4007/0x4009를 물은 적은 아직 없습니다. 무선을 켜면 물을 수 있습니다.

## 6. 첫 데이터 베어러를 위한 AT 순서 (MRE 그대로)

MRE는 같은 6293 세대(MT6739, MOLY.LR12A.R2.MP.V96.6)의 기록이고 이 기기는 MOLY.LR12A.R3.MP.V145.3입니다. 명령 자체는 MRE:332-338(LineageOS RIL에서 잡은 순서)과 MRE:347(ModemManager 순서)을 그대로 옮깁니다. APN `internet`은 그쪽 통신사 값이므로 이 기기의 SIM에 맞는 값으로 바꿔야 합니다.

| 순서 | 명령 | MRE의 설명 | 무선 송신 여부 |
|---|---|---|---|
| 1 | `ATE0` | 에코 끄기 (MRE:347) | 아님 |
| 2 | `AT+CMEE=1` | 오류 번호 형식 (MRE:347) | 아님 |
| 3 | `AT+CPIN?`, `AT+CFUN?`, `AT+ERAT?`, `AT+ESIMS?`, `AT+CEREG?`, `AT+CGREG?`, `AT+COPS?`, `AT+CGATT?` | 조회 | 아님(조회만) |
| 4 | `AT+EBOOT=0` | ModemManager가 보냄. 뜻은 MRE에 없음 (MRE:347) | 알 수 없음. 보내지 않아도 됨(LineageOS RIL 순서에는 없음) |
| 5 | `AT+EFUN=0` | "SIM on" (MRE:347) | MRE에 따르면 SIM 전원만 |
| 6 | `AT+CFUN=1` | 무선 켜기. SIM READY와 망 등록 (MRE:324, 347) | **켬. 여기서부터 송신** |
| 7 | `AT+EIFCONFIG=3`, `AT+EIAREG=1`, `AT+EDALLOW=1` | 데이터 설정. CFUN=1 바로 뒤에 보냄 (MRE:332, 355). `AT+EIAREG=1`은 CME 100이 나와도 무해 (MRE:347). GSM 상태에서 `AT+EDALLOW=1`이 AT 채널을 한 번 멈추게 한 기록 있음 (MRE:348) | 설정. 단 EDALLOW는 데이터 허용이라 등록 상태에 영향 |
| 8 | `AT+CGATT=1` | LTE 패킷 접속 (MRE:347). CLDMA 없이 이 명령에서 모뎀이 errc_chm_main.c:8554에서 죽었음 (MRE:326), CLDMA를 돌리면 접속 성공 (MRE:330). GSM 상태에서 AT 채널이 멈춘 기록 2번 (MRE:348) | **송신(접속 절차)** |
| 9 | `AT+EAPNSET="internet",1,"internet","internet"`와 MRE:333의 두 번째 `+EAPNSET` | APN 표. 이 기기 NVRAM에 이미 있으면 `CME ERROR: 5841` (MRE:348) | 설정 |
| 10 | `AT+EIAAPN="internet",0` | 초기 접속 APN (MRE:334) | 설정(접속 중이면 재접속을 부를 수 있음, MRE에 기록 없음) |
| 11 | `AT+EAPNACT=1,"internet","default",0` | PDN 활성화. `+EIF: 100, ifup, 1, <ipv4>, 0`, `+EIF: 100, mtu, 1500`, `+CGEV: ME PDN ACT 0` (MRE:335) | **송신(PDN 활성화)**. 이 뒤에 RPC 0x400d가 옴 (MRE:338) |
| 12 | `AT+EPDN=0,"ifst",20` | `+EPDN: 0, "new", 1, 100, 1500, 1, "<ipv4>"` (MRE:336) | 조회에 가까움 |
| 13 | `AT+EIF=100,"ifst","up",1` | 인터페이스 확인. 이것 전에는 모뎀이 상향은 받되 하향을 보내지 않음 (MRE:337, 339) | 설정 |
| 14 | 호스트: `ip addr add <ipv4>/32 dev ccmni0`, `ip link set ccmni0 up`, 라우트 | (MRE:340) | 여기서부터 AP가 데이터를 보냄 |

1에서 6 전, 1에서 3 단계 없이 `AT+EAPNACT`가 실패하는 기록(MRE:339), `AT+EGTYPE=1`이면 CFUN=1 뒤 약 15초에 자동 접속(MRE:356), 무선 끄기는 `AT+CFUN=4`(SIM 유지, MRE:357)와 `AT+CFUN=0`(SIM도 끔)도 참고하십시오. 무선을 켜는 명령은 6(`+CFUN=1`), 8(`+CGATT=1`), 11(`+EAPNACT`)이고, `+EGTYPE=1`은 다음 CFUN=1 때 자동 접속을 켭니다. 나머지는 조회 또는 설정입니다. 인터페이스 id 100은 "100 x n + ccmni 번호"에서 n=1, ccmni0입니다(MRE:338).

권장 시점: `net` 단계(또는 `cldma_early=1`)로 CLDMA가 돌고 있고 `status`에 `rxq0`와 `CLDMA: ... started running`이 보일 때만 6 이후를 보내십시오. MRE:326의 사고는 CLDMA 없이 8을 보냈을 때입니다.

## 7. 확실하지 않은 것

1. 늦은 CLDMA 시작(`net`)을 모뎀이 받아들이는지. 벤더는 늘 HS1 전에 시작합니다. 받아들이지 않으면 `cldma_early=1`로 벤더 순서를 쓰십시오(그 경우 1b에서 HS1이 이전처럼 오는지가 첫 확인 대상).
2. 6293 하드웨어가 SO_CFG/UL_CFG bit 6 없이 상위 4비트를 쓰는지(3절). 확인 전에는 `cldma_dma_bits=32` 권장.
3. ACK 큐(TX q1)와 IMS 큐(q3)를 모뎀이 언제 비우는지. 벤더 기록(PCL 4절 [L])은 q0, q1 사용을 보여 줌.
4. TX에 TBD 하나만 쓰는 것. 벤더 6293은 늘 BD 방식이며 여기서도 BD 방식이지만 BD가 1개입니다. 선행 연구는 BD 없는 평범한 TGPD로도 동작했다고 기록(MRE:330, PCL 3.4).
5. `IP_BUSY`(PD+0x860) 각 비트의 뜻, L3 상태 비트의 뜻은 소스에 없음(PCL 7.4와 같음).
6. 인터럽트 줄이 레벨 high인데 L3 오류 상태를 ISR에서 지우지 않는 것(벤더와 같음). 오류가 계속 서 있으면 폭주 방지 장치가 줄을 끌 수 있음.
7. RX 작업을 순서 보장 워크큐 하나에서 TX 완료와 함께 돌림. 벤더는 hi 태스크릿과 큐별 워크큐. 처리량은 낮을 수 있음.
8. `md1_cl_send`에서 TX 시작/재개를 `cl_lock` 안에서 레지스터로 함. 벤더와 같은 잠금 범위지만, 넷 송신이 softirq에서 돌기 때문에 지연이 생길 수 있음.
9. ADC: 메인라인 IIO 처리값에서 원시 코드를 되돌릴 때 생기는 오차(최대 약 3코드). 채널 2의 실제 용도. 6.18의 `mt6577_auxadc`가 mt8183에서 보정을 적용하는지(적용하면 되돌린 값이 벤더 원시값과 조금 다름).
10. LK 태그 검증 규칙은 이 문서가 정한 것입니다(벤더는 검증하지 않음). 살아 있는 블록이 모뎀 실행 뒤 우연히 검증을 통과하는 경우는 고려하지 않았습니다. 펌웨어 덤프는 이 기기의 단계 0 값이므로 다른 기기나 LK가 바뀐 뒤에는 쓰면 안 됩니다.
11. 6.18 API: `DEV_STATS_INC/ADD`, `alloc_netdev_mqs`, `ndo_select_queue`(sb_dev 인자), `netif_rx`(프로세스 문맥 허용), `debugfs_create_blob`, `request_firmware_direct`, `platform_get_irq_byname_optional`는 6.4 트리에서만 확인했습니다. 컴파일하지 않았습니다.
12. `md1_status_show`가 이제 `md->lock`을 잡으므로 단계 실행 중에는 `cat status`가 기다립니다.
13. 인터페이스를 올리면 커널이 IPv6 패킷을 스스로 보냄(4절). 이것도 "사용자 공간이 올린 뒤"이므로 과제 조건은 지키지만, 원치 않으면 `disable_ipv6`.

## 8. 기기 로그에서 볼 것

### probe

- `CLDMA: AO/PDN mapped, IRQ <n> (disabled), DMA mask 36 bits`(또는 32). 없으면 그 앞의 경고가 이유를 말합니다. 넷 경로만 막히고 나머지는 이전과 같습니다.
- 부팅 직후: `LK tags: using the live block`. 모뎀을 한 번 돌린 뒤 다시 로드했을 때: `LK tags (live block): tag <i> ... does not validate` 다음에 `LK tags: using the firmware file cosmo-md1-lk-tags.bin ...`. 둘 다 실패하면 `neither the live block nor /lib/firmware/... is usable`이고 1a가 거부합니다. 펌웨어 파일은 `device-info/lte-stage0/lk-ccci-tags.bin`(3016바이트)을 `/lib/firmware/cosmo-md1-lk-tags.bin`으로 복사해 둡니다. 새 덤프는 부팅 직후 `cat /sys/kernel/debug/cosmo-md1/lk_tags_live > 파일`로 얻습니다.

### 1b (`cldma_early=1`일 때만 달라짐)

- `CLDMA: rings allocated: 4 TX queues x 256 TGPD+TBD, RX q0 512 RGPD x 3584 bytes; TX ring q0 at <주소>, RX ring at <주소>`
- `W CLDMA_AO+0x418 = 0x00000e00 [CLD:1718]`, `CLDMA reset: SO_CFG 0x...1` (bit 0이 1이어야 함)
- 시작 쓰기들, 그리고 `CLDMA started: SO_STATUS 0x1 UL_STATUS 0x0 L2TIMR0 0x...000 L2RIMR0 0x...0 SO_CFG 0x...1`. SO_STATUS bit 0이 0이면 RX 큐가 서지 않은 것입니다. 이때 `dump`의 `SO_CUR`, `SO_ERR`, `DMA_ERR`와 4MSB 줄(`CLDMA 4MSB: ...`)을 보십시오.
- 그 뒤 HS1이 이전처럼 와야 합니다(NOTES.md 1b: 55 ms 안팎). 오지 않으면 CLDMA가 원인 후보이므로 `cldma_early=0`으로 돌아가십시오.

### net

- `net: CLDMA reset and started late ...`(늦은 시작일 때), 위와 같은 시작 로그, `net done: ccmni0 registered (raw IP, MTU 1500, TX q0 / ACK q1, down)`.
- 이 시점에 모뎀 쪽 반응은 없을 수 있습니다. `status`의 `CLDMA: hw ok, ... started running, active tx 0xf rx 0xf, irqs 0`.
- 실패: `allow_net is 0`, `needs 1d done, HS2 seen`, `rings not available`.

### AT로 무선과 베어러를 켠 뒤

- `RPC LHIF mapping: net_if 0 lhif_q 2`와 `remap port ccmni0 Tx to cldma0, ACK to cldma1`.
- `CLDMA rx: len <n> lhif <4바이트> (pdcp .. flow .. f .. netif 0 nw_type ..) <IP 헤더 앞부분>`. netif가 0이 아니면 `has no ccmni port in this draft: dropped`.
- `ccmni0 up`, 그 다음 처음 송신에서 `CLDMA: first TX, UL_START_CMD = 0xf`, `CLDMA tx q0: netif 0 len ...`.
- 나쁜 신호: `CLDMA Tx error` 또는 `CLDMA Rx error`(L3 값 기록), `CLDMA: interrupt storm`, `bad length`, `out of memory`. 모뎀 쪽에서는 control 채널의 예외 메시지, MD WDT, 또는 CCIF 채널 20(peer wakeup)이 쏟아지는 것(이 드라이버는 채널 20을 따로 로그하지 않으므로 `/proc/interrupts`의 ccif1 횟수가 빠르게 느는지로 봄, MRE:326). 메모리 이상(무작위 oops)이 보이면 즉시 끄고 `cldma_dma_bits=32`로 다시 시도하십시오.
- `status`의 `txq0 budget`이 256에서 줄었다가 돌아오는지, `freed`가 `sent`를 따라가는지, `rx`가 느는지.

### off와 모듈 제거

- `ccmni0 (ccmni0) unregistered`가 맨 먼저.
- 기존 끄기 로그 다음에 `CLDMA clear: RX status 0x0 IP_BUSY 0x0 after 0 wait(s)`(대기가 5번이면 벤더 문구 "wait md tx done failed"를 덧붙임), 정지 쓰기들, `CLDMA stopped: UL_STATUS 0x0 SO_STATUS 0x0`, `CLDMA after hardware reset (0): UL_STATUS 0x0 SO_STATUS 0x0`, `CLDMA: freeing rings (...)`.
- `rings LEFT ALLOCATED (leaked)`가 보이면 하드웨어를 멈췄다고 확신할 수 없어 메모리를 일부러 남긴 것입니다. 재부팅하십시오.
- 트래픽 중에 `off`: 넷 장치 해제가 진행 중인 송신을 기다린 뒤 끝나고, RX는 `nodev`로 버려지고, 그 뒤 위 순서대로 멈춥니다.

## 9. 이전 문서에서 틀렸거나 낡은 것

- `cosmo-md1.dtsi`의 주석 "AP_CLDMA_AO ... not used by the draft", "CLDMA, not requested"는 이제 맞지 않습니다. 장치 트리는 이미 기기에 들어가 있으므로 고치지 않았습니다.
- `cosmo-md1.c` 6-7줄 "1d, fs and at have never been compiled or loaded"는 NOTES.md(1d, fs, at 실행 기록)와 맞지 않습니다. 동작과 무관한 주석이라 그대로 두었습니다.
- 과제 설명의 "TX with the CCCI header the vendor puts in front"와 "RX demux by channel"은 6293 CLDMA에는 해당하지 않습니다. 헤더는 HIF에서 떼어지고(CLD:2082-2085, 2159-2161) netif만 TGPD로 가며, RX는 lhif_header의 netif로 나눕니다(CLD:558-562, PROX:905-910). 6293에서 CLDMA RX 순번 검사는 하지 않습니다(CLD:602-605).
- 과제 설명의 "4GB-mode bits": 6293 경로에는 그런 비트 쓰기가 없습니다(3절).
- 2차 코드의 RPC 0x400d 주석 "TODO (CLDMA, out of scope)"와 1b의 "if HS1 never comes, this is suspect one"은 해소되었습니다.
