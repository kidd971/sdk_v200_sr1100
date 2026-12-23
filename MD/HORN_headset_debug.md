# HORN 耳機 debug

開案日：2026-12-15。HORN = 客戶設定 H（u535 SMPS，DG / HS 兩端 I2S slave，std 格式，ISI 1）。

**2026-12-16：程式退回 v2.4.2_rt03。** 下文的 `RESET_CAUSE_REPORT`、`PAIR_RETRY_MS` 與診斷版建置指令，目前的程式裡沒有；
給了旗標也不會有作用。rt04 的程式（含未 commit 的改動）在本機分支 `backup/rt04-abandoned`。
同日出 **v2.4.2_rt05_dbg01** = rt03 + 關掉自動重新配對（`BOOT_RECONNECT_REPAIR_MS` 0），bin 在 `D:\20_release\SET_H\Puretone_gen2_v2.4.2_rt05_dbg01\`。
測試中的版本用 `rt05_dbgNN`，要燒板的改動每次加 1；測試通過的才叫 `rt05`。

## 問題

1. 偶爾不回連
2. 甚至當機

## 目前焦點：硬體頭戴線不良造成訊號差

**已確認（2026-12-15）**：頭戴線走 SPI 等數位訊號，左側板上是整顆 radio 模組；HORN 是 dual radio。
single radio 目前認為沒問題，**待復測**。症狀：AT 不回、要斷電才恢復；**MCU 是否當掉未確認**。

**尚未驗證**：問題是否真的由頭戴線引起。

u535 的左側 radio（`UWB_L`）走 SPI2：

| 訊號 | MCU 腳 |
|---|---|
| SCK | PB10 |
| MOSI | PD4 |
| MISO | PB14 |
| CS | PD5 |
| IRQ | PE7 |
| RESET | PD8 |
| SHDN | PD11 |

## 「AT 不回」代表什麼

MCU 是 SPI master，線壞只會讓資料錯，SPI 傳輸本身不會因此卡住。左側 radio 只是收不到，AT 仍應回應。
所以 AT 不回 = 主迴圈沒在跑，或 MCU 沒在運作。可能原因與辨認方式：

| 可能 | 怎麼看出來 |
|---|---|
| SWC / SAC / pairing error，停在 `while (1)` | AT port 出現 `+EVENT: FATAL:`；RGB 紅燈 |
| HardFault | AT port 出現 `+EVENT: FATAL: HardFault ... pc=`（v2.4.2_rt03 起） |
| IRQ 線雜訊造成中斷風暴，主迴圈餓死 | 沒有 FATAL；診斷版會回報 `reset=IWDG fault=none` |
| 供電瞬斷、MCU 或左側 radio 卡住 | 回報 `reset=BOR`，或診斷版也完全沒回來 |

**不用重燒就能做的**：保留 AT port 完整 log 找 `+EVENT: FATAL:`；當下記下 RGB 燈色與耗電電流。
若接得上 SWD，用 `pyocd commander -M attach`（不要 reset）讀 PC。

## 復測

診斷版（`RESET_CAUSE_REPORT=1`、`BOOT_RECONNECT_ENABLE=1`、`CONSOLE_SILENT=0`），2026-12-15 建置成功、**未上機**。
建置時程式尚未 commit（內容即本檔所在 commit 之前的診斷改動），版本字串 `v2.4.2_rt04_setH_dbg01`，**不可出貨**。

bin 一律放 `D:\20_release\SET_H\`（2026-12-23 起；之前是 worktree 裡的 `bin/SET_H/`）（md5 與旗標見該目錄的 `MANIFEST.md`）。

| 組別 | 檔案 |
|---|---|
| DG（三組共用） | `v242_rt04_setH_dbg01_reconnect_DG.bin` |
| A：只用 radio 1（single） | `v242_rt04_setH_dbg01_reconnect_A_HS_radio1.bin` |
| B：只用 radio 2（走頭戴線） | `v242_rt04_setH_dbg01_reconnect_B_HS_radio2.bin` |
| C：dual | `v242_rt04_setH_dbg01_reconnect_C_HS_dual.bin` |

- 同一台、同一條線、同樣時長與動作；A / B / C 各記斷線次數、當機次數、`[HS] ...` 行。
- A 穩而 B、C 出事 → 指向頭戴線或左側板。三組都出事 → 不是頭戴線單獨造成。
- A 組左側板仍然有供電，只是韌體不使用它。
- 換韌體後若連不上，兩端都長按按鍵解除配對再重配。
- DG 的 console 會印 `[HS] RESTARTED ... reset=... fault=...`，HS 端不用接線。
- 診斷版會自動重開，所以「當機要斷電」會變成「自己重開」；若仍需斷電，就是 MCU 沒在執行或硬體鎖住。

硬體面：搖線 / 拉伸重現、好壞機換線 A/B、示波器量兩端的 SCK、MISO、IRQ 與左側 3V3。

## 韌體端現況（2026-12-15）

- 不開 `RESET_CAUSE_REPORT` 時，HS 的 SWC / SAC / pairing error 與 HardFault 都停在 `while (1)`，
  沒有 watchdog，外觀和沒電一樣。
- 2026-12-15 commit 的診斷改動：
  - `-DRESET_CAUSE_REPORT=1`（僅 u535）：HS 記錄 fault 後自動重開、啟動約 4 s watchdog，
    並把重開原因經空中送到 DG 印出（`[HS] reset=...`）。HS 的 UART 接不到時靠這個。
  - 預設值：`BOOT_RECONNECT_ENABLE=1`（有記錄就回連，回連失敗不配對；沒記錄開機配對）、`PAIR_RETRY_MS=2000`。
- 回連失敗後自動配對在已出貨的 rt03 以前是開的，現在是關的。查「不回連」時要先確認機台燒的是哪一版。

建置指令（pixi 環境內）：

```bash
cmake --preset=unidir-u535-smps-slave-std-SR-set-H -B build/horn-rcr-SR -G Ninja \
      -DRESET_CAUSE_REPORT=1 -DBOOT_RECONNECT_ENABLE=1 -DCONSOLE_SILENT=0
cmake --build build/horn-rcr-SR
```

B 組另加 `-DSWC_SINGLE_RADIO_ID=2`；C 組改用 `...-DR-set-H` preset。

## 待辦

- [ ] 功率 count 3 版（稍後做）：`-DSR1100_PULSE_COUNT=3 -DTX_POWER_ALL_MAX=1`，兩端相同。
  現有 `max_power` 只是 pulse count 1 的上限（寬度 7 / gain 0）。僅限實驗室，未評估法規。

## 紀錄

| 日期 | 機台 | 韌體 | 做了什麼 | 結果 |
|---|---|---|---|---|
| 2026-12-15 | — | — | 開案 | — |
| 2026-12-15 | — | horn-rcr-* | 建置診斷版 A/B/C | 建置成功，未上機 |
| 2026-12-15 | — | rt04_setH_dbg01 | 建置 DG + A/B/C | 建置成功，未上機 |
