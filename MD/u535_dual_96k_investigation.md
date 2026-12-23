# u535 dual-radio HS 在 96 kHz 的 park / 降級 —— 內部調查筆記（2026-10-06～07）

> 目的：**自己把它解掉**。出貨預設最終是 96 kHz（`CLAUDE.md`），`MAIN_CHANNEL_ALLOW_96K` 目前仍是 0，
> 是暫時的天花板，要等這份筆記裡的問題關掉才翻。**不是**給 HQ 的文件；真的解不了才整理給 HQ，
> 那份草稿是 `dualradio_96k_u535_node_HQ_update.md`（未送出）。
> 分支：`investigate/u535-96k`。所有結果都是桌面短測，**時間長度多半沒記錄**，下面逐項標註。

---

## 1. 測試矩陣（96 kHz 開機，ISI 1，250 µs，除非另註）

| DG | HS | 結果 |
|---|---|---|
| u5a5 | u5a5 dual | 正常 |
| u535 LDO | u5a5 single | 正常 |
| u535 LDO | u5a5 dual | 正常 |
| u5a5 | u535 LDO single（radio 1） | 正常，至少不跳 FB4；DG 長時間 log 見 §3 |
| u5a5 | u535 LDO single（radio 2） | 不 park、不跳 FB4；輕微沙沙聲，`rej` 偶有爆發（3、17/s），`lm` 25～175 |
| u5a5 | **u535 LDO dual** | **連上後 2～3 秒 park**；同一顆 HS 在 48k 正常 |
| u5a5（260 µs） | u535 LDO dual（260 µs） | 不 park，但**經常**一路降到 FB4，再逐階爬回 |

映像都在 `bin\v241rc6_96k_ab\`（含 `MANIFEST.md`）。

## 2. 「park」與「降級」怎麼分辨

- **park**：`rx=0` 且 `miss=0` 同時出現，`dgap` 每秒加 1000 ms，`tim4: arr` 連續多行卡在 65533 而 `cnt`
  亂跳。**單看 `arr=65533` 判斷不了**：健康的 dual node 每秒取樣一次，`arr` 也多半讀到 65533，
  與 5100～5300 交替出現。
- **降級（跳 FB4）**：HS 這邊沒有斷線（沒有 `LE_UWB_DISCONNECTED`），`rx` 前一秒還是 2400。是 **DG 的階梯**
  自己降的。

## 3. DG 的 log 說了什麼

### 3.1 降級是 TX 佇列觸發的，不是 CCA

`is_link_bad()` 只有兩個條件：TX 佇列平均太長，或 CCA 失敗率太高。rung 0 的設定（`coord.c`）是
`consumer_buffer_load_threshold_tenths = 33`、`cca_bad_fail_count_threshold_perc = 2`、`cca_bad_time_sec = 0.1`。
dual 260 µs 降到 FB4 那一刻：`cca_fail=0`、`tx_drop=0`，只有 `dack=99` 和 `dfull=1` 各一次。所以是佇列。
96k 每包 40 個取樣約 0.42 ms，3.3 個封包只相當於 **約 1.4 ms** 的停滯。每降一格就重置統計再判斷，
佇列還沒排空，所以一格接一格滑到底。

**不要用調高 rung 0 門檻來「解」**：rung 0 的延遲目標只有 5 ms（`sac_cfg.h`：5/7/10/40/40 ms），
HS 若真的有 20～40 ms 的收包空洞，rung 0 本來就吸收不了，調高只會把 FB4 換成聽得到的斷音。

### 3.2 每個發送嘗試的到達率才是重點（2026-10-07 新發現）

DG 的 `tx/s` 是**嘗試次數**（含重傳），所需封包率：fb0 = 2400/s，fb1～3 = 1200/s，fb4 = 600/s
（`sample_rate / 40`，與 `u535_ldo_rx_deficit.md` 的算法一致）。所以 `需要 ÷ tx` 就是平均每次嘗試的到達率：

| log | rung | tx/s | 需要 | 到達率（約） |
|---|---|---|---|---|
| dual，260 µs | fb0 | 2705～2765 | 2400 | **87%** |
| 長時間 DG log（**single r1、260 µs、LDO HS**，DG 開機約 16000 s） | fb1 | 1700～1790 | 1200 | **約 69%** |
| 同上 | fb0（爬上去的那幾秒） | 3050～3180 | 2400 | **約 77%** |

同一份 log 裡，DG 在 fb0 的 `tx + idle ≈ 3460～3490`，`tx` 衝到約 3100～3180（約 90% 的時槽），所以 96k
這一階只剩很少的重傳空間。每包平均嘗試次數的上限是「音訊可用時槽 ÷ 封包率」。統計行的 `dslot≈170～190/s`
是 data 連線占掉的時槽，與 `tx + idle ≈ 3470` 加起來剛好是 260 µs 的 3663/s，所以：260 µs 的上限約
(3663−180)/2400 = **1.45**，250 µs 約 1.51，280 µs 約 1.34。這條 log 在 fb0 的 `tx/(tx+idle)` 約 89%，
就是在這個上限上跑。（先前我假設 data 占 100/s，低估了。）

### 3.3 階梯在 fb0 / fb1 之間「來回找」

那份長時間 log（DG 開機約 16000 秒）：fb=1 為主，每 6～10 秒爬到 fb=0 一到四秒，`tx` 衝到 3100 以上、
`dfull` 1～4、`dack` 掉到 95～99，然後又掉回 fb=1。這是階梯在容量邊緣的正常振盪：每次爬上去，
佇列就在幾秒內堆高。**每次切換 96k↔48k 都會換取樣率與格式，應該會有可聽見的接縫**，這我沒測過。

## 4. 目前的假設（依把握排序）

1. **每個嘗試的到達率偏低（約 70～87%），而且 u535 LDO 板有已知的收包不足。連 single r1 這種沒有 dual 的組態都是 69～77%，所以不是 dual 造成的**
   （`u535_ldo_rx_deficit.md`：同一份韌體在 SMPS 板上正常、距離 > 15 m，結論是那塊 LDO 板的硬體問題）。
   96k 的重傳預算只有約 1.5 次，到達率低一點就會堆積佇列 → 降級／來回找。**要注意：到目前為止 u535 的全部資料都來自
   LDO 板**，而 `u535_ldo_rx_deficit.md` §7 說「量測請用 SMPS 板，LDO 板的數據不能代表這條產品線」，且 backend
   註解把 SMPS 稱為送 ODM 的板子。**把握：中等**，
   數字是我從 `tx` 與所需封包率推的，沒有 HS 端同一時刻的 `rx` 來對帳。
2. **dual 才有的短暫收包空洞**（250 µs 時變成永久 park，260 µs 時多半自己恢復）。證據：single（r1、r2）
   在 250 µs 都沒有 park、沒有跳 FB4；dual 的降級瞬間 HS 端 `dgap` 為 38 ms（平常 14～19 ms）。
   **把握：中等**，HS 與 DG 的 log 不是同一時間點。
3. **u535 在處理兩顆 radio 的每個時槽時比 u5a5 慢**，超過 250 µs 的預算（HQ 文件說的
   「timeslot 溢出」）。兩塊板的時脈、SPI 預除頻、中斷優先權、ICACHE 啟用在原始碼上完全相同
   （`quasar_clock.c`、`quasar_radio.c`、`quasar_def.h`），所以若成立，差異在矽晶片（快取容量、匯流排）
   或接線（u535 radio 2：MOSI=PD4、CS=PD5，radio 1 RESET=PE10）。**把握：低，沒有量測**。
4. **RAM 大小：不太可能。** u535 dual HS 的 `.data+.bss` 約 193 KB／256 KB，仍有約 62 KB；single 與 dual 只差
   2.9 KB，而 single 正常。（dual 的 `.bss` 結束在 `0x2002FEAC`，離 SRAM1/SRAM2 分界 `0x20030000` 只剩
   340 B，是巧合，但再多幾百 B 就會跨 bank。）

## 5. 下一步實驗（可自己做、不需要 HQ）

| # | 實驗 | 回答什麼 |
|---|---|---|
| A | **【映像已備，待測】** 同一組 DG，HS 換 **u535 SMPS**（single、dual 各一，250 與 260 各一），96k 長時間，記 DG 的 `tx`／所需 | 到達率與 park 是不是 **LDO 板**的問題。映像 `bin241rc6_96k_ab241rc6_u535smps_HS_{single,dual}_{250,260}_node.bin` |
| B | 同一塊 u535 LDO，`-DMULTI_RADIO_FORCE=1` 再 `=2`（dual 韌體只用一顆 radio） | park 是 radio 2 的接線，還是兩顆同時服務的負載 |
| C | 在 dual HS 量 ISR／PendSV 的耗時（DWT 週期計數器），u535 對 u5a5 各一次 | 假設 3：每時槽處理時間是否真的較長 |
| D | 把 SWC 熱路徑（`wps_mac*`／`wps_phy*`／xlayer、SPI/DMA IRQ）放進 RAM 執行（連結腳本的 `.RamFunc`），其餘不動 | 假設 3 的直接 A/B。預編譯函式庫有逐函式的 `.text.*` 區段（dual 的 `swc_api_sr1100_dual_m33_lib.a` 有 533 個、共約 57 KB），可選擇性搬；u535 dual 約剩 58 KB RAM。**不保證有效**：從 SRAM 執行不一定比快取命中快 |
| E | 長時間比較 single r1 與 dual 的降級次數（`+EVENT: LE_UWB_QUALITY`） | 假設 2，需要同樣的擺放與時間 |
| F | 若到達率確實偏低：試 `NODE_ISI_MITIG=SWC_ISI_MITIG_0`（兩端一致），以及 TX 功率／脈寬 | 是否有更多時槽預算（**ISI 0 沒人試過**，不保證可連線） |

## 6. 待確認

- ~~§3.3 那份長時間 DG log 的組態~~ → 已確認：single r1、260 µs、LDO HS。
- single r2、single r1 各跑了多久。
- 沙沙聲只在 radio 2 才有嗎？用同樣擺放跑 single r1 比較 `lm` 與 `rej`。

## 7. 這條路上留下的工具

- `[BOOT] info:` 開機資訊行（版本、板子、電源、radio、ISI、96k、force、I2S 角色），開機 2 秒後補印。
- `RADIO_TAG` 現在寫 `single-rN` / `dual`；`[HS]` 行帶它。
- 統計行的模式名稱縮短成 `96k-24b` 這類寫法。
- `-DSWC_TIMESLOT_US`、`-DSWC_SINGLE_RADIO_ID`、`-DMULTI_RADIO_FORCE`、`-DFALLBACK_FORCE_MODE`
  都已轉發；A/B 映像在 `bin\v241rc6_96k_ab\`。
