# cosmo-md1 2차 초안 검토 문서 (링 송신, 1d, fs, at)

작성일 2026-11-30. 대상은 같은 디렉터리의 `cosmo-md1.c`(1차 초안에 이어 붙임)와 새로 만든 `ref/dtbo-entry0.dts`입니다. `Makefile`은 바꾸지 않았습니다. 컴파일하지 않았고 기기에 올린 적도 없습니다. 1차 초안의 내용은 `REVIEW.md`에 그대로 있습니다.

## 0. 개요

### 0.1 출처 약칭

1차 약칭(PLAT, SYS1, MODEM, HIFC, RBUF, FSM, COMH, CORE 등)은 그대로 씁니다. 새로 쓰는 약칭은 아래와 같고, 벤더 파일은 모두 `src-kernel-4.4/drivers/misc/mediatek/` 아래입니다.

| 약칭 | 파일 |
|---|---|
| RBUFH | eccci/hif/ccci_ringbuf.h |
| HIFI | eccci/hif/ccci_hif_internal.h |
| HIFP | eccci/mt6771/ccif_hif_platform.h |
| PCFG | eccci/port/port_cfg.c |
| PROX | eccci/port/port_proxy.c |
| PCHR | eccci/port/port_char.c |
| PRPC | eccci/port/port_rpc.c |
| PRPCH | eccci/port/port_rpc.h |
| PSYS | eccci/port/port_sysmsg.c |
| POLL | eccci/fsm/ccci_fsm_poller.c |
| CFG | eccci/mt6771/ccci_config.h |
| DTS | `src-kernel-4.4/arch/arm64/boot/dts/mediatek/mt6771.dts` |
| DTBO | `work/lte-driver/ref/dtbo-entry0.dts` |
| FSD | `work/lte-prior-art/ccci-fsd/src/main.rs` |

`ref/dtbo-entry0.dts`는 `device-backup/dtbo.img`(안드로이드 DT 테이블, 항목 3개)의 0번 항목을 도커 안의 dtc로 디컴파일한 결과입니다. 세 항목은 크기(54231바이트)와 디컴파일 결과가 모두 같았습니다. 줄 번호를 인용하므로 이 파일은 손대지 않아야 합니다.

### 0.2 새 단계와 순서

| 명령 | 조건 | 하는 일 |
|---|---|---|
| `1d` | 1c 완료, WDT와 예외 없음 | RPC 응답을 켜고, 1c 이후 쌓아 둔 RPC 요청에 차례로 답함. 이후 RPC는 도착 즉시 답함. HS2는 언제 오든 로그로 남김 |
| `fs` | `allow_fs=1`, 1d 완료 | `/dev/ccci_fs`(misc, 0600) 등록 |
| `at` | `allow_at=1`, fs 완료 | `/dev/cosmo_md1_at`(misc, 0600) 등록 |
| `off` | 언제든 | 맨 먼저 송신 중지, 두 장치 제거, 대기 중인 읽기와 쓰기를 `-EIO`로 깨움, 큐 비움. 그 다음은 1차 초안의 끄기 순서 그대로 |

단계는 한 줄로 이어집니다. at은 fs가 끝나야 됩니다(과제 지시 "앞 단계가 끝나야 다음 단계"를 그대로 따름). FS를 쓰지 않고 AT만 보려면 이 순서를 바꿔야 합니다.

새 모듈 파라미터는 네 개입니다. `allow_fs`(기본 0), `allow_at`(기본 0), `log_traffic`(기본 1, 0이면 FS와 AT 패킷 한 개마다 남기는 로그를 끔. RPC, 제어, 시스템 메시지는 항상 기록), `rpc_tx_timeout_ms`(기본 1000, 커널이 보내는 패킷이 링 자리를 기다리는 최대 시간).

### 0.3 1c와 수신 경로에서 바뀐 것

과제 지시대로 전원, PLL, 리셋, HS1 경로와 1c의 순서는 건드리지 않았습니다. 아래 다섯 군데만 덧붙였습니다.

1. `md1_stage_1c` 시작부(공유 메모리 검사 뒤, 런타임 데이터 버퍼 할당 전)에서 `md1_ext_prepare`를 부릅니다. FS 포트와 AT 포트 객체를 만들고, 송신 시퀀스 번호와 송신 쓰기 포인터 사본을 0으로, 수신 시퀀스 번호를 -1로 초기화합니다. 도어벨 전에 해야 1c 직후 들어오는 FS 패킷을 잃지 않습니다.
2. 1c가 성공하면 `tx_ok`를 켭니다. 1d 전에는 이 경로를 쓰는 코드가 없습니다. 1c가 실패하면 `md1_ext_teardown`으로 1번을 되돌립니다.
3. `md1_ring_rx`는 패킷을 64바이트까지만 복사하던 것을 최대 4096바이트(`MD1_RX_MAX`)까지 복사해 `md1_dispatch`로 넘깁니다. 검증 순서와 읽기 포인터 갱신은 그대로입니다. 포트 큐가 가득 차면 읽기 포인터를 옮기지 않고 패킷을 링에 남겨 둡니다. 로그 줄에 seq와 assert 비트가 추가되었습니다. 64개를 연달아 처리하면 같은 큐를 다시 보도록 작업을 다시 예약합니다(HIFC:546-551, 563-565).
4. 예외 채널(CCIF 16~19)을 보면 `md_ee`를 켭니다. 이후 송신은 모두 거부됩니다.
5. `md1_power_off` 맨 앞(첫 상태 로그 직후)과 `md1_remove`에서 `md1_ext_teardown`을 부릅니다.

## 1. 링 송신(AP에서 MD로) 알고리즘

### 1.1 링 구조 (1차 초안이 만든 그대로)

큐마다 smem 안에 `[0xEE0000EE 0xEE0000EE][rx read, rx write, rx length, tx read, tx write, tx length][rx 버퍼][tx 버퍼][0xFF0000FF 0xFF0000FF]` 순서로 놓입니다(RBUF:137-171, RBUFH:26-34). tx 버퍼의 시작은 `buffer + rx_control.length`입니다(RBUF:225). AP는 tx write를 쓰고 MD는 tx read를 씁니다. 큐 크기는 HIFC:126-132의 6293 값입니다(tx: 128K, 40K, 8K, 40K, 20K, 20K, 64K, 0).

### 1.2 단계별 대조

| 순서 | 이 초안 (`md1_ring_tx_locked`, `md1_tx`) | 벤더 (파일:줄) | 차이 |
|---|---|---|---|
| 1 | 큐 번호 0~7, 길이가 CCCI 헤더 16바이트 이상인지 확인 | HIFC:856-869 (qno 0xFF 또는 7 초과 거부) | 16바이트 하한은 추가 |
| 2 | `tx_lock`(뮤텍스)을 잡고 `tx_ok`, `md_ee`, `wdt_fired`, `rings_ready`, 큐 tx 길이 0 아님, 큐 정지 아님을 확인 | HIFC:873 `tx_lock` 스핀락. 상태 검사는 PROX:695-709 | 벤더는 큐마다 스핀락, 이 초안은 전체에 뮤텍스 하나. 잠금을 잡은 채 잠들지 않음 |
| 3 | smem에서 tx read, tx write, tx length를 읽음 | RBUF:181-183 | 같음 |
| 4 | length가 만든 값과 같은지, read가 length 미만이고 8의 배수인지, write가 이 드라이버가 마지막으로 쓴 값과 같은지 확인. 어긋나면 그 큐의 송신을 멈춤 | 없음 | 추가. MD가 바꿀 수 있는 값은 tx read뿐이므로 나머지는 사본과 비교 |
| 5 | 패킷 길이가 length보다 크면 `-EINVAL` | RBUF:184-187 | 같음 |
| 6 | 필요 크기 = (길이 + 8 + 8)을 8의 배수로 올림 | RBUF:188-190 | 같음 |
| 7 | 빈 공간 = read와 write가 같으면 length-1, read가 작으면 length-write-1+read, 크면 read-write-1 | RBUF:191-198 | 같음 |
| 8 | 필요 크기가 빈 공간보다 작아야 씀(같으면 못 씀). 못 쓰면 `-EAGAIN` | RBUF:205, 220-221, HIFC:875 | 같음 |
| 9 | 채널이 256 미만이면 seq = 채널별 카운터, 카운터 += 1 (15비트에서 0으로 돌아감), assert 비트 1. 채널이 33(RPC_TX)이나 15(FS_TX)이고 HS2를 이미 받았으면 assert 0. 헤더 셋째 워드 = 채널 + seq<<16 + assert<<31 | HIFI:93-108 (`seq_nums[OUT][ch]++`, short 배열이라 15비트 필드에서 0으로 돌아감). 쓰기 직전에만 증가(HIFC:875-880) | 벤더 상한은 `CCCI_MAX_CH_NUM`(약 190). 이 초안이 보내는 채널은 1, 3, 12, 15, 33뿐이라 결과가 같음 |
| 10 | write 위치에 `[0xAABBAABB, 길이]` 8바이트, 끝을 넘으면 앞으로 감아 씀 | RBUF:226-231 | 같음 |
| 11 | write += 8, length 이상이면 length를 뺌 | RBUF:229-231 | 같음 |
| 12 | 패킷(CCCI 헤더 포함) 전체를 감아 씀 | RBUF:232 | 같음 |
| 13 | 8바이트 정렬을 위한 남는 바이트를 0으로 채움 | 없음(이전 내용이 그대로 남음) | 추가. MD는 이 바이트를 읽지 않음 |
| 14 | write += 길이를 8의 배수로 올린 값, 감기 | RBUF:234-237 | 같음 |
| 15 | `[0xCCDDEEFF, 0xCCDDEEFF]` 8바이트, write += 8, 감기 | RBUF:238-242 | 같음 |
| 16 | `mb()` 뒤 smem의 tx write 갱신, 사본도 갱신 | RBUF:247-249 | 같음 |
| 17 | AP_CCIF BUSY 레지스터의 비트 q가 서 있으면 도어벨을 건너뛰고 로그만 남김. 아니면 BUSY에 `BIT(q)`, TCHNUM에 q | md_ccif_send HIFC:592-607, 채널 번호 H2D_RINGQ0+q = q (HIFP:43-64) | 같음. 건너뛸 때 벤더도 0을 돌려줌 |
| 18 | 자리가 없을 때: 비차단이면 `-EAGAIN`. 차단이면 잠금을 풀고 2 ms 쉬고 다시 시도. 사용자 쓰기는 시그널이나 teardown까지, 커널이 보내는 응답은 `rpc_tx_timeout_ms`까지 | HIFC:922-959 (흐름 제어 없는 6771에서는 쉬지 않고 무한 재시도, 비차단은 `-EBUSY`를 PROX:284-285가 `-EAGAIN`으로 바꿈) | 대기 방식과 상한이 다름 |

### 1.3 경계와 잠금

- 쓰는 모든 위치는 `pos < length`, 쓰는 크기는 `n <= length`이므로 감아 쓰기가 tx 버퍼 밖으로 나가지 않습니다. 모든 위치가 8의 배수이고 큐 크기가 8의 배수라서 벤더의 한 번 빼기 감기와 결과가 같습니다.
- 잠금 순서는 `md->lock`, `rx_lock`, `tx_lock` 순입니다. 수신 작업은 `rx_lock`을 잡은 채 RPC 응답을 보내므로 `tx_lock`을 그 안에서 잡습니다. teardown은 `tx_lock`을 잠깐 잡아 `tx_ok`를 끈 뒤 놓고 나서 `rx_lock`을 잡으므로 겹쳐 잡지 않습니다.
- 송신 중인 쪽은 `tx_lock`을 잡은 채 잠들지 않으므로 off는 길어야 한 번의 링 쓰기만큼 기다립니다.
- 1c의 런타임 데이터는 SRAM 경로로 가고 시퀀스 번호를 올리지 않습니다(HIFC:1218-1240). 그래서 링으로 가는 첫 제어 채널 패킷의 seq는 0입니다.
- 수신 쪽 시퀀스 검사(HIFI:110-133)는 로그만 남깁니다. 벤더는 어긋나면 MD를 강제 assert 시킵니다. HS1의 seq(0)를 채널 0의 초기값으로 넣어 벤더와 같은 상태에서 시작합니다(HIFC:275-276).
- 1차 초안의 런타임 데이터는 MISC_INFO_CCCI에 시퀀스 검사 비트를 켜서 보냅니다(REVIEW.md 8번). 그래서 MD가 우리 송신 seq를 검사합니다. 선행 드라이버는 이 비트를 끄고 seq를 넣지 않았는데, 이 초안은 비트를 켠 채 벤더대로 seq를 넣습니다. MD가 seq 오류를 보면 CCIF 채널 21로 알려 오고 로그에 `MD reports AP sequence error`가 찍힙니다.

## 2. RPC op 표

### 2.1 공통 처리 (rpc_msg_handler, PRPC:1048-1147)

수신 검사: 패킷 길이 2048 초과면 버림(PRPC:1063-1066). `header.reserved`(버퍼 번호)가 2 초과이거나 `para_num`이 6 초과면 버림(PRPC:1067-1072). 인자마다 길이가 패킷 길이 이상이면 버림(PRPC:1078-1081), 누적 길이가 2048을 넘으면 버림(PRPC:1082-1086). 이 초안은 여기에 세 가지를 더했습니다. 24바이트 미만 패킷 버림, 인자의 길이 칸이 패킷 밖이면 버림, 인자 데이터가 패킷 밖이면 버림. 벤더는 마지막 두 경우에 패킷 밖을 읽습니다.

응답 형식: 받은 헤더의 `data[0]`과 `reserved`를 그대로 두고, `data[1]` = 응답 전체 길이(헤더 포함), 채널 33(PRPC:1131-1133). op는 `op | 0xFFFF0000`(PRPC:1101), 이어서 인자 수와 인자마다 [길이 4바이트][데이터, 4바이트 정렬]. 큐 1로 보냅니다(PCFG:137-140). 벤더는 응답을 요청 skb 안에서 만들고 정렬용 남는 바이트에 예전 내용이 남는데, 이 초안은 0으로 채웁니다.

0x400F만 커널 포트가 아니라 사용자 공간 `ccci_rpc` 포트로 갑니다(PRPC:1194-1251의 recv_match). 이 초안에는 사용자 공간 데몬이 없으므로 로그만 남기고 답하지 않습니다. 그 밖의 모든 op는 커널 helper가 받고, 모르는 op에는 벤더처럼 `FS_NO_OP`(-1) 인자 한 개로 답합니다.

이 플랫폼에서 컴파일되는 분기: `FEATURE_RF_CLK_BUF`, `FEATURE_INFORM_NFC_VSIM_CHANGE`, `CONFIG_MTK_TC1_FEATURE`, `ENABLE_GPIO_FORMAT_SPEC`는 4.4 트리 어디에서도 정의하지 않습니다(`grep` 결과 정의하는 Makefile이나 헤더 없음). 그래서 0x4008, 0x400A는 default 분기, GPIO 번호는 `of_get_named_gpio` 분기를 씁니다.

### 2.2 op별 표

"보드 데이터 없음"은 벤더가 데이터가 없을 때 돌려주는 실패 값을 그대로 쓴다는 뜻입니다.

| op | 이름 | 모뎀이 보내는 것 | 벤더가 돌려주는 것과 출처 | 이 초안이 이 보드에 돌려주는 것과 이유 | 확신도 |
|---|---|---|---|---|---|
| 0x2001 | CPSVC_SECURE_ALGO | 미상 | helper의 switch에 없음. default: 인자 1개 `-1` (PRPC:1035-1041) | 같음 | 높음 |
| 0x2002 | GET_SECRO | 미상 | 같음 | 같음 | 높음 |
| 0x4001 | GET_TDD_EINT_NUM | 이름, 길이 | 인자 수 2~6이 아니거나 이름 길이 0이면 `-2` 두 번(PRPC:559-572, 613-619). 아니면 `get_td_eint_info`가 항상 -1이라 `-5` 두 번(PRPC:93-96, 582-585, 602-608) | 같음 | 높음 |
| 0x4002 | GET_GPIO_NUM | GPIO 이름, 길이 | 변환표(PRPC:51-62)를 먼저 보고, 노드 `mediatek,gpio_usage_mapping`에서 이름의 속성을 찾아 둘째 셀(MD 쪽 번호)을 두 번(PRPC:121-178, 586-608). 없으면 `-5` 두 번 | 노드 내용은 dtbo fragment@48(DTBO:1887-1899): GPIO_SIM2_SIO 0x23, GPIO_SIM2_SRST 0x24, GPIO_SIM2_SCLK 0x25, GPIO_SIM1_SCLK 0x26, GPIO_SIM1_SRST 0x27, GPIO_SIM1_SIO 0x28, GPIO_SIM1_HOT_PLUG 0x2f. 이 이름이면 그 번호, 아니면 `-5`. 변환표의 FDD 밴드 핀 이름은 dtbo에 없어 `-5` | 중상. 스톡 기본 DTB의 같은 노드에 다른 속성이 더 있을 가능성은 확인 못 함 |
| 0x4003 | GET_ADC_NUM | ADC 채널 이름, 길이 | AUXADC 드라이버의 이름표에서 채널 번호(PRPC:98-106, mtk_auxadc.c:517-535). 이름표는 DT `mediatek,adc_channel` | `-5` 두 번(CONFIG_MTK_AUXADC가 없을 때의 벤더 값, PRPC:103-104). 이 보드 dtbo에는 temperature0 0, temperature1 1, adc_fdd_rf_params_dynamic_custom_ch 2가 있으나(DTBO:1537-1550, fragment@34) 값 읽기를 할 수 없어 번호만 알려 주면 뒤따르는 값 요청에 엉터리를 주게 됨. 5절 참조 | 중. 벤더 실제 응답과 다를 수 있음 |
| 0x4004 | GET_EMI_CLK_TYPE | 인자 없음 | 인자가 있으면 `-2` 세 번, 없으면 `get_dram_type_clk`가 -1이라 `-5` 세 번(PRPC:203-206, 622-664) | 같음 | 높음 |
| 0x4005 | GET_EINT_ATTR | 이름(예 "MD1_SIM1_HOT_PLUG_EINT", 길이 0x17), 이름 길이 4바이트, 질의 종류 4바이트 | 인자 수 3~6이 아니거나 이름 길이 0이면 `-2` 두 번. 종류 7 이상이면 `-12` 두 번. 이름이 있는 노드와 맞고 값이 0 이상이면 `[0][값]`, 아니면 `-11` 두 번(PRPC:246-342, 666-729) | SIM1 노드는 dtbo fragment@66(DTBO:2075-2087)의 셀로 벤더 변환을 그대로 계산: 종류 0 번호 0, 1 디바운스 100000/1000 = 100, 2 극성 0, 3 감도 0(interrupts 둘째 셀 8 = LEVEL_LOW), 4 소켓 종류 0, 5 dedicated 0, 6 src_pin 1. SIM2는 DTS:4310-4311의 빈 노드라 모든 값이 `-12`가 되어 결과 `-11`. SIM3, SIM4는 노드 없음, `-11` | 중상. 기본 DTB에 노드가 있다는 근거는 LK가 오버레이의 `__fixups__` 라벨을 못 찾으면 멈춘다는 점(bin/lk-stock-dtbo.py 머리말)뿐 |
| 0x4006 | GET_GPIO_VAL | GPIO 번호 | 인자 수 1이 아니면 `-2` 두 번. 아니면 `__gpio_get_value(num)` 두 번(PRPC:64-71, 805-833) | `-1` 두 번. GPIO 레벨을 읽지 않음(pinctrl 없을 때의 벤더 값) | 중. 실제 레벨과 다름 |
| 0x4007 | GET_ADC_VAL | ADC 채널 번호 | AUXADC 측정값 두 번(PRPC:73-91, 805-833) | `-1` 두 번(AUXADC 없을 때의 벤더 값) | 중 |
| 0x4008 | GET_RF_CLK_BUF | clkbuf 입력 | FEATURE_RF_CLK_BUF가 없으므로 default `-1` 한 개(PRPC:730-804는 컴파일 제외) | 같음 | 중상. 실제 Cosmo 빌드가 이 기능을 켰다면 다름 |
| 0x4009 | GET_GPIO_ADC | 구조체 하나(157바이트 v1 또는 425바이트 v2) | 크기가 둘 다 아니거나 인자 수 1이 아니면 `-2` 두 번. 아니면 `[0][출력 구조체]`, 출력은 0x0F로 채운 뒤 찾은 GPIO 번호와 값, ADC 번호와 합을 덮어씀(PRPC:384-507, 835-892) | GPIO 번호는 0x4002와 같은 표로 채움. GPIO 값은 -1. ADC 번호는 찾지 못함(0x0F0F0F0F 유지). "값만" 요청이면 합 = 0 - 측정 횟수(벤더가 -1을 횟수만큼 더한 값과 같음, 반복문 없이 계산). 이름은 34바이트 안에서만 길이를 잼(벤더는 strlen) | 중 |
| 0x400A | USIM2NFC | 1바이트 | 기능 꺼짐, default `-1` | 같음 | 높음 |
| 0x400B | DSP_EMI_MPU_SETTING | 미상 | switch에 없음, default `-1` | 같음 | 높음 |
| 0x400D | CCCI_LHIF_MAPPING | {net_if, lhif_q} | 인자 수 1이 아니면 `-2` 두 번. 아니면 ccmni 포트의 큐를 바꾸고(결과 무시) `[0][0]`(PRPC:509-534, 925-954) | `[0][0]`. 큐 변경은 CLDMA가 없어 로그만(TODO) | 높음 |
| 0x400E | DTSI_QUERY | {req, index, 이름 64바이트} | 인자 수 1이 아니면 `-2` 두 번. 아니면 출력 68바이트를 0x0F로 채우고 `mediatek,md_attr_node` 노드에서 u32를 읽어 retValue에 넣음. 노드가 없으면 그대로(PRPC:350-371, 955-983). 응답 `[0][68바이트]` | 노드가 DTS와 DTBO 어디에도 없으므로 `[0][0x0F 68바이트]`. MT6739에서 스톡 커널이 같은 답을 했음(MODEM-RE.md 320줄) | 중상 |
| 0x400F | QUERY_AP_SYS_PROPERTY | 미상 | 커널 포트가 아니라 사용자 공간 ccci_rpcd가 답함(PRPC:1227-1229, 1235-1248) | 답하지 않음, 로그만. 모뎀이 이 답을 기다리면 여기서 멈춤 | 높음(벤더 커널이 답하지 않는다는 점) |
| 0x4012 | TRNG | 4바이트 | 인자 수 1이 아니면 `-2` 두 번. 아니면 ATF SMC(MTK_SIP_KERNEL_GET_RND)로 얻은 난수와 함께 `[0][난수]`(PRPC:984-1009) | `[0][get_random_u32()]`. SMC를 부르지 않음 | 중상. 형식은 같고 난수 출처만 다름 |
| 0x4321 | IT | 임의 | `[1][0xA5A5]`(PRPC:1010-1033) | 같음 | 높음 |
| 그 밖 | | | default `-1` 한 개 | 같음 | 높음 |

모든 요청과 응답은 `RPC #n request`, `RPC #n in[i]`, `RPC #n answer`, `RPC #n out[i]` 줄로 남습니다. 4바이트 인자는 16진수와 부호 있는 10진수, 그보다 긴 인자는 앞 32바이트의 16진수와 인쇄 가능한 글자를 보여 줍니다.

### 2.3 그 밖의 제어 트래픽

| 채널 | 벤더 처리 | 이 초안 |
|---|---|---|
| 0 CONTROL_RX, data[1] 0, reserved가 0x5555FFFF 아님 | HS2. 상태를 READY로 바꾸고 포트에 알림(FSM:268-274, 668-673). 이후 `ccci_md_post_start`가 vcore 요청을 내림(FSM:309, MODEM:595-598) | `control: HS2, MD READY, N ms after 1c` 로그, `hs2_seen` 설정. vcore 처리는 없음 |
| 0 CONTROL_RX, data[1] 4, 5, 6, 8 | 예외 처리기(FSM:674-679) | 로그, `md_ee` 설정, 이후 송신 전부 거부, "run off" 안내. 덤프는 TODO |
| 0 CONTROL_RX, 0x205, 0x207 | C2K 흐름 제어, 하트비트 | 로그만 |
| 0 CONTROL_RX, 그 밖 | `unknown control message`(FSM:700-702) | 같은 로그 |
| 2 SYSTEM_RX 0x114, 0x116 | 같은 reserved로 0x115, 0x117을 SYSTEM_TX로 되돌려 보냄(PSYS:38-50, 140-145). SYSTEM_TX는 READY에서만(PROX:844-845) | 1d 이후이고 HS2 뒤면 같은 방식으로 답함(큐 0, 헤더만, data[0] 0xFFFFFFFF) |
| 2 SYSTEM_RX 0x105 MD_GET_BATTERY_INFO | 배터리 전압(mV)을 답함(PSYS:118-126) | 답하지 않음, 경고 로그. 전압 출처가 없음 |
| 2 SYSTEM_RX 그 밖 | 다른 벤더 드라이버가 등록한 콜백 또는 무시(PSYS:136-169) | 로그만 |
| 67 STATUS_RX | AP가 MD 로거가 있을 때만 폴링하고 응답을 받음(POLL:63-139) | 수신 로그만. AP는 폴링하지 않음 |

## 3. 문자 장치의 동작

### 3.1 공통

- misc 장치, 모드 0600, 동적 minor. 1c에서 객체를 만들고 fs, at 단계에서 등록하며 off에서 제거합니다.
- 1c가 끝난 순간부터 FS(채널 14)와 AT(채널 10) 패킷을 장치가 열리지 않았어도 큐에 넣습니다. 벤더도 FS_RX와 UART2_RX는 여는 사람이 없어도 받습니다(PCHR:167-171).
- 큐 상한은 장치마다 32개(PCHR:31, 77)이고 패킷 하나는 최대 4096바이트이므로 장치 하나가 쓰는 메모리는 약 128 KiB가 상한입니다. 큐가 차면 그 패킷은 링에 그대로 두고 읽기 포인터를 옮기지 않습니다. 벤더가 `-CCCI_ERR_PORT_RX_FULL`일 때 하는 동작과 같습니다(PROX:544-550, HIFC:525-535). 그래서 넘쳐도 잃는 패킷은 없고, 대신 그 큐(FS는 큐 4, AT는 큐 5)의 수신이 멈춥니다. 읽어서 큐가 비면 다시 링을 봅니다(PROX:167-168, 605-613).
- 한 번에 한 프로세스만 열 수 있습니다. 두 번째 열기는 `-EBUSY`(PROX:77-78).
- 닫으면 큐에 남은 패킷을 버립니다(PROX:97-108). 벤더 동작 그대로이며, 데몬을 다시 띄우면 그 사이 도착분은 사라집니다.
- `read()`는 한 번에 패킷 하나만 돌려줍니다. 버퍼가 패킷보다 작으면 앞부분만 주고 나머지는 다음 `read()`에 줍니다(PROX:155-189). 큐가 비었으면 차단(O_NONBLOCK이면 `-EAGAIN`), 시그널이면 `-EINTR`. 복사 실패면 `-EFAULT`이고 패킷은 그대로 남습니다(벤더는 잃음).
- off나 모듈 제거가 시작되면 대기 중인 읽기와 쓰기는 `-EIO`로 깨어나고, 그 뒤의 모든 호출도 `-EIO`입니다. poll은 `EPOLLERR | EPOLLHUP`. 열린 파일이 남아 있어도 포트 객체는 참조 수로 살아 있다가 마지막 close에서 풀립니다. 그래서 장치가 열려 있는 동안 플랫폼 드라이버가 떨어져도 해제된 메모리를 만지지 않습니다. 모듈 자체는 `fops.owner`로 열린 동안 내려가지 않습니다.
- 커널 쪽에서 블록 장치를 열거나 읽는 코드는 없습니다.

### 3.2 /dev/ccci_fs

| 항목 | 이 초안 | 벤더 | ccci-fsd가 기대하는 것 |
|---|---|---|---|
| 채널, 큐 | 수신 14, 송신 15, 큐 4 | PCFG:105-106, PCFG:46 | 채널을 쓰지 않음 |
| `read()` 내용 | CCCI 헤더 16바이트를 포함한 패킷 전체. 헤더만 의미 있는 매직 패킷(data[0] 0xFFFFFFFF)에 데이터가 붙어 오면 16바이트로 자름 | PORT_F_USER_HEADER(PCFG:106), PROX:494-514 | 헤더 포함 한 패킷. `read(fd, buf, 0x4000)` 뒤 20바이트 미만은 무시, `pkt[12..16]`(reserved)를 슬롯 번호로, `data[0]`의 31번 비트를 "조각 더 있음"으로 씀(FSD:602-617) |
| `write()` 길이 | 16바이트 미만 `-EINVAL`(추가), 3476바이트(CCCI_MTU 3456 + 헤더 16 + 4) 초과 `-ENOMEM` | PROX:218-224, CFG:24 | 한 번의 `write_all`에 헤더 16 + op 4 + 최대 0xD80 = 0xD94(3476)바이트(FSD:11-12, 577-587) |
| `write()` 헤더 처리 | 정확히 16바이트면 data[0] = 0xFFFFFFFF, 아니면 data[1] = 쓴 길이. 셋째 워드의 아래 16비트(채널)를 15로. reserved와 data[0]는 사용자 값 그대로. seq와 assert는 송신 경로가 덮어씀 | PROX:248-259, HIFI:93-108 | 요청 헤더를 복사해 data[0]의 31번 비트와 data[1]만 바꿔 보냄(FSD:579-586). 채널 칸에는 요청의 14가 남아 있으나 커널이 15로 덮어씀 |
| `write()` 반환값 | 성공하면 요청한 길이 전부. 일부만 쓰는 일은 없음 | PROX:288 | `write_all`이 짧은 쓰기를 다시 보내면 패킷이 깨지므로 전부 또는 오류여야 함 |
| HS2 전 쓰기 | 허용 | PROX:210-216(FS와 RPC만 허용) | 모뎀이 HS2 전에 FS를 요청하므로 필요 |
| 차단 | O_NONBLOCK이 없으면 링 자리가 날 때까지 기다림(시그널, off로 중단) | HIFC:941-952 무한 재시도 | 차단 모드로 엶(FSD:599) |
| poll | 큐에 패킷이 있으면 EPOLLIN. 링에 자리가 있으면 EPOLLOUT | PCHR:33-56(EPOLLOUT 조건에 벤더 버그가 있어 거의 서지 않음) | 쓰지 않음 |
| 끝 처리 | off 후 `read()`는 `-EIO` | 해당 없음 | `dev.read(...)?`가 오류로 끝나므로 데몬이 멈춤. 0을 돌려주면 데몬이 "short packet"을 끝없이 찍으므로 0을 돌려주지 않음(FSD:606-610) |

### 3.3 /dev/cosmo_md1_at

| 항목 | 이 초안 | 벤더(ttyC0) |
|---|---|---|
| 채널, 큐 | 수신 10, 송신 12, 큐 5 | PCFG:103-104, PCFG:47 |
| `read()` | CCCI 헤더를 뗀 원시 바이트. 패킷 하나씩, 짧은 읽기는 나머지 보관. 데이터가 0바이트인 패킷은 큐에 넣지 않음(추가: 0을 돌려주면 파일 끝처럼 보임) | PCHR:90 PORT_F_ADJUST_HEADER, PROX:508-511 |
| `write()` | 최대 3456바이트(CCCI_MTU). 더 길면 앞 3456바이트만 보내고 그 수를 돌려줌. 헤더는 data[0] 0, data[1] 길이+16, 채널 12, reserved 0 | PROX:227-240 |
| HS2 전 쓰기 | `-ENODEV` | PROX:210-216 |
| poll | 패킷이 있으면 EPOLLIN, HS2 뒤이고 큐 5에 자리가 있으면 EPOLLOUT. 자리가 새로 생겨도 깨우지는 않음(MD가 tx read를 옮겼다는 인터럽트가 없음. 벤더 PCHR:42의 TODO와 같은 한계) | PCHR:33-56 |
| WWAN | 쓰지 않음 | |

## 4. 채널과 큐

| 용도 | AP 수신 채널 | AP 송신 채널 | 큐(평상시) | 큐(예외) | 출처 |
|---|---|---|---|---|---|
| 제어(HS2, 예외 메시지) | 0 | 1 | 0 | 0 | CORE:204-205, PCFG:175-176 |
| 시스템 메시지 | 2 | 3 | 0 | 없음 | CORE:206-207, PCFG:173-174 |
| AT(ttyC0, muxd) | 10 | 12 | 5 | 없음 | CORE:214-216, PCFG:47, 103-104 |
| FS(ccci_fs) | 14 | 15 | 4 | 1 | CORE:218-219, PCFG:46, 105-106 |
| RPC(커널 ccci_rpc_k, 사용자 ccci_rpc) | 32 | 33 | 1 | 1 | CORE:236-237, PCFG:137-140 |
| 상태 폴링 | 67 | 68 | 0 | 0 | CORE:266-267, PCFG:177-178 |

CCIF 도어벨 채널은 송신 큐 q에 대해 q(H2D_RINGQ0 = 0, HIFP:43-64), 수신 큐 q는 CCIF 채널 q로 들어옵니다(D2H_RINGQ0 = 0). 예외 큐(RB_EXP)로 바꾸는 일(HIFC:687-703)은 하지 않습니다.

## 5. 확신하지 못하는 것

1. 스톡 기본 DTB. 유닛의 기본 DTB(LK가 dtbo를 얹는 대상)를 직접 보지 못했습니다. GPIO 표와 SIM1 EINT 값은 dtbo에서, SIM2 노드와 `mediatek,md_attr_node` 부재는 벤더 `mt6771.dts`에서 가져왔습니다. 기본 DTB에 `mediatek,md_attr_node`가 있다면 0x400E의 답이 달라집니다.
2. AUXADC. 벤더 Kconfig의 기본값이 `y`라서 실제 스톡 커널은 0x4003에 채널 번호를, 0x4007에 측정값을 줬을 가능성이 큽니다. dtbo의 `mediatek,adc_fdd_rf_params_dynamic_custom_ch = <2>`는 RF 파라미터 선택(DRDI)에 쓰이는 채널로 보입니다[추론]. 이 초안은 번호 질의에 실패를 답하므로 모뎀이 기본 RF 세트를 쓸 수 있습니다. 1d 로그에 0x4003이나 0x4009의 ADC 요청이 보이면 이 항목을 다시 다뤄야 합니다. AUXADC 이름표 문자열(mtk_auxadc.c의 `g_adc_info` 채우는 코드)은 확인하지 않았습니다.
3. GPIO 값. 0x4006과 0x4009의 GPIO 값은 -1입니다. 실제로는 핀 레벨이 갑니다. MD가 SIM 감지 핀을 읽으려 한다면 영향이 있습니다.
4. 0x400F. 벤더에서는 사용자 공간이 답합니다. 내용을 모르므로 답하지 않습니다. 모뎀이 여기서 기다리면 1d 이후 아무 일도 일어나지 않는 것으로 보일 것입니다.
5. MD_GET_BATTERY_INFO. 답하지 않습니다. 모뎀이 기다리는지 모릅니다.
6. 0x4008(RF_CLK_BUF). 4.4 트리에서는 컴파일되지 않는 분기지만, 실제 Cosmo 펌웨어가 프로젝트 설정으로 `FEATURE_RF_CLK_BUF`를 켰는지는 모릅니다. dtbo에 clkbuf 설정(DTBO:1552-1560, fragment@35)이 있습니다.
7. 시퀀스 번호와 assert 비트. 벤더 코드 그대로지만 MD가 assert 비트를 어떻게 해석하는지는 MD 쪽 소스가 없어 확인하지 못했습니다. HS2 판정은 우리가 HS2를 받은 시점 기준입니다.
8. HS2 뒤 vcore 처리(`md_cd_vcore_config(md, 0)`)를 하지 않습니다. 1차 초안이 vcore를 올린 적이 없으므로 내릴 것도 없다고 봤습니다.
9. 커널이 보내는 응답의 대기 상한 1초. 벤더는 무한히 기다립니다.
10. TRNG를 SMC 대신 커널 난수로 답합니다.
11. 4096바이트보다 큰 수신 패킷은 버립니다. FS는 MD가 0xD94 단위로 쪼개 보내므로(CCCI-FS.md 66줄) 영향이 없다고 봤습니다.
12. 1차 초안의 `wdt_fired`는 어디에서도 지우지 않습니다. WDT가 한 번 나면 off 뒤 다시 1a부터 해도 1c가 거부하므로 모듈을 다시 올려야 합니다. 이번에 바꾸지 않았습니다.
13. at 단계가 fs 단계 뒤에만 가능하도록 묶었습니다. 과제 문구를 엄격히 따른 결과입니다.
14. RPC 요청 보관 수 16개(PRPC:49의 커널 rpc 포트 큐 길이). 1c와 1d 사이에 그보다 많이 오면 넘친 요청은 답을 받지 못합니다.
15. 컴파일하지 않았습니다. 특히 `container_of(file->private_data, ...)`, `stream_open`, `misc_register`의 6.18 시그니처는 기억에 의존했습니다.

## 6. 기기에서 기대하는 로그와 실패 시 볼 곳

### 6.1 순서

`allow_fs`와 `allow_at`는 모듈을 올릴 때 주거나 `/sys/module/cosmo_md1/parameters/`에서 켭니다. 실행 순서: `1a`, `1b`, `1c`, (잠시 기다림), `1d`, `fs`, (데몬 시작), `at`, (AT 확인), `off`. 데몬은 반드시 NV 파티션의 복사본 디렉터리로 띄웁니다.

### 6.2 1c 직후 (1d 전)

```
1c done: runtime data sent. Nothing is answered before stage 1d.
q1 rx #0: ch 32 seq 0 assert 1 len 68 ... RPC request: kept until stage 1d
```

여기서 모뎀은 멈춰 기다립니다(1차 결과와 같음).

### 6.3 1d가 동작하면

```
RPC #0 request: op 0x4005 (GET_EINT_ATTR), buffer index 0, 3 parameters
RPC #0 in[0] len 23: 4d 44 31 5f ... "MD1_SIM1_HOT_PLUG_EINT."
RPC #0 in[1] len 4: 0x00000017 (23)
RPC #0 in[2] len 4: 0x0000000N (N)
RPC EINT attr "MD1_SIM1_HOT_PLUG_EINT." len 23 (param 1 = 23) type N: ret 0 value V
RPC #0 answer: op 0xffff4005, 2 parameters, 40 bytes
q1 tx #0: ch 33 seq 0 assert 1 len 40 data 0x00000000 0x00000028 reserved 0x00000000 (tx read 0 write 56)
1d done: 1 kept RPC request(s) handled; ...
```

V는 종류 N에 따라 2.2절 표의 값입니다(MT6739에서는 종류 6, 0, 5 순서였음). 응답 40바이트는 헤더 16 + op 4 + 인자 수 4 + (4 + 4) x 2이고, 링에는 8 + 40 + 8 = 56바이트가 들어가므로 tx write가 56이 됩니다. 이어서 SIM2~SIM4 질의(`ret -11`), 0x400E DT 질의(`[0][0x0F x 68]`)가 올 것으로 봅니다. 그 다음 큐 4에 FS 요청(`q4 rx ... ch 14 ... FS request: queued`)이 오고 모뎀이 기다리면 예상대로입니다. HS2(`control: HS2, MD READY`)는 FS 응답 뒤에 올 가능성이 큽니다.

### 6.4 fs 뒤

`fs done: /dev/ccci_fs (0600), K packet(s) already queued`. 데몬을 띄우면 FS 응답마다 `q4 tx #n: ch 15 ...` 줄이 생기고(log_traffic=1일 때), 결국 HS2가 오면 성공입니다.

### 6.5 at 뒤

HS2 전이면 쓰기가 `-ENODEV`입니다. HS2 뒤 `printf 'ATI\r' > /dev/cosmo_md1_at` 같은 쓰기에 `q5 tx` 줄과 `q5 rx ... ch 10` 응답이 보여야 합니다.

### 6.6 off

`/dev/ccci_fs removed`, `/dev/cosmo_md1_at removed`가 1차 초안의 끄기 로그보다 먼저 나오고, 데몬은 `read` 오류로 끝나야 합니다.

### 6.7 안 될 때 볼 곳

| 증상 | 볼 곳 |
|---|---|
| `q1 tx` 줄이 없음 | `RPC #n: answer not sent (-5)`면 `tx_ok`가 꺼졌거나 예외 상태. `(-110)`이면 1초 동안 자리가 없었음. status 파일의 `tx`, `md exception` 줄 |
| `q1 tx`는 있는데 모뎀 반응 없음 | `doorbell skipped`가 찍혔는지(BUSY 비트가 안 풀림). `dump`의 AP_CCIF BUSY 값. status의 `q1 ... tx_wr`와 smem의 tx read가 같아지는지(같아지면 MD가 읽은 것) |
| `MD reports AP sequence error (ch 21)` | seq 또는 assert 비트 문제. 1.2절 9번. 이때 확인용으로 런타임 데이터의 MISC_INFO_CCCI 비트 0을 끄는 실험을 할 수 있으나 이번 초안에는 넣지 않음 |
| `q1 tx: ring control corrupt` | MD가 tx 영역을 다른 배치로 보고 있음. 1차 링 배치 재검토 |
| `ch N seq number out of order` | 수신 seq 어긋남(벤더라면 MD assert). 패킷 유실이나 큐 정지 확인 |
| `MD exception handshake channels` 또는 `control: MD exception message` | 모뎀 예외. 송신이 멈춤. boot stats와 smem MDSS_DBG를 보고 off |
| `MD WDT interrupt` | 송신 멈춤. off 후 모듈 재적재 필요(5절 12번) |
| `port queue full ... packet left in ring` | 장치를 읽는 쪽이 없음. fs 단계와 데몬 실행 여부 |
| `RPC #n: op 0x400f ... NOT answered` | 5절 4번. 여기서 멈췄다면 이 op의 답 내용을 찾아야 함 |

## 7. 범위 밖(TODO)

코드에 TODO로 표시했습니다. CLDMA와 넷 장치(0x400D의 큐 재배치 포함), CCB, DHL, MD 로거 포트, 오디오, IMS, 예외 핸드셰이크와 덤프(채널 16~19와 제어 메시지 4, 5, 6, 8은 로그와 송신 중지만), 서스펜드, 배터리 전압 응답, 상태 폴링, HS2 뒤 vcore 처리, 예외 링 전환.

## 8. 이전 문서에서 고칠 점

1. PORTING-PLAN.md 246줄은 SIM 핫플러그 EINT 노드를 "dtbo가 채우는지 unknown"으로 적었습니다. dtbo fragment@66이 `md1_sim1_hot_plug_eint`를 채웁니다(interrupts <0 8>, debounce <0 100000>, src_pin <0 1> 등, DTBO:2075-2087). 그래서 이 보드의 벤더 커널은 MT6739처럼 -11로 답하지 않고 실제 값을 줍니다. 같은 문서 69줄(EINT, GPIO에 모두 "없음")도 이 보드에는 맞지 않습니다. GPIO 이름 7개도 dtbo fragment@48에 있습니다.
2. REVIEW.md 160줄은 "이 초안은 상태 폴링에 답하지 않으므로 모뎀이 일정 시간 뒤 예외를 낼 수 있다"고 적었습니다. 상태 폴링은 AP가 먼저 보내는 쪽이고, MD 로거가 열려 있을 때만 돌며(POLL:70-75), 응답이 없을 때 MD를 assert 시키는 것도 AP입니다(POLL:80-88). AP가 폴링하지 않으면 이 경로로 예외가 날 일은 없습니다[추론: MD 쪽 동작은 소스가 없어 확인 못 함].
3. NOTES.md의 1c 항목은 RPC 패킷을 "문자열, 그 다음 4바이트 값 두 개"로 적었습니다. 둘째 값은 이름 길이(0x17)이고, 셋째 값은 질의 종류인데 1c 로그가 64바이트에서 잘려 보이지 않았습니다(패킷 68바이트). 이번 초안은 전체를 로그로 남깁니다.
4. PORTING-PLAN.md 77줄은 `/dev/ccci_fs`를 모드 0660, probe 때 등록으로 적었습니다. 이번 초안은 과제 지시대로 0600, fs 단계에서 등록입니다. 데몬을 먼저 띄워 기다리게 하던 계획은 바뀝니다. 대신 1c부터 커널이 FS 패킷을 큐에 쌓습니다.
5. 선행 드라이버(PA)의 송신 함수는 seq 번호를 넣지 않고, BUSY 비트를 보지 않고 도어벨을 울리며, 빈 공간이 필요 크기와 같을 때도 씁니다(mt6739-ccci.c:643-668). 벤더는 셋 다 다릅니다(1.2절 8, 9, 17번). 이번 초안은 벤더를 따랐습니다.
