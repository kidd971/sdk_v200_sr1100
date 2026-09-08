# 逐階對齊 demo —— 每一階的 bin 與測試結果

> 對象：`app/example/puretone_unidirectional`｜Quasar U5A5 + SR1100
> 對照組：**`SPARK_AUDIO_DEMO` 原始碼，`APP_MODE_HEADPHONE`（24-bit 單向）｜single radio ＋ ISI 1｜遠近皆優**
> branch：`v240-demo-align`（分自 `v240-dev` @ `774f8b8`，帶著未提交的 SINE 變更）
> demo 樹：`d:/w_audio_demo_v140` @ `5758618`
> 相關：[link_dropout_arms_ledger.md](link_dropout_arms_ledger.md)、[unidir_port_todo.md](unidir_port_todo.md)、
> [fallback_mono_rung_rationale.md](fallback_mono_rung_rationale.md)
> 建立：2026-09-02

---

## 0. 這份文件跟總帳的分工

[link_dropout_arms_ledger.md](link_dropout_arms_ledger.md) 記的是**假說與排除**：哪條機制被證實、哪條被推翻。
這份記的是**逐階搬移的施工紀錄**：每一階改了什麼、bin 放哪、上機結果如何。

一階一列，bin 一律留著，任何一階都能燒回去重測。

---

## 1. 先修正兩件事

### 1.1 demo 的原始碼現在建得出可測的 bin

總帳 §0 的前言寫「那包只能讀、build 不出可測的 bin」。**這句話已經過時。**

`d:/w_audio_demo_v140` 現在建得起來也出得了聲：vendor drop 的 analog backend 被接在 Eastech 外接
codec 上（I2S mux 被切到 `QUASAR_SELECT_EXT_CODEC`、`max98091_init()` 從未被呼叫），改成板載
MAX98091 之後，`Quasar-R1` 同時產出 `dongle.elf` 與 `headset.elf`，實機出聲。

**這代表對照組不再只有 v1.4.0 的 binary，而是一份可改、可插樁、可逐值實驗的原始碼。**
「向 SPARK 確認 v1.4.0 的 binary 是否就是這個 code base」這個待確認項因此值錢很多 ——
如果是，任何在 demo 樹上做的實驗都能直接對應到那顆已知好用的 binary。

### 1.2 對照組是 mode 1 不是 mode 0

demo 的 `app_mode.c` 有四個 app mode，wireless / audio 設定各自獨立：

| app mode | audio idx | wireless idx | 方向 |
|---|---|---|---|
| `APP_MODE_HEADSET` | 0 | 0 | 雙向（有 mic 回程） |
| **`APP_MODE_HEADPHONE`** | **1** | **1** | **單向 ← 這個才是對照組** |
| `APP_MODE_HEADSET_20BIT` | 2 | 2 | 雙向 |
| `APP_MODE_HEADPHONE_20BIT` | 3 | 3 | 單向 |

兩者的無線設定差很多，拿錯會得到完全相反的結論。實例：mode 0 的 schedule 是 9 slots
（coord 7 : node 2），mode 1 是 **21 slots（coord 20 : node 1）**。

---

## 2. 逐值比對：demo mode 1 vs 目前的 W240

### 2.0 原則：只對齊，不調高

每一格都填 demo 的原值，**包含比現況低的那些**。

stage 01 的 fallback rung 2 就是這種：demo 是 11，這裡原本是 13，照樣往下改。
高的補上去、低的留著不動，得到的不是一份對齊的組態，是一份更兇的組態 ——
而它就再也不能拿來跟 demo 比了，因為每一次差異都可能是那些沒跟著降的格子造成的。

要調高是另一件事，那屬於「超出參考值的實驗」，開自己的 stage、在備註寫清楚理由。

### 2.0.1 順序：能單純複製的先做，要改架構的排到最後

**這個系列的產出是「哪一個改動讓距離變好」，不是「一份對齊的組態」。**
所以排序的依據是**改動的性質**，不是清單上的順序：

1. **純數值複製** —— 改常數，沒有衍生效應。功率表、CCA try count、latency、`-D` 旗標。
   一次一格，燒了就量，答案直接歸因。
2. **會牽動衍生值的** —— 改一個數字，底下的 payload、封包率、accumulator 全部跟著動。
   sample count 就是這種。
3. **要動程式碼的** —— 移植 audio core 的處理級、或 API 根本沒有的東西。

**2 和 3 排到最後。** 理由不只是風險：它們改的東西多，一旦有效也說不清是哪一格有效，
而在它們之前先把第 1 類做完，等於先用便宜的實驗把搜尋空間縮小。

stage 02 違反了這個順序 —— 它是第 2 類，卻排在功率（第 1 類）前面，而且 §5 自己就寫了預期無效。
代價是頂階重傳機會從 1.59 掉到 1.43、rung 3 從 54 B 長到 60 B，還埋了一個 rung 2 整階靜音的 bug
（見 §2.2 注意 C）。它已經退回，改排在第 1 類做完之後。


### 2.1 已經對齊的（不要再動）

分兩種：**已量測排除**的（照抄過去、上機測過、距離沒動），與**逐值相同、沒有可測差異**的。

#### 已量測排除 —— 抄過去了，測過了，沒有用

| 項目 | 值 | stage | 結果 |
|---|---|---|---|
| main audio CCA `try_count` | 4 | 01 | **NG**，遠近皆未改善 |
| fallback 各階 CCA try count | 8 / 11 / 13 / 15 | 01 | **NG** |
| base audio TX power | `1/4 · 1/4 · 1/4 · 2/2` | 03 | **NG** |
| fallback L1 TX power | `3/5 · 3/5 · 3/4 · 3/2` | 03 | **NG** |
| fallback L2 TX power | `5/5 · 5/5 · 5/4 · 5/2` | 03 | **NG** |
| fallback L3 TX power | `6/2 · 6/2 · 6/1 · 6/0` | 03 | **NG** |
| fallback L4 TX power | `6/1 · 6/1 · 6/1 · 6/0` | 03 | **NG** |
| node audio ACK power | `5/0` 四個 band | 03 | **NG** |
| `TX_PULSE_WIDTH_MAX` | 0（不再把 L4 與 ACK 拉到 width 7） | 03 | **NG** |

> **這兩階把兩條線都關掉了。** CCA 本來就有旁證（`cca_fail` 在兩種失效距離都是 0），
> 01 只是把它從論證變成量測。**發射功率沒有旁證，03 是第一次真的測它** ——
> 而它也沒有用。這比 01 的結果重要得多，見 §5。

#### 逐值相同（無可測差異）

| 項目 | 值 | 來源 |
|---|---|---|
| schedule | 21 slots × 250 µs，coord 20 : node 1 | demo `app_mode.c` mode 1 `.network` |
| modulation / FEC / chip rate | `SWC_MOD_IOOK` / `SWC_FEC_1_2_5_0` / `20.48 MHz` | 兩邊逐值相同 |
| channel freq / sequence | `{164,174,184,194}` / `{0,1,2,3}` | 相同 |
| `SR1100_PULSE_COUNT` | **1** | demo `wireless_common.c:16`，全樹唯一定義 |
| ISI mitigation（`node_cfg`） | **level 1** | demo `dongle.c:1178`、`headset.c:1165`，非 mode 相關 |
| radio 數 | **single** | demo `Quasar-R1` preset 為 `SINGLE_TRANSCEIVER` |
| concurrency mode | `HIGH_PERFORMANCE` | 相同 |
| sleep level / SPI mode / outimped | `IDLE` / `FAST` / `OUTIMPED_2` | W240 用預設，值與 demo 顯式設定的相同 |
| tx / rx pulse count | 1 / 1（上限 3） | 相同 |
| connection priority | audio 0 / data 1 | 相同 |
| 階梯階數 | 5 階 | 相同 |
| main audio CCA `retry_time_pll` | 96（4.688 µs） | 相同 |
| CCA `fail_action` | `SWC_CCA_ABORT_TX` | 相同 |
| coord 資料 CCA | try 15 / retry 160 | 相同 |
| rung 0–2 的 CCA bad 門檻 | 2 % / 5 % / 60 %，皆 0.1 s | 相同 |
| rung 1–3 的 link margin 門檻 | 60/5 s、40/4 s、40/2 s | 相同 |
| rung 1–2 的 CCA good 門檻 | 5 % / 60 %，皆 30 s | 相同 |
| rung 0–2 的 buffer load 門檻 | 33 / 40 / 48 | 相同 |
| ADPCM 解析度與標頭 | 4 bit/sample、3 B × 聲道數 | 相同 |
| `sac_header_t` | 2 B | 相同 |
| SWC payload 佇列 | 2 | 相同 |

> `SR1100_PULSE_COUNT` 這格把總帳 §5 留下的兩個候選關掉了一個：demo 也跑 1，
> 調到 2 或 3 是**超出**參考值而不是對齊它。另一個候選是 ACK power，已由 stage 03 測掉。
>
> **2026-09-03 修正**：§2.1 原本把 audio TX power 與 node ACK power 列在這裡，
> 註明「總帳已記錄」。**兩列都是 mode 0 的值**，跟 §1.2 修正掉的是同一個錯誤。
> 它們移到 §2.2 施工，成為 stage 03。
> 這也表示總帳 §5「發射設定逐值對齊後距離仍然輸」那個結論**當時沒有成立** ——
> 它比對的是 mode 0。stage 03 之後這句話才第一次為真，而且是對 mode 1 為真。

### 2.2 仍然不同的，依改動性質分三類

排序原則見 §2.0.1。以下每一項都標了它屬於哪一類，以及對應的 stage。

#### 2.2.1 第 1 類 —— 純數值複製，先做

改常數，沒有衍生效應。一次一格，燒了就量，答案直接歸因。

| # | 項目 | demo mode 1 | W240 目前 | stage |
|---|---|---|---|---|
| H | fallback 各階 latency | **4 / 6 / 8 / 10 / 15 ms**<br>`latency_max` **15 ms** | 5 / 7 / 10 / **40 / 40** ms<br>`MAX_LATENCY` 40 ms | 04 |
| ~~I~~ | ~~radio saved calibration~~ | true | false | ~~05~~ **已測掉** |
| O | 資料連線傳送週期 `DATA_TX_PERIOD_MS` | **3 ms** | 10 ms | 05 |
| J | coord 資料 TX 功率 | **`6/0` 四個 band** | `6/2 · 6/2 · 6/1 · 6/0` | 06 |
| J | coord 資料 ACK 功率 | **`6/1` 四個 band** | `6/2 · 6/2 · 6/1 · 6/0` | 06 |
| J | node 資料 TX 功率 | **`4/1` 四個 band** | `6/2 · 6/2 · 6/1 · 6/0` | 06 |
| J | node 資料 ACK 功率 | **`5/0` 四個 band** | `6/3 · 6/3 · 6/2 · 7/2` | 06 |
| K | node 資料 CCA try count | **14** | 15 | 06 |
| L | rung 3 的 CCA bad 門檻 | **60 % / 0.1 s** | 未設（用預設） | 07 |
| L | rung 3 的 buffer load 門檻 | **48** | 未設（用預設） | 07 |
| M | rung 4 的 link margin 門檻 | **40 / 2 s** | 30 / 3 s | 07 |
| M | rung 4 的 CCA good 時間 | **10 s** | 15 s | 07 |
| N | producer 佇列額外緩衝 | **`SAC_MIN` + 3** | `SAC_MIN` + 0（I2S 路徑） | 07 |

> **注意 H**：這是第 1 類裡最值得看的一格，而且**與總帳直接衝突**。
> 底部兩階這裡是 40/40 ms，demo 是 10/15 ms —— 只有四分之一。
> 而 40 ms 正是總帳 §2 列為「四項缺一不可」之一（30 ms 不夠、近端斷音會回來）。
> demo 用四分之一的 buffer、單 radio、ISI 1，遠近都不斷音。兩件事不可能都對。
> 照 §2.0，連 rung 0–2 的 5/7/10 → 4/6/8 也一起抄，不只抄底部兩階。
>
> **注意 K**：W240 的 `MAIN_CHANNEL_SWC_CCA_DATA_TRY_COUNT` 被 coordinator 與 node 共用，
> demo 的 `dongle_data` 15 / `headset_data` 14 是分開的。要對齊得先把那個巨集拆成兩個。
>
> **注意 N**：demo `dongle.c` 的 `PRODUCER_QUEUE_BUFFERING` 是 3，且對 analog dongle 無條件生效；
> W240 只在 `USB_AUDIO_ENABLED` 時才加。demo 另有 `tx_queue_buffering = 1`，
> W240 管線沒有對應設定，先不動。
>
> **注意 O（2026-09-03 新增）**：這一格之前整個漏掉了。node 的 link margin 是搭在資料連線上回來的，
> 而兩邊的資料連線送出週期不同：demo 用 `DATA_TX_RATE_MS = 3` 起一個 app timer，
> W240 用 `DATA_TX_PERIOD_MS = 10`。**coordinator 收到 link margin 的頻率差 3.3 倍**
> （100 次/秒 對 333 次/秒），而 ladder 的升降就是靠這個訊號。
> 改小是安全的：W240 那個常數的註解說它的上限是 10 ms（要讓兩個 data frame 塞進 node 的
> 21 ms sync-loss timeout），3 ms 在限制之內。兩個角色都要改。
>
> **注意 I —— 這一項已經被總帳測掉了，不要重做。**
> [link_dropout_arms_ledger.md](link_dropout_arms_ledger.md) §3 第 10 條：
> `RADIO_USE_SAVED_CALIB=true`，**完全無影響**（`bin/v240-unidir-calib-isi1`）。
> 它曾是「消去法剩下的首選」，實測沒有差別。原本排的 stage 05 讓給 O。

#### 2.2.2 第 2 類 —— 牽動衍生值，後做

改一個數字，底下的 payload、封包率、accumulator 全部跟著動。

| # | 項目 | demo mode 1 | W240 目前 |
|---|---|---|---|
| C | 階梯 payload | **218 / 182 / 154 / 60 / 47 B**<br>samples 36 / 30 / 38 / 52 / 84<br>acc 1 / `5/3` / `19/9` / `26/9` / `14/3` | 242 / 206 / 138 / 54 / 48 B<br>samples 40 / 34 / 34 / 46 / 40<br>acc 1 / `17/10` / `17/10` / `23/10` / `40/10` |

> **注意 C**：已經做過又退回（stage 02 ＋ 02a）。回復方式是
> **cherry-pick `5732157` 然後 `61e152b`，兩個必須一起** ——
> 沒有 02a 的 accumulator 修正，rung 2 宣告 38 samples 卻只送約 30，
> node 的內插路徑（`sac_src_cmsis.c`）一律回 `SAC_ERR_INVALID_PACKET_SIZE`，整階靜音。
>
> 代價要先知道：頂階每包重傳機會從 **1.59 掉到 1.43**（base 40 → 36 讓封包變多變短），
> rung 3 從 54 B 長到 60 B —— 而 100 B 版本的 rung 3 正是 ISI 2 下長距離遮擋會 crash 的那個組態。
> 60 B 在 ISI 1 下有餘裕，但長距離遮擋要是開始 crash，先看這裡。
>
> rung 4 的 47 B 要等第 3 類的 D 做完才到得了；只做 C 的話 rung 4 是 44 B。

#### 2.2.3 第 3 類 —— 要動程式碼或 API 沒有，最後考慮

| # | 項目 | demo mode 1 | W240 目前 | 障礙 |
|---|---|---|---|---|
| P | 每階 PHY preset | **`{0, 0, 1, 1}`**<br>preset 1 ＝ preset 0 ＋ `SWC_ISI_MITIG_2`<br>→ rung 3、4 跑 ISI 等級 2 | 全階共用 `node_cfg.isi_mitig` ＝ 等級 1 | **v2.4.0 的 `swc_connection_fallback_cfg_t` 沒有 `presets[]` 欄位**，應用層拿不到 |
| D | 底部階格式 | **48k ADPCM mono**，84 samples，47 B | 24k ADPCM stereo，40 samples，48 B | 需移植 `sac_mode_conversion`；`sac_compression.h` 也沒有 `sac_compression_stereo_mono_process()` |

> **注意 P**：這是唯一一項在 API 層面就做不到的。v140 的 `swc_api.c` 裡寫死
> `preset 1 = preset 0 + SWC_ISI_MITIG_2`，demo 用 `presets[] = {0,0,1,1}` 讓底部兩階跑等級 2、
> 上面三階跑等級 1。W240 的 `swc_cfg.h` 那段長註解描述的兩難 ——
> 等級 2 近場有效但雙 radio 掛掉、等級 3 前導碼塞不進 250 µs —— demo 根本不用面對：
> 它只在 payload 小到 47–60 B 的底階才開，前導碼當然放得下。
> **要向 SPARK 問 v2.4.0 有沒有替代的 API。** 全域切等級 2 不等於 demo 的做法，
> 但在單 radio 組態下是目前唯一能逼近的手段，可以先當一個「超出參考值」的實驗臂做。
>
> **注意 D**：兩者空中位元率相同（24k×2×4 ＝ 48k×1×4 ＝ 192 kbit/s），**買不到 link budget**。
> 它買的是遠距離撐住時的可聽度：demo 保住整個音訊頻寬只丟立體聲，W240 保住立體聲把頻寬砍到 12 kHz。
> 附帶差異是這一階的重傳機會（demo acc `14/3` 給 6.67 次，W240 acc `40/10` 給 6.35 次）。
> 排最後，或不做。


#### 2.2.4 第 4 類 —— W240 有而 demo 沒有的東西

前三類問的都是「demo 有什麼我們沒抄」。這一類反過來：**W240 自己多做的機制，demo 沒有。**
它們同樣是差異來源，而且因為不在對齊清單上，逐值比對永遠不會發現它們。

| # | 機制 | W240 | demo |
|---|---|---|---|
| Q | ladder 凍結（`s_ladder_frozen`） | 對方不在、或連線建立未滿 `LADDER_SETTLE_MS` **2 秒**時，`sac_fallback_set_manual_mode(true)` 把 ladder 鎖住 | 無 |
| R | ladder 釘底（`s_ladder_pinned`，`FALLBACK_PIN_AT_BOTTOM`） | 一旦踩進最底階就鎖在那裡，除非對方靜默超過 `NODE_RESTART_SILENCE_MS` 3 秒 | 無 |
| S | `sac_fallback_gate` | 有一層 gate 決定處理級是否作用 | 無 |

> **注意 Q**：連線剛建立的 2 秒內 ladder 是**鎖死的**。這段時間如果鏈路真的差，
> 它會停在頂階不下降。這個機制存在的理由寫在 `LADDER_SETTLE_MS` 的註解裡並且是對的
> —— 剛開機時 transmit queue 裡塞的是暖機而不是無線品質，`is_link_bad()` 會誤判成鏈路差、
> 一次從 1 走到 4。但**代價是每次重連後有 2 秒的 ladder 盲區**，而 demo 沒有這段。
> 走遠測距離時如果中途掉線又重連，這 2 秒會落在最需要降階的時候。
>
> **注意 R**：釘底之後 ladder **不會自己爬回去**。demo 沒有這個行為 ——
> 它的階梯是雙向的，`cca_good_time_sec` 與 `link_margin_good_time_sec` 就是爬回去用的門檻。
> 這對「走遠再走近」的測法影響很大：W240 走遠掉到底階之後，走回來也還在底階。
>
> **這一類不是「要不要抄 demo」的問題，是「這些機制有沒有在幫倒忙」。**
> 驗證方式跟前三類不同：不是填值，是用 `-D` 關掉它們再測一次。
> `FALLBACK_PIN_AT_BOTTOM` 本來就是編譯期開關；Q 需要把 `LADDER_SETTLE_MS` 設成 0 才能繞過。

---

## 3. bin 留存規則

```
bin/demo-align/<NN>-<slug>/
    MANIFEST.txt
    puretone_unidirectional_coordinator.bin / .elf
    puretone_unidirectional_node.bin        / .elf
```

**整個系列只編 single radio**，preset 固定 `unidir-u5a5-rjf-single-radio`（兩個角色都出）。
一次只動一個變數，而 demo 的參考組態就是 single radio。

> 這跟總帳記錄的現行實務不同 —— 總帳把近端守住歸功於 ISI 1 ＋ 雙天線。
> 所以**這個系列的近端結果不能跟總帳的直接比**；未解的遠端問題則不受影響。

> 檔名用 `puretone_unidirectional_coordinator` / `_node`，不是舊 MANIFEST 裡的
> `puretone_unidir_dongle` / `_headset` —— 中途改過名，以建置產物實際輸出的為準。

`bin/` 在 `.gitignore` 裡，跟既有的 `bin/v240-*` 一樣不進 git —— **這份文件是唯一進版控的紀錄**，
所以每一階的 commit hash 一定要填回 §4 的表，bin 才找得回它是從哪個原始碼建出來的。

`<NN>` 兩位數，遞增，永不重用；一階一個目錄，**改動疊加**（NN 含前面所有階的改動）。
`00-baseline` 是分支點，之後每一階都能單獨燒回去跟它比。

> 帶字母的編號（`02a`）是唯一的例外，保留給「把前一階補完」的修正：它不引入新變數，
> 只讓前一階真的等於它宣稱的東西。要是給它一個新的兩位數，表上看起來就像多了一個變數，
> 而它沒有。已經建出 bin 的兩位數編號一律不動。
>
> **不帶編號、以 `arm-` 開頭的目錄是探路臂（scouting arm），不是 stage。**
> 它們刻意一次動很多格，所以有效也說不出是哪一格有效 —— 拿掉編號就是為了不讓它們
> 混進 §4 那條「一階一變數」的鏈。用途是先問「天花板動不動得了」，
> 動得了再回頭用 stage 二分，動不了就是一個比好幾個 NG 更強的否定結果。

`MANIFEST.txt` 照 `bin/v240-u5a5-sine/` 的格式：建置時間、commit、preset、這一階改了什麼、
檔案大小與 sha256 前 16 碼、以及**預期看到什麼**。沒上機的一律在結尾寫明「NOT VERIFIED」。

---

## 4. 施工與結果

狀態：`規劃` → `已建` → `已驗` / `已推翻`

| # | 目錄 | 改動 | commit | 狀態 | 近端遮擋 | 遠端掉線距離 | 備註 |
|---|---|---|---|---|---|---|---|
| 00 | `00-baseline` | 無，分支點 | `e3c6dbd` | **已建** | — | — | 對照基準，single radio 兩角色 |
| 01 | `01-cca-align` | §2.2 **A＋B**：main audio CCA 2 → 4；fallback CCA 7/13/14/14 → 8/11/13/15 | `ea83abb` | **已驗 — NG** | 未改善 | 未改善 | 符合預期。CCA 這條線本來就被 `cca_fail = 0` 關掉了，這一階把它從「論證排除」變成「量測排除」。數值待補 |
| 02 | `02-ladder-align` | §2.2 C：階梯 payload 對齊。base 40 → 36、FBK_1 34 → 30、FBK_2 34 → **38（往上）**、FBK_3 acc 23/10 → 26/9 | `5732157` | **已退回 — 延後** | — | — | 未上機就退回。它是 §2.0.1 的第 2 類（牽動衍生值），不該排在功率之前，而 §5 本來就預期它無效。代價是頂階重傳機會 1.59 → 1.43、rung 3 從 54 B 長到 60 B。commit 保留，第 1 類做完後 cherry-pick 回來即可 |
| 02a | `02a-acc-fix` | 補完 02：rung 1 acc 17/10 → **5/3**、rung 2 17/10 → **19/9**，兩階 sample count 改為推導 | `61e152b` | **已退回 — 隨 02** | — | — | 只在 02 存在時才有意義。**02 要是重做，這個必須一起帶回來** —— 沒有它 rung 2 宣告 38 卻只產出約 30，node 內插整階丟包，見 §2.2 注意 C |
| 03 | `03-power-align` | §2.2 **E＋F＋G**：base、fallback L1–L4、node ACK 全部填 demo mode 1 的值；`TX_PULSE_WIDTH_MAX` 預設 1 → 0 | `e195423` | **已驗 — NG** | 未改善 | 未改善 | **疊在 01 上，不含 02／02a**，階梯維持 242/206/138/54/48。這是第一次真的量發射功率 —— CCA 有 `cca_fail = 0` 當旁證，功率沒有。結果是逐值抄 demo 的功率階梯救不回距離，見 §5。數值待補 |
| 04 | `04-fbk-latency` | §2.2 **H**：五階 latency 5/7/10/40/40 → **4/6/8/10/15 ms**，`MAX_LATENCY` 40 → 15 | — | 規劃 | — | — | 純數值複製。**與總帳直接衝突**，見 §5。stage 03 NG 之後這是第 1 類裡最值得看的一格 |
| 05 | `05-saved-calib` | §2.2 **I**：`RADIO_USE_SAVED_CALIB` false → true，兩個角色 | — | 規劃 | — | — | 一個 `-D`。直接對應量到的 rx_rej 失效模式 |
| 06 | `06-data-power` | §2.2 **J＋K**：資料連線四張功率表填 demo mode 1；node 資料 CCA 15 → 14 | — | 規劃 | — | — | 純數值複製。K 要先把共用的 `MAIN_CHANNEL_SWC_CCA_DATA_TRY_COUNT` 拆成兩個角色各一 |
| 07 | `07-sac-thresholds` | §2.2 **L＋M＋N**：rung 3 補 `cca_bad` 60 %/0.1 s 與 buffer load 48；rung 4 的 LM 30/3 s → **40/2 s**、CCA good 15 s → **10 s**；producer 佇列 +0 → **+3** | — | 規劃 | — | — | 收尾，把第 1 類做完 |
| — | — | §2.2 D：48k mono 底階 | — | 擱置 | — | — | 需要移植 audio core，且位元率中性，見 §2.2 注意 D |

### 探路臂

| 目錄 | 改動 | 狀態 | 近端遮擋 | 遠端掉線距離 | 備註 |
|---|---|---|---|---|---|
| `arm-lock24k-all` | `-phy` **加上 rung 4 用得到的其餘每一格**：五階 latency 4/6/8/10/15 ＋ `MAX_LATENCY` 15、資料連線四張功率表 ＋ node 資料 CCA 14、`DATA_TX_PERIOD_MS` 3、producer 佇列 +3、rung 4 的進出門檻 | **已建** | — | — | 單 radio。preset `unidir-u5a5-lock24k-all`。**跟 `-phy` 比，不要跟 03 比** —— 兩者差的就是這七格 |
| `arm-lock24k-phy` | **只有兩格，都是 PHY**：ladder 釘在 rung 4；ISI 1 → **2**。其餘全部維持 stage 03 的出貨值，連 `max_payload_size` 都不縮 —— demo 自己也沒縮（它 mode 1 的連線是 218 B，rung 4 只送 47 B）| **已建** | — | — | 單 radio。preset `unidir-u5a5-lock24k-phy`。**這是「抄 demo 底階 PHY」的最小版本** |
| `arm-lock24k` | ladder 釘在 rung 4，該階用到的每一格全部填 demo mode 1：ISI 2、資料連線功率與 CCA、`DATA_TX_PERIOD_MS` 3、rung 4 latency 15 ms、producer 佇列 +3，並把連線的 `max_payload_size` 縮到該階的 48 B | **已建** | — | — | 疊在 03 上。**釘階把第 3 類的 P 解開了** —— per-rung ISI 只在有多階時才有意義，釘死一階之後全域 ISI 2 就等於 demo 在那階的設定。preset `unidir-u5a5-lock24k` |

> **`arm-lock24k-phy` 為什麼只有兩格。** demo 底兩階跑的 preset 1，`swc_api.c` 是逐欄從 preset 0 複製出來的，
> 只有一欄不同 —— 原始碼的註解就寫著 `/* Preset1 = Preset0 + ISI_MITIG_2. */`：
>
> | preset 欄位 | 來源 | W240 現況 |
> |---|---|---|
> | `fec_rate` | 連線 FEC `SWC_FEC_1_2_5_0` | 相同 |
> | `chip_code` | 連線 modulation `SWC_MOD_IOOK` | 相同 |
> | `chip_repetition` | 連線的 `chip_repet`，未設 → 0 | v2.4.0 移除欄位 → 0 |
> | `reply_addr` | 寫死 0 | 相同 |
> | `expect_auto_reply` | 連線的 `ack_enable` | 相同 |
> | **`isi_mitig`** | **`SWC_ISI_MITIG_2`** | 1 |
>
> 所以「抄 demo 的底階 PHY」＝ 一個巨集。第二格（釘階）是因為 `NODE_ISI_MITIG` 是全域的，
> 只有在「只用得到那一階」時才等於 preset 1 的意思。
>
> 這一臂與 `arm-lock24k` 的分工：前者是 PHY 單獨問，後者把 J、K、O、H、N 一起加上去。
> **先燒 `-phy`** —— 它有效的話，答案就是 PHY，不必再拆七格。

> **`arm-lock24k` 這一臂為什麼值得做。** 01 與 03 各回答了「這一格重不重要」，兩次都是不重要。
> 連兩次 NG 之後，有用的問題換了形狀：與其再付四個單格 stage 的代價、而它們很可能也全是 NG，
> 不如先問「天花板用設定搆不搆得到」。搆得到就回頭二分；搆不到，
> 那是比四個 NG 更強的陳述 —— 遠端的設定空間已經窮盡，差異在應用層以下。
>
> **釘階同時把測量面縮掉一大塊**：rung 0–3 的所有值不再被用到；
> 項目 L、M（SAC 門檻）只有自動演算法會讀，manual mode 不跑它；
> §2.2.4 的 Q、R 也一併繞過（`fallback_hold_handler()` 在非 `FALLBACK_AUTO` 時直接 return）。
> 剩下唯一還不同的是項目 D —— 該階的音訊格式，24k stereo 對 48k mono，
> 位元率相同但封包率不同（600 對 571 pkt/s，重傳 6.35 對 6.67 次），要移植程式碼才能改。
>
> **`FALLBACK_PIN_SHRINK_PAYLOAD` 是這一臂裡最可疑的一格。**
> `max_payload_size` 平常是**頂階**的大小（242 B），因為連線必須能載任何一階，
> 而 preamble 是照它算的 —— 這正是 ISI 3 會在頂階變成可聽見的破音而不是 init 報錯的原因。
> 釘死一階之後那個保留額度是留給一個永遠不會送的封包；改成 48 B 等於把 slot 的其餘部分還給 preamble，
> 而那正是 ISI 2 需要的餘裕。有效果的話，先二分這一格。

### 每一階要填的欄位

- **近端遮擋**：身體遮擋下是否斷音；同時記 node 的 `rx_rej` 走勢
- **遠端掉線距離**：公尺；同時記掉線當下的 `lm` 與 coord 的 `cca_fail`
- **備註**：跟預期不符的地方寫在這裡，這比符合預期的結果有價值

---

## 5. 目前的判讀

### 5.0 反向測試的結果：階梯不是差異，底階本身才是

**2026-09-03，demo 釘在它自己的底階（48k ADPCM mono）—— 距離還是比較好。**

兩邊都釘住、都單 radio、同一條路線。這件事把問題的形狀整個換掉了：

- **階梯被排除了。** demo 的距離不依賴階梯升降，釘死照樣走得遠。
  這跟總帳 §3 第 9 條（自由跑 vs 鎖 mode 4 距離相同）一致，但更強 —— 那條只證明 W240 這邊階梯無關，
  這條證明 demo 那邊也無關。**兩邊的 ladder 都可以從候選名單上劃掉了。**
- **剩下的是兩個底階的正面對決。** 不再是「哪一階降得對」，而是
  「demo 的 rung 4 為什麼比 W240 的 rung 4 走得遠」。

> **注意這兩階在無線層面有多接近。**
> payload 47 B 對 48 B；封包率 571 對 600 pkt/s；重傳 6.67 對 6.35 次；
> 空中位元率完全相同（48k×1×4 ＝ 24k×2×4 ＝ 192 kbit/s）。**每一項都在 5% 以內。**
>
> 如果距離差是看得出來的量級，那它幾乎不可能來自這些數字 —— 5% 的重傳差不會變成肉眼可見的距離差。
> **這本身就是指向 core 的證據**，而不是指向底階參數的。
**數字：W240 五公尺、demo 八公尺以上。**

距離比 1.6。自由空間 20·log₁₀(1.6) ＝ **4.1 dB**；室內路徑指數 2.5–3 是 **5.1–6.1 dB**。
demo 在同一階上多了大約 **4 到 6 dB** 的鏈路餘裕。

**這個量級把 acc 和 48k mono 都砍掉了：**

| 候選 | 差多少 | 能買到幾 dB |
|---|---|---|
| accumulator | 6.35 → 6.67 次重傳（1.05 倍） | 重傳分集要拿 1–2 dB 大概得把次數翻倍。0.32 次 ≈ **0** |
| 48k mono vs 24k stereo | 位元率、調變、FEC、chip rate 全同，空中訊框一樣長 | **0 dB**。它改的是好不好聽，不是走多遠 |
| payload 47 vs 48 B | 2% | ≈ 0 |

**兩者都不是遠端問題的答案。** 48k mono 要移植 `sac_mode_conversion`，是這串工程量最大的一項 ——
**在 0 dB 的預期下不該開工**。它值得做的理由只剩「遠距離撐住時比較好聽」，那是另一個問題。

**ISI 2 也已經上機測過了**（2026-09-03）：三公尺明顯改善、六公尺轉身就斷。
形狀完全符合總帳 §3 第 6 條的預測 —— **近端有效，遠端沒補上**。

所以：兩邊底階在無線層面每一項都對齊了（含 ISI 2），距離還差 4–6 dB。
**4–6 dB 不可能來自剩下那些 5% 以內的數字。** 剩下的是 core。

### 5.0.1 一個沒被用到的 v2.4.0 功能

`swc_phy_mode_t` 在 v2.4.0 的公開 header 裡，prebuilt core 用得到它，**整棵 app 樹沒有一處引用**：

- `swc_node_cfg_t.dynamic_phy_mode_enabled` —— 從沒設過，const struct 零初始化 → `false`
- `swc_set_phy_mode()` / `swc_get_current_phy_mode()` —— 一次都沒被呼叫
- enum 自己寫著 `SWC_CHIP_RATE_20_48_ISI_2` ＝「ISI mitigation on preamble and payload，**10.24 MHz effective**」

有效 chip rate 減半 ＝ 每 chip 能量加倍 ≈ **3 dB**，正好是缺口的一大半。

> **但這不是 demo 贏的原因。** v1.4.0 沒有這個功能，demo 也沒在用它。
> **解釋差距**和**補上差距**是兩件事：這是 v2.4.0 給的、demo 從來沒有的一根槓桿。
>
> 而且還不知道 `node_cfg.isi_mitig = 2` 是不是已經把鏈路放進那個模式了。
> 從 header 看不出來 —— 所以 `arm-lock24k-all` 加了一行 `[PHY]` 診斷，
> 開機印出 `swc_get_current_chip_rate` / `_isi_mitig` / `_phy_mode` 的實際值。
> 這也順便修掉一個方法上的問題：ledger 到目前為止每一句關於 ISI 與 chip rate 的話，
> 都是從組態**推論**的，不是**觀測**的。

#### 讀回來了，而且這根槓桿是空的

`arm-lock24k-all` 實測（2026-09-03）：

```
[DG] v240 1796 fb=4 24kHz ADPCM   tx=0/s idle=0/s cca_fail=0/s tx_drop=0/s
[PHY] chip_rate=0 isi=2 phy_mode=0 (err 0/0/-66)
```

`-66` ＝ `SWC_ERR_DYNAMIC_PHY_MODE_DISABLED`，所以 **`phy_mode=0` 是無效值** ——
getter 被 `dynamic_phy_mode_enabled` 擋住了。但另外兩個是有效的：
`chip_rate=0` ＝ `SWC_CHIP_RATE_20_48_MHZ`，`isi=2` ＝ `SWC_ISI_MITIG_2`。

**那兩個值就足以回答問題。** 把 `swc_phy_mode_t` 五個模式的有效速率排出來：

| index | mode | effective |
|---|---|---|
| **0** | **`SWC_CHIP_RATE_20_48_ISI_2`** | **10.24 MHz** ← 目前所在 |
| 1 | `SWC_CHIP_RATE_27_30_ISI_2` | 14.15 MHz |
| 2 | `SWC_CHIP_RATE_20_48_ISI_1` | 20.48 MHz |
| 3 | `SWC_CHIP_RATE_27_30_ISI_1` | 27.30 MHz |
| 4 | `SWC_CHIP_RATE_40_96_ISI_1` | 40.96 MHz |

20.48 MHz ＋ ISI 2 就是 index 0 —— **五個裡最慢、處理增益最高的一個，沒有更慢的可以退。**
那 3 dB **早就拿到了**，而那也正好解釋 ISI 2 為什麼在三公尺明顯改善。
`dynamic_phy_mode_enabled` 開起來只能讓 core 往上面四個更快、更沒餘裕的模式跑，對距離只會更差。

**所以 §5.0.1 收掉：這根槓桿是空的，不是候選。**
它的價值變成一個否定結果 —— 應用層連「v2.4.0 有而 demo 沒有的功能」都不剩了。

#### 同一行印出來的另一件事：tx 是 0/s

`tx=0/s idle=0/s cca_fail=0/s tx_drop=0/s` —— 四個計數器全零，coordinator 沒有在發。
`fb=4 24kHz ADPCM` 表示釘階生效了，但沒有封包出去。

**如果這不只是配對前的第一行，那 `arm-lock24k-all` 量出來的任何距離都不算數。**
這一臂一次動七格，其中 `MAIN_CHANNEL_MAX_LATENCY_MS` 從 40 砍到 15（consumer queue 跟著縮）
與 `DATA_TX_PERIOD_MS` 10 → 3 都有可能弄壞管線。
`arm-lock24k-phy` 只動兩格，它的 tx 正常與否可以把問題夾在那七格裡。
**先確認這件事，再談距離。**

### 5.1 兩條線已經用量測關掉了

| 線 | 關掉它的 stage | 事前有沒有旁證 |
|---|---|---|
| CCA | 01 —— **NG** | 有。總帳 §1 量到兩種失效的 `cca_fail` 都是 0 |
| 發射功率 | 03 —— **NG** | **沒有。03 是第一次真的測它** |

**修正一個說法。** 這裡原本寫「發射功率沒有旁證，03 是第一次真的測它」——**不完全對**。
總帳 §3 已經有三條功率臂全部無效：第 3 條（level 4 對齊 demo）、第 4 條（level 4 拉到天花板
width 7 gain 0）、第 5 條（node ACK 拉到天花板）。所以功率不是完全沒測過。

03 補上的是**階梯中段**：第 3、4 條只動 level 4，第 5 條只動 ACK，
**level 1 到 3 從來沒有被改過** —— 而總帳的「已比對、不是差異來源」表把
「fallback 輸出功率 level 1–3 逐值相同」列為相同，那是拿 mode 0 比的，
而 mode 0 與 mode 1 差最多的正是中段（L2 width 3 對 5、L3 width 3–5 對 6）。

所以正確的說法是：**功率這條路先前走了四分之三，03 走完最後四分之一，結論不變。**
總帳 §3 那句「發射端這條路已經走到底」現在是五次確認而不是四次，
而且「level 1–3 逐值相同」那一列要改掉 —— 它當時不成立。

> 待補：03 的近端遮擋表現與遠端掉線距離的實測數字，以及掉線當下的 `lm` 與 `cca_fail`。

### 5.2 剩下的候選，照可能性排

1. **latency（項目 H，stage 04）** —— 第 1 類裡最尖銳的一格，而且**與總帳直接衝突**。
   底部兩階這裡是 40/40 ms，demo 是 10/15 ms，只有四分之一。
   而 40 ms 正是總帳 §2 列為「四項缺一不可」之一（30 ms 不夠、近端斷音會回來）。
   **demo 用四分之一的 buffer、單 radio、ISI 1，遠近都不斷音。**
   兩件事不可能都對，除非 demo 有別的東西在做那份工 —— 而 03 NG 之後，
   「別的東西」的範圍已經小了一圈。

2. **底階的 ISI_MITIG_2（項目 P，第 3 類）** —— 機制上最能解釋近端遮擋，
   但 v2.4.0 的 API 拿掉了 `presets[]`，應用層做不到。要問 SPARK。
   可以先用 `-DNODE_ISI_MITIG=SWC_ISI_MITIG_2` 做一個「超出參考值」的實驗臂：
   全域切等級 2 不等於 demo 的做法（demo 只在底兩階開），但在單 radio 下是唯一能逼近的手段。

3. **階梯 payload（項目 C，第 2 類）** —— 已經做過又退回。
   它改的是每包多大、多久送一次，跟 03 測掉的「每包多大聲」是不同的東西，所以 03 NG 沒有牽連到它。

4. **saved calibration（項目 I，stage 05）** —— 成本一個 `-D`，
   而且直接對應量到的失效模式：node 的 `rx_rej` 上升、coordinator 的 `cca_fail` 為 0，
   那是解碼失敗而不是通道被佔用，校正資料正是解調器吃的東西。

### 5.3 03 NG 把「差異不在設定裡」這個假說推上來了

原本這條寫在最後當備註，現在它的份量變了。無線設定已經對齊到這個程度 ——
排程、PHY、通道、CCA、發射功率全部逐值相同，單 radio、ISI 1 —— 距離還是輸。
**剩下的設定差異只有 latency、階梯 payload、底階格式、和幾格零星值。**
如果 04 到 07 也全部 NG，那答案就不在 `app_mode.c` 對應的那一層，而在：

- **兩邊 SWC 函式庫本身的版本差異**（v1.4.0 對 v2.4.0）。W240 的 core 是預編譯二進位，
  看不到裡面，所以只能從外部量。
- **demo 有而 unidir 沒有的執行期行為** —— 階梯遲滯、pairing 之後才套用的參數、
  連線建立順序、`swc_get_event` 的處理。

### 5.4 下一個該做的實驗：反過來測

**把 W240 的值搬進 demo 樹，而不是只把 demo 的值搬進 W240。**

這在以前做不到，現在可以了 —— §1.1，demo 樹已經建得起來也出得了聲。
它比繼續單向搬有力，因為它能一次分辨兩件事：

- 如果 demo 套上 W240 的 latency（40/40）之後**變差**，那 latency 就是答案，
  而且不必等 stage 04 燒完才知道。
- 如果 demo 把 W240 所有還沒對齊的值都套上去、**仍然好**，
  那整組設定就被排除了，差異必然在 SWC core 或執行期行為裡 —— 這是目前唯一能證明那件事的辦法。

**這個 bin 已經建好了。** `d:/w_audio_demo_v140` @ `5758618` 加上一個 `TEST_LOCK_HEADPHONE_BOTTOM`
開關（`app/app_cfg.h`，預設 0，不開就是出貨行為）：

```
cmake --preset Quasar-R1 -DTEST_LOCK_HEADPHONE_BOTTOM=1
cmake --build build/Quasar-R1
```

bin 在 `d:/w_audio_demo_v140/bin_local/lock-headphone-bottom/`，含 MANIFEST。它做兩件事：

| 開關 | 做什麼 |
|---|---|
| `TEST_FORCE_APP_MODE` | 強制 `APP_MODE_HEADPHONE`，**蓋過 flash 裡存的值** |
| `TEST_PIN_BOTTOM_RUNG` | `fallback_mode = fallback.count`，釘在該模式的最後一階 |

> **為什麼是「蓋過 flash」而不是改 `DEFAULT_APP_MODE`。** 那個常數只有在 flash 沒有紀錄時才會被讀。
> 任何一塊曾經在 GUI 上切過模式的板子，那個選擇會跨過重燒留著 —— 只改預設值的測試 bin
> 會安靜地跑成存起來的模式，而這顆 bin 的全部意義就是它要跑 `APP_MODE_HEADPHONE`。
>
> **配對的是 w240 的 `arm-lock24k-phy`** —— 兩邊都是單 radio、都釘在各自的最後一階。
> 兩個結果說相反的事：demo 釘住之後**距離還是好**，代表階梯與該階的內容都不是它的距離所依賴的東西，
> 差異在兩邊的 pin 都碰不到的地方（SWC core 或執行期行為）；demo 釘住之後**距離變差**，
> 代表階梯在這邊是承重的、而那個東西不在 arm 裡 —— 那是關於階梯的發現，不是關於底階的。
>
> 唯一還不同的是項目 D：這邊底階是 48k ADPCM **mono**（84 samples、47 B、acc 14/3、571 pkt/s、6.67 次重傳），
> arm 那邊是 24k ADPCM **stereo**（40 samples、48 B、acc 40/10、600 pkt/s、6.35 次）。位元率相同。
>
> **兩邊必須同一條路線、同一個朝向量**，不然兩個數字沒有可比性。

前提是要先確認的那一項：**v1.4.0 的 binary 是不是就是這份 code base**。
如果是，在 demo 樹上做的任何實驗都能直接對應到那顆已知好用的 binary；
如果不是，demo 樹的好表現本身就要先重新驗證。

### 5.5 「把 ladder 鎖在 24 kHz 不 fallback 來測」—— 已經測過了

[link_dropout_arms_ledger.md](link_dropout_arms_ledger.md) §3 第 9 條：
**自由跑 vs 鎖 mode 4，兩者掉線距離相同。** 總帳並且註明這一條同時排除了整條 ladder 的門檻調整。
前一世代（`puretone_headset`）也測過把底階縮到 24 kHz／31 B，同樣無改善。

**而且這個測法在遠端邊界上本來就分辨不出東西。** 走到掉線距離時，自由跑的 ladder
**早就已經降到底階了** —— 鎖 mode 4 和自由跑在那個距離是同一組組態，
所以它不可能量出差別。第 9 條會得到「相同」是結構決定的，不是巧合。

有鑑別力的是**反過來鎖在頂階**：

| 鎖在哪 | 掉線距離若「不變」 | 掉線距離若「明顯縮短」 |
|---|---|---|
| **96 kHz（頂階）** | ladder 對距離**完全沒有貢獻** —— 鏈路在降階能幫上忙之前就死了。這會把整個階梯（含項目 C、D）從遠端問題的候選名單上劃掉 | ladder 確實在買距離，問題變成「為什麼買到的比 demo 少」，而 C、D 重新變成有價值的實驗 |
| 24 kHz（底階） | 什麼都不知道 —— 自由跑在那個距離已經在底階 | 不會發生 |

鎖頂階要的是 `FALLBACK_96K_24BIT_UNCOMPRESSED`，`change_fallback_state()` 已經支援，
不需要改程式。**這是目前成本最低、鑑別力最高的一次測量。**

> 順帶：鎖階也會繞過 §2.2.4 的 Q 與 R —— `fallback_hold_handler()` 在
> `fallback_state != FALLBACK_AUTO` 時直接 return。所以鎖頂階同時測掉了「凍結與釘底有沒有幫倒忙」。

---

## 6. 「把 demo 的 wps core 拿過來」可行性分析

### 6.1 先講一個讓前面兩個選項都變次要的事實

**兩棵樹都出貨了同一支 SDK 範例 `audio_unidirectional`**，檔名一模一樣
（`audio_unidirectional_coord.c` / `_node.c`），v2.4.0 是 2645 行、v1.4.0 是 2355 行。
而且 v1.4.0 的 SDK 自己就帶著 `audio-unidirectional-quasar` preset。

所以有一個**零移植的 core 對 core 測試**：把原廠自己的單向範例在兩個 SDK 上各建一版，
同一塊 Quasar EVK、把組態調成一樣，量距離。

這把「應用程式」整個從比較裡拿掉。v1.4.0 的範例走得比 v2.4.0 的範例遠 →
core 就被證實了，一個下午，不用寫任何一行程式。走得一樣遠 →
差異回到我們的 app，而前面所有的對齊結論都要重新看。

**這件事應該排在 6.2、6.3 之前做。** 它決定那兩個選項值不值得評估。

### 6.2 方向 A：把 v1.4.0 的 core 搬進 W240

**前提成立**：v2.4.0 的 core 只有 prebuilt `.a`（`core/wireless/prebuilt/`，七個變體），
唯一的原始碼是 HAL facade；v1.4.0 的 core 是 51 個 `.c`、約 **35,110 行**全開源。

**但這不是換 core，是換掉 app 底下的一切。** v2.4.0 把 `swc_node_t*` handle 整個拿掉、
改成單例，所以幾乎每個呼叫的簽章都變了：

```
v240: swc_init(cfg, node_cfg, callback, err)        v140: swc_init(cfg, callback, err)
v240: swc_connection_init(cfg, err)                 v140: swc_connection_init(node, cfg, err)
v240: swc_setup(err)                                v140: swc_setup(node, err)
```

`puretone_unidirectional` 用到的 33 個 SWC API 裡：**只有 3 個簽章相同**
（`swc_connection_get_payload_buffer`、`swc_connection_send`、`swc_get_status`），
19 個簽章不同，11 個 v1.4.0 根本沒有（`swc_channel_list_init`、`swc_radio_module_calib`、
`swc_connection_set_channels` / `_fallback_channels`、`swc_core_init`、三個 `swc_get_current_*` 等）。

而且不只 app：

| 元件 | 用到幾個 SWC API | 行數 |
|---|---|---|
| `module/spark_pairing` | 24 | 2,847 |
| `core/audio` | 12 | 9,119 |
| `app/common/at_cmd_core` | 5 | 1,861 |
| `backend/.../wireless_core_backend` | **反方向的 46 個 `swc_hal_*`** | 410 |

最後那一列是另一份合約：core 呼叫 BSP。**46 個裡有 22 個 v1.4.0 不存在** ——
QSPI access mode、non-blocking transfer IRQ、begin/end transfer 拆分。所以無線 BSP 膠水層也要重寫。

**淨結果**：要換掉 core、audio core、pairing、radio HAL —— app 底下的每一層。
不是「借他們的 core」，是「把整個 SDK 降版、只留 app」，
而 app 本身還要重寫成舊 API。約 12,000 行既有程式改寫 ＋ 35,000 行 core 搬進來
＋ 一份少了一半符號的 HAL 合約。

### 6.3 方向 B：把 W240 的 app 搬進 v1.4.0 那棵樹

**成本低很多，而且風險完全不同。**

`d:/w_audio_demo_v140/lib/sdk/` 不是只有 core —— 它是**一套完整的 SPARK SDK v1.4.0**：
`app / backend / bsp / core / driver / library / middleware / module / third-party / toolchain`，
外加自己的 `CMakePresets.json`。**而且它已經在這塊硬體上跑起來了** ——
`Quasar-R1` 建得出 dongle/headset 並實機出聲。

所以 core、HAL、BSP、driver、pairing、audio core **全部免費，而且已經驗證過**。

要搬的（約 10,600 行）：

| | 行數 |
|---|---|
| `puretone_unidirectional`（含 config、facade） | 6,377 |
| `at_cmd_core` | 1,861 |
| backend 膠水層 | 1,336 |
| `at_module` | 560 |
| `link_data` ＋ `reconnect_store` | 473 |

要改寫的：33 個 SWC 呼叫（存活 3 個）、34 個 SAC 呼叫
（20 個相同、8 個簽章不同、3 個真的缺 —— `sac_fallback_set_current_mode` /
`_get_current_mode` / `_mode_set_active_state`，v1.4.0 有對應功能但名字不同）。
而 `lib/sdk/app/example/audio_unidirectional` 就是現成的骨架，已經接好 v1.4.0 的 API。

**大約是方向 A 的三分之一，而且 app 底下什麼都不動。**

### 6.4 建議順序

1. **6.1 的 core 對 core 測試。** 零移植，一個下午，而且它決定後面兩項值不值得做。
2. 若證實是 core → **走 B，不要走 A**。
3. **不論結果如何都要找 SPARK。** 他們手上有 v2.4.0 的原始碼，
   同一顆 SR1120、同樣 20.48 MHz ＋ ISI 2 ＋ 相同發射功率，接收餘裕少 4–6 dB
   是他們的 bug，不是一萬行移植能解決的問題。

> **一個不是工程量的限制。** 出貨在 v1.4.0 上等於放棄 v2.4.0 的所有修正
> （程式碼註解裡提到的 TDMA re-sync fix 等）以及原廠往後的支援。
> 這是產品決定，不是只有工時。

### 6.5 §6.1 已經建出來了

兩邊都建好，bin 在 `bin/demo-align/core-ab/`（`v240/` 與 `v140/`，含 MANIFEST）。

```
v2.4.0：cd d:/w240              && cmake --preset core-ab-v240-audio-unidir
v1.4.0：cd d:/w_audio_demo_v140/lib/sdk && cmake --preset audio-unidirectional-quasar
```

兩邊 configure 都報 `SWC_RADIO_COUNT = 1` 與 `STM32U5A5xx`。組態逐值相同：
13 samples / 2ch / 24-bit / 78 B、1 階 16-bit fallback、pool 6000+10000、
`DATA_TX_PERIOD_MS` 10、schedule 200 µs × 50、channels `{163,171,179,187,195}`、
CCA 204 / 4 / 6 / 6。

**已知還差一格：發射功率。** 巨集在改版時被改名，哪個餵給哪條連線要讀 `.c` 才知道，還沒查。
差一級 gain 遠小於在追的 4–6 dB，不影響第一次量測 —— 但如果兩邊結果接近，這是第一個要先釐清的。

#### 兩件當初沒預料到的事

**一、v1.4.0 的 SDK 建不出自己的範例。** `lib/sdk` 不是乾淨的 release ——
它的 audio core 和 Quasar BSP 都往前走了，範例被留在後面。修了 15 處，全是 API 形狀、沒有行為改動：

| 舊 | 新 |
|---|---|
| `sac_fallback_get_defaults()` ＋ `instance.cca_max_try_count` | 每階宣告成 `sac_fallback_mode_t`、用 `sac_fallback_add_mode` 註冊並掛上處理級 |
| `sac_fallback_gate_is_fallback_on` / `_off` | 都變成 `sac_fallback_gate_is_process_active` |
| `sac_fallback_is_active()` | `sac_fallback_get_current_mode_index()` |
| `sac_error_handler(status)` | 多了 `func`、`line` 兩個參數 |
| `quasar_audio_init()` / `_deinit()` | 拆成 I2C 與 SAI 兩半（照同棵樹裡能跑的 `app_analog_backend.c`） |

**SWC 呼叫一個都沒動** —— 那正是重點：範例本來就講 v1.4.0 的無線 API，不碰它才能讓無線 core 當唯一變數。

**二、兩邊的 audio core 也不完全相同。** 這修正了我先前的說法。
v1.4.0 的 `sac_fallback` 用 mode 指標模型、v2.4.0 用 index 模型；`sac_error_handler` 簽章不同；
puretone 用到的 SAC API 裡 20 個相同、8 個簽章不同、3 個沒有對應。

所以這**不是嚴格的「同 app、單一變數」**，而是「相同的應用邏輯 ＋ 相同的空中組態，
底下兩個世代的 audio core ＋ 兩個世代的 wireless core」。

> **對「量距離」而言這可以接受**：link budget 由 radio、wireless core 與空中組態決定，
> 而空中組態逐值相同。audio core 決定 sample 是什麼，不決定它傳多遠。
> 但這對音質或延遲的比較就不成立。

#### 兩個結果各代表什麼

| | 意義 |
|---|---|
| **v140 明顯較遠** | wireless core 就是差異，應用層對齊工作到此為止。這是前四階一直指向、但無法證明的結論 |
| **兩邊一樣遠** | core 被洗清，差異回到應用層或其組態 —— 那表示 ledger §2.1「已經對齊」清單裡又有東西是錯的 |

**兩邊都要成對燒（v240 coordinator 不會跟 v140 node 通）**，走跟 5 m / 8 m 同一條路線、同一個朝向。

#### 第一版 v140 bin 配得上但當住 —— 已修

`sac_fallback_add_mode()` 有一道檢查：

```c
SAC_CHECK_STATUS(mode->sample_count == 0, status, SAC_ERR_FALLBACK_INIT_FAILURE, return);
```

而 `sac_fallback_mode_get_defaults()` 從 `{0}` 起手、**從來不設 `sample_count`**，我補的階層註冊也沒設，
所以 `add_mode` 失敗、`ASSERT_SAC_STATUS` 卡住。配對發生在音訊初始化之前，
所以症狀正好是「配得上、然後沒聲音」而不是連不上。

兩階都補上 `sample_count = 13`，由 78 B 的空中 payload 推導（13 × 2ch × 3 B）而不是寫死。
兩階載的都是同樣 13 個 sample —— fallback 階的差別是打包成 16-bit，不是載得比較少。

> **這一格不能從 v2.4.0 那邊照抄**：它的 `sac_fallback_mode_cfg_t` 預設值本身就帶可用的
> `sample_count`，所以它的範例從來不用設。這是兩個 audio core 的**第三個**差異 ——
> 前兩個是 mode 指標 vs index 模型、以及 `sac_error_handler` 的簽章。
>
> 同一個函式對 TX 端還有第二道檢查（`consumer_buffer_load_threshold_tenths` 預設 13，
> 必須小於 `consumer_buffer_size_tenths` ＝ `SAC_LATENCY_QUEUE_SIZE` × 10 ＝ 110），
> 這次改用靜態驗證而不是再上板試一次。

#### 補了 sample_count 之後還是當 —— 改成讓板子自己說在哪

補 `sample_count` 是必要的但不是全部。與其猜第三次，這一版讓失效自己現形：

| 訊號 | 怎麼判讀 |
|---|---|
| **RGB 變紅** | `facade_print_error_string()` 在印之前會把 RGB 設紅，**只有 SAC assert 會這樣**。當機但燈不紅 ＝ 別的失效，audio core 可以排除 |
| **USB CDC** | 這支範例的 console 是 `tud_cdc` 不是 UART，要開板子的 USB 序列埠才看得到 |
| **那一行** | `sac_error_handler` 現在印 `SAC Error <code> at <function>:<line>`，不再只有錯誤碼 |

另外兩件事**用讀原始碼確認過不是原因**，不用再試：

- **I2C 拆分**：`facade_board_init()` 早就呼叫過 `quasar_audio_init_i2c()`，
  這正是 `max98091_reset_codec()` 放在那個位置能work的原因。我先前多加的那次是冗餘的，已移除 ——
  該處只該有 `quasar_audio_init_sai()`。
- **`add_mode` 的位置**：`sac_fallback_init()` 設 `_internal.pipeline`，
  而它是在 `sac_pipeline_setup()` 期間由處理級的 init 呼叫的，
  所以緊接在那之後註冊階層是對的位置。它同時會 memset `_internal`，
  所以**放在前面反而會被清掉**。

#### 音訊為零的原因：SWC 端點缺了 `.endpoint` 回指標

coordinator 的統計把它指出來了：

```
Consumer  Buffer Load: 11 / Size: 11      ← 滿的
          Buffer Overflow Count: 每秒 +3700
<<< TX Audio Connection >>>
  Packet Sent And ACK'd:        2
  No Packet Transmission:  100.00%
```

**SAC 一直在排隊、SWC 一個都沒收到。** `ep_swc_action_consume()` 和 `_produce()` 開頭都有：

```c
if ((swc_instance == NULL) || (swc_instance->connection == NULL) || (swc_instance->endpoint == NULL)) {
    return 0;
}
```

而 SDK 範例只設 `.connection`，**從來沒設 `.endpoint`** —— 也沒有任何地方會自動填。
所以每次 consume 都直接 return 0。

> **能跑的 demo app 兩個都設**（`app/dongle.c:1730-1731`、`2089-2090`）。
> 這是「範例落後於同一棵樹裡的核心」的第四個實例，
> 前三個是 SAC fallback 的 mode 模型、`sac_error_handler` 簽章、以及 `presets` 必填。
>
> 那 **2 個送出的封包**是 `ep_swc_consumer_start()` 直接發的 zero-length 開場包 ——
> 它繞過這道守衛，所以計數正好是 2。每個數字都對得上。

順帶也修掉起始階層：`sac_fallback_add_mode` 結尾有 `/* Fallback starts on last mode. */`，
每次 add 都把 current 指向剛加的那個，所以加完兩階會停在最後一階。
補上 `sac_fallback_set_fallback_mode(&inst, 0, &status)`，兩個角色都有。
（`Mode usage: [0] 00.01%` 證實它生效了 —— 從 mode 0 起跳，然後因為佇列塞死才掉下去。）

> **門檻刻意不調。** `consumer_buffer_load_threshold_tenths` 預設 13，
> 而 v2.4.0 的 `sac_fallback_mode_get_defaults()` 也是 13 —— 兩邊一致，A/B 才誠實。
> 佇列一旦正常流動就不會長期停在 110。

#### 鏈路起來了，資料連線健康

SAI 修好之後兩個角色都走完 `app_init()` 並進主迴圈，**資料連線健康**：
收包率 99.2%、`Link Margin Block Average` 約 310（coord 313 / node 309）。

但 node 的音訊連線是完全零：

```
<<< RX Audio Connection >>>
RX Timeslot Occurrence:   418346
  Packet Successfully Received:   0 (00.00%)
  No Packet Reception:       418346 (100.00%)
Packet Rejected:                0
```

`Rejected = 0` ＋ `No Packet Reception = 100%` ＝ **不是收到後拒收，是根本沒有封包到**。
node 的 consumer 也在 underflow（85 次），符合預期。

Codec 側查過沒問題：`max98091_init` 在 `record_enabled` 下會選 LINE A/B、開兩個 ADC，
而且把 codec 設成 **I2S master**（`master_mode.bit.mas = 0b1`），
配上 SAI 的 `SLAVE_MODE_MCLK` 是正確的時鐘安排。SAI 啟動鏈路也完整
（`sac_pipeline_start` → endpoint `start` → `quasar_audio_sai_start_read_non_blocking`）。

**但 node 的統計露出另一個 bug：`Mode: [1] 48kHz 16-bit`** —— 階梯停在 fallback 階而不是 mode 0。
原因在 `sac_fallback_add_mode` 的結尾：

```c
/* Fallback starts on last mode. */
instance->_internal.current_mode = mode;
```

每次 add 都把 current 指向剛加的那個，所以加完兩階就停在最後一階。
w240 版的同一支範例後面有一行明確的 `sac_fallback_set_current_mode(..., 0, ...)`，
**我補階層註冊時漏了它**。已加上 `sac_fallback_set_fallback_mode(&inst, 0, &status)`。

> 這是否就是零音訊的原因還不知道 —— 兩端都在同一階，理論上仍該通。
> 要分辨還缺一個數字：**coordinator 的 `<<< TX Audio Connection >>>`**。
> 它是 0 就是 coordinator 沒在產生／送出（SAI RX 側）；
> 它在送而 node 收 0，就是兩個角色的音訊連線在無線層不對盤 —— 那會是更有意思的發現。

#### 找到了：SAI 停在 master mode，codec 沒有時鐘

追蹤一次就定位：`[STAGE] 1 2 3 4` 然後白燈 —— `app_init()` 走到
`facade_audio_coord_init()` 就沒再出來。`quasar_sai_config_t` 有**三個欄位從來沒被填**，
而其中一個決定 codec 會不會運轉：

| 欄位 | 原本 | 後果 |
|---|---|---|
| **`sai_mode`** | 0 ＝ `QUASAR_SAI_MASTER_MODE` | **master SAI 自己產生時鐘、不輸出 MCLK** → MAX98091 沒有時鐘 → `max98091_init()` 的阻塞式 I2C 等一顆無法回應的晶片 |
| `sai_protocol` | 0 | 未指定 |
| `sai_audio_frequency` | 0 | 未指定 |
| `tx`／`rx_sai_mono_stereo` | 各只填一半 | 那個 enum 沒有合法的 0，所以沒填的那半是非法值而不只是「沒用到」 |

修法照能跑的參考（`backend/quasar/app/app_analog_backend.c`）：
`SLAVE_MODE_MCLK`、`I2S_LSBJUSTIFIED`、`48K`，並把兩個 mono/stereo 欄位都填齊。
參考裡那行註解說得很清楚：**「先啟動 codec 需要的 MCLK，它才能寫自己的時鐘設定」**。

> **沒有「舊函式會補齊」這回事。** 範例呼叫的統一版 `quasar_audio_init()`
> 在這棵樹裡不存在，連 git 歷史裡都沒有 —— 它就是最初那 15 個編譯錯誤的第一個。
> 所以這個結構是照參考**補齊**的，不是**還原**的。

#### 追蹤方式：兩個角色都印 `[STAGE] n`

CDC 是會動的（它印出過 `SWC core init failed, err 3`），所以純靠 printf 是可行的 ——
先前四輪「CDC 無輸出」的意思是**當時沒有任何東西被印**，不是通道壞掉。

`app_init()` 現在每完成一步就印一次，同時把步號放到四顆 user LED 上、RGB 轉白：

| stage | 完成了什麼 | 失敗時的顏色 |
|---|---|---|
| 1 | 進入 `app_init()` | — |
| 2 | `app_swc_core_init()` | **紅** ＋ 錯誤碼 |
| 3 | `swc_connect()` | **黃** ＋ 錯誤碼 |
| 4 | `app_audio_core_init()` | **青** ＋ `sac_status` |
| 5 | `facade_audio_*_init()`（codec ／ SAI） | **無** —— 這一段完全不檢查狀態 |
| 6 | `sac_pipeline_start()`（僅 coordinator） | **青** |
| 7 | timer 啟動、`app_init()` 即將返回 | — |

**stage 4 印出來但沒有 5，就代表卡在 `facade_audio_*_init()` 裡面**，
而那裡唯一能無限期阻塞的東西是 codec 的阻塞式 I2C。這是燒之前先寫下的預測。

> 同一版也修掉前一版的一個 bug：兩個 fault 標記都落在第一個失敗區塊裡，
> `swc_connect` 失敗會顯示紅色而不是黃色。

#### 根因：`presets` 陣列變成必填，而範例沒跟上

插樁後板子回報 **`SWC core init failed, err 3`**。
v1.4.0 的 `swc_error_t` 是從 `SWC_ERR_NONE = 0` 開始的純序數，所以 3 ＝ **`SWC_ERR_NULL_PTR`**，
來源是 `swc_connection_set_fallback_cfg()`：

```c
CHECK_ERROR(cfg->presets == NULL, err, SWC_ERR_NULL_PTR, return);
```

範例填了 `.enabled`、`.fallback_mode_count`、`.thresholds`、`.cca_try_count`，
**就是沒填 `.presets`**。這個欄位在範例最後一次更新之後才變成必填 ——
跟 audio core 那些呼叫是同一種脫節，只是這個發生在**無線層**，
所以這支範例在它旁邊那顆 core 上從來就連不起來。

> **卡住這件事的偏偏就是 `presets[]`，值得停一下。**
> 那正是讓 SPARK audio demo 底兩階跑 `SWC_ISI_MITIG_2` 的陣列，
> 也是 v2.4.0 從這個結構裡**刪掉**的欄位 —— §2.2.3 項目 P，新版 API 唯一表達不出來的那一格。

修法是給一個單元素陣列 `{0}`，也就是 base PHY preset：
preset 0 ＝ 連線的 modulation ＋ FEC ＋ `node_cfg.isi_mitig`，而**兩邊範例都沒設 `isi_mitig`**，
所以兩邊都是 ISI 等級 0。

**這裡填 0 而不是 1 才是對的**：v2.4.0 根本沒有 `presets[]`，
它的 fallback 階只能跑 base PHY，兩邊對齊才能讓 wireless core 成為唯一變數。
填 `{1}` 是「demo 式」的實驗臂，屬於另一個實驗。

#### 之前的症狀，以及為什麼看起來像三個故障

我先前說紫燈代表 `app_init()` 跑完了 —— **那是錯的**。看配對成功那段的順序：

```c
facade_notify_pairing_successful();   /* 紫燈在這裡設 */
app_init();                            /* 卡在這 */
device_pairing_state = DEVICE_PAIRED;  /* 沒跑到 */
```

後續回報「USER_1 沒作用、紫燈長亮、CDC 無輸出」—— **三個症狀是同一個原因**：
`device_pairing_state` 從沒變成 `DEVICE_PAIRED`，所以主迴圈走 unpaired 分支
（USER_1 綁的是 `enter_pairing_mode()` 而不是 `unpair_device()`，按了看起來沒反應），
`print_stats()` 也不會跑，CDC 因此沒有輸出。

`app_init()` 開頭有兩個**裸的 `while(1)`**，不設燈也不印訊息：

```c
app_swc_core_init(&addr, &swc_err);  if (swc_err != SWC_ERR_NONE) { while (1) {}; }
swc_connect(&swc_err);               if (swc_err != SWC_ERR_NONE) { while (1) {}; }
```

兩處都改成先印出**是哪個呼叫失敗、`swc_error_t` 是多少**，再卡住。
`facade_print_error_string()` 會把 RGB 轉紅 —— 所以**紅燈取代紫燈**就代表失敗在這兩處，
不需要接 USB 也判斷得出來。TinyUSB 是中斷驅動的（IRQ 裡 `tud_int_handler`、
timer callback 呼叫 `tud_task`），所以卡在 `while(1)` 裡訊息仍然送得出去，前提是主機端開著那個埠。

> **注意這是 SWC 的失敗路徑，而讓這支範例能編譯的過程中我一行 SWC 都沒改。**
> 如果真的是這裡，那是原廠範例自己的無線設定在 v1.4.0 的 core 上失敗。

#### 前一個判讀（保留，因為那個修正是真的）：這支範例不自己產生音源

實測回報「紫燈、沒有輸出」。**紫燈是 `facade_notify_pairing_successful()`** ——
配對成功的正常指示，不是錯誤。而且它在 `app_init()` **之後**才維持著：
SAC assert 會先 `facade_led_all_off()` 再轉紅，紫燈代表整段初始化跑完了。

沒聲音是這支範例的設計：

| 角色 | codec 設定 | 意思 |
|---|---|---|
| coordinator | `record_enabled = true`、`playback_enabled = false` | 從 line-in **錄**進來送上空中 |
| node | `record_enabled = false`、`playback_enabled = true` | 收下來**播**出去 |

**它是「line-in → 無線 → 耳機」的串流範例，內部不產生任何音訊。**
coordinator 的 line-in 沒接訊號源，送出去的就是無聲。
這跟 puretone 的測法不同 —— 那支自己會產生音源，插上就有聲音。

> **所以 §6.1 的量測程序跟前面幾階不一樣**：要在 coordinator 的 line-in 餵一個訊號
> （手機、訊號產生器、1 kHz 音檔都行），node 接耳機或喇叭，才聽得到掉音。
> 或者不靠耳朵，開 USB CDC 看連線統計 —— 這支範例的 console 是 CDC 不是 UART。
>
> **附帶一提，前兩次回報的「當了」可能也是同一回事**（沒聲音而非當機）。
> `sample_count` 那個修正本身是真的 bug —— `add_mode` 失敗會讓 assert 觸發並轉**紅**燈 ——
> 但既然現在是紫燈，無從分辨它是被修好的還是一直都沒觸發。下次先報燈色再報症狀。

---

## 7. §6.1 的結果：core 被排除，而 8 m 是離群值

> **標題已作廢，2026-09-03。** 這一節的結論 —— core 被排除 —— 在 §10.3 撤回。
> A/B 的兩側都沒有呼叫 `swc_connection_set_modulation()` 或 `swc_connection_set_fec_ratio()`，
> 兩邊都跑函式庫預設，實驗把它該變動的東西固定住了。
> 修正後的 A/B 記在 §11：兩顆 core 對同一個改動的反應幅度一致，嫌疑**紮實地降低**，但仍不是排除。


**2026-09-03 實測：SDK 自帶的 `audio_unidirectional` 範例修好之後聲音正常，
斷音距離與 v240 側接近。**

同一支 app、同一份空中組態、同一塊 Quasar u5a5、單 radio ——
換掉底下的 wireless core（v1.4.0 對 v2.4.0）**距離沒有變**。

這正是 `bin/demo-align/core-ab/MANIFEST.txt` 事前寫下的第二種結果：
**core 被洗清，差異回到應用層或其組態。**

### 7.1 四份韌體，三份都在 5 m

| 韌體 | wireless core | 距離 |
|---|---|---|
| `puretone_unidirectional` | v2.4.0 | ~5 m |
| SDK `audio_unidirectional` | v2.4.0 | ~5 m |
| SDK `audio_unidirectional` | **v1.4.0** | **~5 m** |
| `SPARK_AUDIO_DEMO`（`APP_MODE_HEADPHONE`，釘底階） | v1.4.0 | **8 m 以上** |

**問題的形狀變了。** 原本是「為什麼 W240 比 demo 差 4–6 dB」，
現在是「**為什麼 audio demo 比其他三個都好 4–6 dB**」——
包含比跑在同一顆 v1.4.0 core 上的原廠範例好。

那三份互相之間差異很大（排程 21 vs 50 槽、payload 44–242 B、階數 2 vs 5、
功率表完全不同），卻都落在同一個距離。**一組差異很大的組態收斂到同一個數字，
通常表示限制它們的東西不在那些組態裡。**

### 7.2 因此最該先驗的是硬體，而它從來沒被驗過

這整份 ledger 到目前為止假設「同一塊板子」，但**沒有一處記錄那件事被確認過**。
如果 demo 是在 A 對板子上量的、其他三個在 B 對板子上量的，
4–6 dB 完全可以是天線焊接、連接器、屏蔽或某顆 SR1120 的個體差異。

**這個假說解釋了每一個既有觀測**：為什麼六格功率對齊無效、
為什麼 CCA 無效、為什麼 ISI 2 只改善近端、
為什麼換 core 沒動、為什麼三份組態迥異的韌體都停在同一個距離。
沒有其他候選能同時解釋這五件事。

**驗法：把板子對調。** 用同一對板子跑 demo 和 puretone 各一次；
再用另一對跑同樣兩次。半小時，不用寫程式。

- 8 m 跟著**韌體**走 → 硬體排除，回到應用層找那個還沒被發現的差異
- 8 m 跟著**板子**走 → 我們追了一整輪的是硬體差異，前面所有 NG 都合理了

> 在這之前，繼續搬設定沒有意義 —— §2.2 的第 1 類已經全部對齊並量測過，
> 第 2、3 類的量級（acc 5%、mono 0 dB）撐不起 4–6 dB，而 core 剛剛被排除。
> **參數空間是空的，這是 §5.3 早就寫下的話，只是當時還留著 core 這條路。**

### 7.3 `arm-lock24k-phy` 實測：近端修好，遠端仍 5 m

**2026-09-03。** `[PHY] chip_rate=0 isi=2` 確認 ISI 2 生效、`fb=4` 確認釘階生效。

- **近端：修好了。** ISI 2 ＋ 釘底階把 arms ledger §3 第 6 條那個失效關掉了。
  **這一臂把兩個失效分開了** —— 這是整個調查第一次做到。
- **遠端：還是 5 m**，對上 demo 釘 rung 4 的 8 m。

#### 一個沒預期到的數字

```
[HS] fb=4 24kHz ADPCM   rx=598/s rej=43/s miss=2925/s fill=16% lm=115
```

`rx=598/s` 對上 coordinator 的 600 pkt/s，音訊完整到達；`miss=2925/s` 是空閒時槽（3810 − 600），正常。

**但 `rej=43/s` —— 到達卻解不出來的佔 6.7%。** demo 的統計是 `4 / 10997` ＝ **0.04%**。
**差 170 倍，而且兩邊同 PHY、同 ISI 2、payload 幾乎同大小。**

`rej` 爬升正是總帳認定的解碼失敗特徵。這是目前唯一一個「有數字、有量級、且兩邊差很多」的指標。

#### 我先前判斷錯的一格：連線保留的 payload

| | 音訊連線 `max_payload_size` |
|---|---|
| puretone（`SHRINK=0`） | **242 B** |
| demo mode 1 | **218 B** |
| puretone（`SHRINK=1`） | 48 B |

`arm-lock24k-phy` 用 `SHRINK=0` 的理由是「demo 也不縮」—— **但 demo 保留的是 218 不是 242**，
所以 `SHRINK=0` 並沒有對上 demo，而是比 demo 多保留 11%，還疊在 ISI 2 更長的 preamble 上。

preamble 是照這個保留值算的、必須連同最大 payload 一起塞進 250 µs slot ——
**過度保留的連線在 ISI 2 下是唯一能用單一原因同時解釋兩個症狀的候選**：
訊框卡在 slot 邊緣就會近距離表現為拒收、遠距離表現為距離損失。
清單上其他項目都解釋不了那個拒收率（acc 差 5%、mono 依構造是 0 dB）。

下一臂 `arm-lock24k-phy-shrink` 只動這一格。

- `rej/s` 掉向 0 → 保留值就是問題，再量距離；有動就是它，mono 不用做
- `rej/s` 維持 43/s → 不是它，下一個要測的是**兩顆 core 在 ISI 2 下有沒有差異** ——
  那正是 core A/B 看不到的缺口，因為它刻意讓兩邊都跑 preset 0

### 7.4 `arm-lock24k-phy-shrink` 實測：聲音正常，仍然 5 m

保留值 242 → 206 B（對稱套用到兩個角色）之後聲音正常，**距離沒有動**。
過度保留的假說被排除。

---

## 8. 已測為 5 m 的完整清單

**只有一個組態達到 8 m：原生 `SPARK_AUDIO_DEMO`（`APP_MODE_HEADPHONE`，釘底階 48k ADPCM mono）。**
其餘全部 5 m —— 包括**原廠自己的 SDK 範例跑在 v1.4.0 的 core 上**。

### 8.1 依「這一格被排除了」分類

| # | 試的東西 | 結果 | 來源 |
|---|---|---|---|
| 1 | CCA try count 2 → 14（近端） | 5 m | 總帳 §3.1 |
| 2 | CCA try count（遠端） | 5 m，且結構上不可能有效（`cca_fail` 恆 0） | 總帳 §3.2 |
| 3 | fallback L4 功率 ＝ demo 值 | 5 m，量兩次 | 總帳 §3.3 |
| 4 | fallback L4 功率拉到天花板（width 7 gain 0） | 5 m | 總帳 §3.4 |
| 5 | node ACK 功率拉到天花板（width 7 gain 0） | 5 m | 總帳 §3.5 |
| 6 | ISI level 3 | 頂階爆音，不可用 | 總帳 §3.7 |
| 7 | 底階 buffer 30 ms | 5 m ＋ 近端回來 | 總帳 §3.8 |
| 8 | 自由跑 vs 鎖 mode 4 | 兩者同距離 | 總帳 §3.9 |
| 9 | radio saved calibration ＝ true | 5 m | 總帳 §3.10 |
| 10 | 前一世代：底階縮到 24 kHz／31 B | 5 m | 總帳 §4 |
| 11 | main CCA 4 ＋ fallback 8/11/13/15 | 5 m | stage 01 |
| 12 | **完整功率表對齊 demo mode 1**（base ＋ L1–L4 ＋ node ACK ＋ `TX_PULSE_WIDTH_MAX=0`） | 5 m | stage 03 |
| 13 | **釘 rung 4 ＋ ISI 2** | **近端修好**，遠端 5 m | `arm-lock24k-phy` |
| 14 | 同上 ＋ 連線保留 242 → 206 B | 5 m | `arm-lock24k-phy-shrink` |
| 15 | **SDK 範例跑 v2.4.0 core** | ~5 m | `core-ab/v240` |
| 16 | **SDK 範例跑 v1.4.0 core** | ~5 m | `core-ab/v140` |

### 8.2 這張表關掉了什麼

- **不是 core。** 第 16 條：原廠範例跑在 demo 自己那顆 v1.4.0 core 上，一樣 5 m。
- **不是 SDK 版本。** 第 15、16 條同距離。
- **不是排程。** puretone 與 demo 同為 21 槽 20:1；範例是 50 槽 —— 三者都 5 m。
- **不是發射功率。** 第 3、4、5、12 條涵蓋 level 4、天花板、ACK、以及整張表。
- **不是 CCA。** 第 1、2、11 條，且 `cca_fail` 在所有距離恆為 0。
- **不是 ISI。** 第 6、13 條：等級 2 修好近端、對遠端無效；等級 3 不可用。
- **不是階梯反應或門檻。** 第 8 條，且釘階把整套階梯機制繞掉了。
- **不是 buffer 深度。** 第 7 條。
- **不是 radio 校正。** 第 9 條。
- **不是連線保留值。** 第 14 條。

### 8.3 剩下的

**應用層只剩兩格，而它們是同一格的兩面：**

| 項目 | puretone 釘 rung 4 | demo 釘 rung 4 |
|---|---|---|
| 格式 | 24 kHz ADPCM **stereo** | 48 kHz ADPCM **mono** |
| accumulator | 40/10 ＝ 4.0 | 14/3 ＝ 4.667 |
| 封包率 | 600 pkt/s | 571 pkt/s |
| 每包重傳機會 | 6.35 | 6.67 |
| payload | 48 B | 47 B |

**我一直用「同位元率 → 0 dB」把這一格擋在後面。** 那個論證在單包層面是對的：
同調變、同 FEC、同 chip rate、同大小的訊框，單次傳輸的存活機率一樣。

**但它現在是唯一還站著的候選**，而經驗證據壓過我的推論 ——
唯一達到 8 m 的組態就是唯一用這個格式的組態，而其他十六格都被量掉了。

> **所以應該做了。** 不是因為我改變了對物理的看法，是因為消去法已經把它逼成唯一解。
> 要移植 `sac_mode_conversion` 與 `sac_compression_stereo_mono_process`，
> 兩者在 v1.4.0 那棵樹裡都有現成原始碼。
>
> 另一個仍未測的是「兩顆 core 在 **ISI 2** 下有沒有差異」—— core A/B 刻意讓兩邊跑 preset 0，
> 所以那個缺口還在。但第 16 條已經讓它變得不太可能。

---

## 9. 移植 mono 之前：先問 8 m 是不是真的來自那一階

### 9.0 我上一節的話造成了誤解，先修正

§8 結尾我寫「該做了 —— 消去法把它逼成唯一解」，然後說「`sac_mode_conversion` 在 v1.4.0
那棵樹裡有現成原始碼」。**我沒有寫清楚要搬去哪裡**，兩個目的地被我混成一句話。使用者的反問
「可以八米那個 case 現在用的同一個 core，不同 app 就不同，所以還能怎麼移植？搬 mono 到 v140
的 unidir app？」是這句話沒寫清楚的直接結果。

三個可能的目的地，成本差很多：

| 目的地 | 那棵樹已經有的 | 要補的 | 判斷 |
|---|---|---|---|
| `d:\w240` puretone_unidirectional | accumulator、1:2 與 1:4 resampler、ADPCM、五階梯 | stereo→mono 一級 | 真要移植是往這裡，這是產品 |
| `w_audio_demo_v140` 的 SDK 範例 `audio_unidirectional` | 只有 24-bit / 16-bit 打包 | ADPCM、accumulator、resampler、mono，幾乎整條管線 | **最貴**，而且它跑 ISI 0、每包 1.33 次嘗試，本來就是個爛宿主 |
| demo app 本身（改它，不是搬進它） | 全部都有，階層是 `app_mode.c` 裡的一張表 | 什麼都不用寫 | 見下 |

所以使用者猜的那個方向（搬進 v140 範例）是三者中最貴的一個，不是最省的。

### 9.1 這一階免費就能判死活

demo 自己就有一階 48 kHz ADPCM **stereo**：`APP_MODE_HEADPHONE` 的 mode 3。而 8 m 是釘在
mode 4（mono）量到的。

| | mode 4（量到 8 m） | mode 3（這一版） |
|---|---|---|
| 格式 | 48 kHz ADPCM **mono** | 48 kHz ADPCM **stereo** |
| sample count | 84 | 52 |
| payload | 47 B | 60 B |
| accumulator | 14/3 | 26/9 |
| 封包率 | 571 /s | 923 /s |
| 重傳嘗試 | 6.67 | 4.13 |

改一個數字就能編出來，不用寫任何新程式碼。

**這個測試只在一個方向上決定性，而那正好是省錢的那個方向：**

- **還是 8 m** → 兩個 channel 數不同、payload 不同、嘗試次數不同的階層都到得了 8 m，那 8 m
  就不是那一階帶來的，成因在階層之上。**mono 移植不必付**。
- **掉到 5 m** → rung 4 的組態真的在做事。仍然不知道是三個差異中的哪一個，但移植才有依據。

不是乾淨的單變數實驗（三個差異一起動），我不假裝它是。它convict不了 mono，只能exonerate
mono —— 而 exonerate 剛好是能取消最多後續工作的那個結果。

### 9.2 這一版

`D:\w_audio_demo_v140\bin_local\lock-headphone-rung3-stereo\`
dongle `137388d0…` / headset `d29c3499…`，兩邊都要燒。

demo 那棵樹加了 `TEST_PIN_RUNG`（`app_cfg.h`、`dongle.c`、`headset.c`、`CMakeLists.txt`），
預設 0 ＝ 維持釘最底階的舊行為，所以沒設它的 build 跟 8 m 那顆等價。`apply_fallback_mode()`
的參數是 0 ＝ 自動、1..count ＝ 指定階，索引等於值減一，所以 `TEST_PIN_RUNG=4` 釘的是
index 3。

`bin_local/lock-headphone-bottom`（8 m 那顆）已經不在磁碟上了，要重出只需把
`TEST_PIN_RUNG` 留空。

### 9.3 還有一個沒關掉的縫

§7 的 core A/B 為了公平，兩邊都設 preset 0 —— 也就是**刻意排除了兩個 core 唯一不共有的東西**。
「兩個 core 在 ISI 2 下有沒有差」從來沒測過。`arm-lock24k-phy`（v2.4.0 釘第四階 + ISI 2）量到
5 m，而 demo 釘第四階 + preset 1（＝ ISI 2）量到 8 m，這兩顆其實已經是 ISI 2 下的頭對頭，
只是 app 也不同，所以還是兩個變數綁在一起。§9.1 的結果會決定要不要回頭拆這一縫。

---

### 9.4 量測結果：demo 釘 mode 3 —— 幾乎不斷

`lock-headphone-rung3-stereo`，同一條路線：**幾乎不斷。** 也就是沒有變差，8 m 級。

這比「exonerate mono」殺掉的多得多：

| | mode 4（8 m） | **mode 3（幾乎不斷）** | w240 rung 4（5 m） |
|---|---|---|---|
| 格式 | 48k ADPCM mono | 48k ADPCM **stereo** | 24k ADPCM stereo |
| bitrate | 192 kbit/s | **384 kbit/s** | 192 kbit/s |
| payload | 47 B | **60 B** | 48 B |
| 重傳嘗試 | 6.67 | **4.13** | 6.35 |

demo 用**兩倍位元率、更大的包、更少的重傳**，距離不變。所以 demo 不是靠「底階夠強韌」在贏 ——
**它的餘裕用不完**。一口氣消掉：mono、payload 大小、重傳次數、每包能量。整個音訊組態族群結案。

`sac_mode_conversion` / `sac_compression_stereo_mono_process` 的移植**不必付**，§9 的問題已回答。

---

## 10. 飢餓假說死了，但它拆出 §7 的 core A/B 是無效的

### 10.1 量測

`arm-lock24k-phy`，走到掉音距離，headset 端 `[HS]` 行：

```
rx/s = 11    lm = 0
```

正常是 `rx=598/s`、`lm=115`。**鏈路是真的斷了**，不是消費端餓死。

我在 §9 提的假說 —— 「`miss=2925/s` / `fill=16%` 代表管線長期飢餓，5 m 只是可聽門檻而不是無線極限」
—— **錯了，作廢**。如果是那樣，掉音時 `rx/s` 應該還在 600 附近而 `lm` 還健康；實際兩個數字一起崩。

`miss=2925/s` 和 `fill=16%` 仍然是真的、仍然是個獨立的缺陷，但它不是距離的限制者。

### 10.2 這一輪把配置面掃完了，兩層都掃完

radio / MAC 層，w240 對 demo mode 1，逐格：

| | w240 | demo mode 1 |
|---|---|---|
| timeslot | 21 × 250 µs，coord 0–19、node 20 | 同 |
| channel frequency | 164 / 174 / 184 / 194 | 同 |
| channel sequence | 0, 1, 2, 3 | 同 |
| chip rate | 20.48 MHz | 同 |
| concurrency mode | HIGH_PERFORMANCE | 同 |
| modulation | `SWC_MOD_IOOK`，每條連線 | 同 |
| FEC | `SWC_FEC_1_2_5_0`，每條連線 | 同 |
| outimped | 沒呼叫 → v2.4.0 預設 `OUTIMPED_2` | 明寫 `OUTIMPED_2` |
| SPI mode | 沒呼叫 → 預設 `SPI_FAST` | 明寫 `SPI_FAST` |
| sleep level | 沒呼叫 → 預設 `SLEEP_IDLE` | `SLEEP_IDLE` |
| ANTENNA_TYPE | 0 MONOPOLE | 0 MONOPOLE |

功率表也回頭驗過我自己：stage 03 抄的確實是 **MONOPOLE 分支**（main `{1,4}{1,4}{1,4}{2,2}`、
ACK `{5,0}×4`、fallback L1 `{3,5}`），沒抄成 VIVALDI。channel 功率的 plumbing
（`swc_channel_list_init` → `set_channels` / `set_fallback_channels`，逐 level 一次）形狀也與 demo 相同。

加上 §9.1 mode 3 殺掉的音訊格式那一族，**配置面已經走完**。

### 10.3 §7 的 core A/B 不能用來免除 core 的嫌疑

diff demo 對**原廠範例**（同一顆 v1.4.0 core，一個 8 m 一個 5 m），範例少呼叫的裡面有兩個是功能性的：

```
swc_connection_set_modulation(
swc_connection_set_fec_ratio(
```

`app/example/audio_unidirectional`（v2.4.0 側）也一樣沒有。**core A/B 的兩側都沒設 FEC 和調變，
兩邊都跑函式庫預設值。**

所以那個實驗不是「兩顆 core 的比較」，是「兩支都沒開編碼的 app 互相同意」。兩邊都 5 m 是意料中的事，
**它不構成 core 的無罪證明**。§7 據此寫下的結論要收回；§9.3 那道縫比我當時寫的寬得多。

（這也順帶解釋了原廠範例為什麼在一顆做得到 8 m 的 core 上只有 5 m —— 它自己把編碼關著。）

### 10.4 修正後的 core A/B

兩側各補兩行，重編重量：

```c
swc_connection_set_modulation(conn, SWC_MOD_IOOK, err);
swc_connection_set_fec_ratio(conn, SWC_FEC_1_2_5_0, err);
```

- **兩側都上到 8 m** → core 沒問題，w240 的病在別處，而配置面已排除，下一步要往 runtime 行為找
- **只有 v1.4.0 側上去** → core 有差，且差在 v2.4.0，這是整個調查第一個指向 core 的正面證據
- **兩側都還是 5 m** → FEC 不是範例的病因，範例這條探針本身要放棄

### 10.5 一個工具上的更正

`arm-lock24k-phy` 的 MANIFEST 寫「boot 時的 `[PHY]` 行兩個角色都會印」。**coordinator 不會。**
`print_diagnostics()` 在 coord 這側被包在 `#if STATS_VERBOSE` 的分支裡，而該 arm 是用預設
`STATS_VERBOSE=0` 編的；node 這側的呼叫點在 guard 外面，所以只有 headset 印得出來。

要讀的兩個數字（`rx/s`、`lm`）本來就只在 headset 的 `[HS]` 行上 —— dongle 的 `[DG]` 行是
`tx=/s idle=/s cca_fail=/s tx_drop=/s`，沒有 rx 也沒有 lm。量測時 CDC 要接 headset。

---

## 11. 修正後的 core A/B：兩側都變差 —— 因為我把 FEC 調弱了

### 11.1 量測

`core-ab-coded`，兩側都燒：**三米內就開始斷，五米也斷。** 改動前是兩側 5 m。

### 11.2 我把 §10.4 的方向搞反了

`swc_api.h` 白紙黑字寫著兩個預設值：

```
@note By default, SWC_MOD_IOOK    is used if this function is not called.
@note By default, SWC_FEC_1_5_0_0 is used if this function is not called.
```

- **modulation** —— 我強加的 `SWC_MOD_IOOK` 就是預設值本身，等於沒改。
- **FEC** —— 預設是 `SWC_FEC_1_5_0_0`（比率 **1.50**）。我強加的 `SWC_FEC_1_2_5_0` 是 **1.25**，
  **冗餘更少、編碼更弱**。範例原本享有 1.50，被我降到 1.25。

所以「範例沒設編碼所以吃虧」是錯的 —— 範例不設，拿到的是**比較強**的預設。§10.3 的推論作廢。

### 11.3 但這個錯誤產出了整個調查第一個硬體證實的旋鈕

FEC 1.50 → 1.25，在這塊板、這個房間、同一條路線：**5 m → 3 m 內。大約兩公尺。**

而 **w240 每一條連線都明寫 `SWC_FEC_1_2_5_0`**，從它從 SDK 範例衍生出來的那天起就是。樹裡沒有任何
地方記載這是個決定 —— 它比函式庫自己的預設弱一級，而且沒人選過。

**這不是 demo 與 w240 的差異**：demo 也跑 1.25，照樣 8 m。所以 1.25 本身不致命。能主張的比較窄，
但仍然有用 —— w240 餘裕不夠，而這是目前唯一已知能生出餘裕的方向。

### 11.4 core 的嫌疑這次是紮實地降低了

§7 那次兩側相同是「兩支都沒動的 app 互相同意」，不構成證據。這次不同：**變數真的被動了，兩顆 core
的反應幅度一致**。同一個改動、同一個退化量。這是第一次有對稱結果是來自真的變動過的實驗。

（並不等於完全排除 —— 這支範例跑 ISI 0、每包只有 1.33 次嘗試，本來就不是好探針。但它比 §7 強。）

### 11.5 新的旋鈕與兩個 arm

`MAIN_CHANNEL_AUDIO_FEC_RATIO` 加在 `swc_cfg.h`，預設維持 `SWC_FEC_1_2_5_0`，只作用在**音訊連線**
（coord 的 tx_audio 兩處、node 的 rx_audio 一處）；資料連線保持 1.25，維持單變數。

| arm | 比率 | sha256 (coord / node) |
|---|---|---|
| `arm-lock24k-phy-fec150` | 1.50，函式庫預設 | `680b1756…` / `960639c5…` |
| `arm-lock24k-phy-fec1875` | 1.875，範圍頂端，用來定上界 | `2e692604…` / `906c305d…` |

底座都是 `arm-lock24k-phy`（釘第四階 + ISI 2），對照組就是它的 5 m。**兩個角色都要燒** —— FEC 是
收發兩端一起編解的，配不上根本不會連，看起來會像配對失敗。

代價：冗餘變多，空中訊框變長，前導碼在 250 µs timeslot 裡剩的空間變少。那個預算跟著連線的
`max_payload_size` 走，不是跟著釘住那階實際送的量 —— 這兩個 arm 都繼承
`FALLBACK_PIN_SHRINK_PAYLOAD=0`，所以仍然預留 242 B 而第四階只送 48 B。撐爆的表現會是**可聽的破音**
而不是 init 報錯（跟 ISI level 3 同一個形狀）。真的破音，下一組就是同比率配
`FALLBACK_PIN_SHRINK_PAYLOAD=1`。

---

## 12. demo 跑的是 1.25，不是 1.50 —— 以及 fec150 起不來

### 12.1 查證：8 米那顆用的是弱編碼

問題是「v140 是不是跑 1.50，改成 1.25 會不會掉到 5 m」。**沒得做，它本來就是 1.25。**

逐層確認過：

- demo 的音訊連線確實走 `wireless_common_init_connection()`，該函式呼叫
  `swc_connection_set_fec_ratio(connection, network.fec_ratio, err)`
- `app_mode.c` 四個 mode 全部 `.fec_ratio = SWC_FEC_1_2_5_0`（1568 / 2173 / 2972 / 3576 行）
- v1.4.0 的 `swc_fec_ratio_t` 列舉順序與 v2.4.0 逐項相同，同名同義
- v1.4.0 的預設值註記也一樣：`Default SWC_FEC_1_5_0_0` / `Default SWC_MOD_IOOK`

**所以 8 米那顆跑的是比較弱的那一級。** 這不推翻 §11.3，但把它收窄：FEC 是真的旋鈕
（範例 1.50 → 1.25 掉了兩米），但**它不是 demo 拿到 8 m 的原因**。對 w240 仍然值得拿，
拿到的是餘裕，不是那三米。

順帶：demo 若把自己拉到 1.50 應該還能更遠。沒必要測，但那個方向是通的。

### 12.2 `arm-lock24k-phy-fec150` 起不來

manifest 裡預期過的失敗：1.50 的冗餘讓空中訊框變長，而那顆仍預留頂階的 **242 B**
（`FALLBACK_PIN_SHRINK_PAYLOAD=0`），前導碼在 250 µs timeslot 裡擠不下。預留量跟著連線的
`max_payload_size` 走，不是跟著釘住那階實際送的 48 B。

**症狀還沒回報**，兩種形狀要分開：init 就報錯（紅燈／CDC 有 err）是訊框裝不下，
連得上但破音是勉強擠下去了。

### 12.3 兩條繞路

| arm | FEC | 預留 | sha256 (coord / node) |
|---|---|---|---|
| `arm-lock24k-phy-fec150-shrink` | 1.50 | **206 B** | `c21c3dcd…` / `47096152…` |
| `arm-lock24k-phy-fec1375` | **1.375** | 242 B | `f0dae914…` / `62174e5b…` |

- **shrink** 把預留從 242 降到 206（`MAIN_CHANNEL_FBK_1_PAYLOAD_SIZE`），把 slot 還給前導碼。
  206 是階梯註冊的門檻允許的最小值 —— 再低會是 `SWC_ERR_PAYLOAD_TOO_BIG`（§7.4 踩過）。
- **fec1375** 只上一級而不是兩級，訊框比 1.50 短，預留維持 242 不動，對
  `arm-lock24k-phy` 是單變數。1.50 根本擠不進去時這條還在。

兩顆都要兩個角色一起燒。

---

## 13. -44：同一 timeslot 的連線欄位必須一致；以及這組 arm 到底能回答什麼

### 13.1 `SWC Error Code: -44`

`SWC_ERR_NON_MATCHING_SAME_TIMESLOT_CONN_FIELD`（`swc_error.h` 列舉第 44 項）。

不是訊框裝不下。是我為了「維持單變數」只改音訊連線的 FEC —— 而 audio 和 data 連線被交付**同一批
timeslot**（兩條都拿該角色的整個 timeslot 陣列），core 要求共用時槽的連線在訊框欄位上一致，FEC 是其中之一。

demo 從來不會踩到，因為它透過 `wireless_common_init_connection()` 把 `network.fec_ratio`
一次套到它建立的**每一條**連線。

所以「只改音訊」在這裡不存在。旋鈕改名 `MAIN_CHANNEL_AUDIO_FEC_RATIO` → **`CONN_FEC_RATIO`**，
作用於兩個角色的全部連線（coord 5 處、node 3 處）。四顆 arm 全部重編。

### 13.2 「為什麼 demo 用 1.25 就有 8 m，w240 卻要升？」

**這個問題我沒有答案，而且這組 arm 也答不了。**

demo 在 1.25 走到 8 m，用的是 w240 一直以來的同一級。所以**編碼不是 demo 的距離來源**。
在 w240 上調高比率不會找到 demo 的餘裕 —— 它是**從另一個預算（空中時間）買餘裕**，去補一個
成因仍然未知的赤字。

**就算 fec150 走到 8 m，那也是繞過去，不是診斷**，而且付的是 demo 根本不用付的訊框長度。
原本的問題原封不動還在。

### 13.3 但它能量出赤字有多大 —— 這是目前沒有任何量測給過的數字

把四個比率當一把尺：

| 結果 | 赤字 |
|---|---|
| 1.375 就夠 | 小，大約一級編碼增益 |
| 要 1.50 | 中等 |
| 要 1.875 | 大 |
| **1.875 也不夠** | 缺的餘裕比整個 FEC 範圍還大 —— 補償這條路整條作廢。**這反而是最有用的結果** |

最後那一列值得先講：它會一次排除「靠設定補回來」的**整個策略**，把問題明確推到 w240 與 demo
之間某個還沒被看見的結構差異上，而 §10 已經記錄配置面在音訊層和 radio/MAC 層都掃完了。

### 13.4 四顆（全部重編，兩個角色一起燒）

| arm | FEC | 預留 | coord / node |
|---|---|---|---|
| `arm-lock24k-phy-fec1375` | 1.375 | 242 B | `ba119ca0…` / `af67c84a…` |
| `arm-lock24k-phy-fec150` | 1.50 | 242 B | `74f75a6d…` / `21574b75…` |
| `arm-lock24k-phy-fec150-shrink` | 1.50 | 206 B | `f50feac6…` / `4679e68a…` |
| `arm-lock24k-phy-fec1875` | 1.875 | 242 B | `b916f5d0…` / `ac6b6833…` |

建議順序：**1375 → 150 → 1875**，遇到第一個不再進步的就停。`150-shrink` 只在 `150` 出現
可聽破音（而不是 init 報錯）時才需要 —— 破音才是訊框擠不進 250 µs 的形狀。

---

## 14. 回到題目：不是把 w240 撐大，是找出 demo 為什麼行

§11–§13 那組 FEC arm 是在**買餘裕**，不是在找原因。使用者指出這偏離了任務，正確。那組 bin 留著
（升 FEC 確實有效且成本已知），但它們不是這條線的主軸，也不會回答任何事。

### 14.1 到目前為止的比較全部是用「公尺」做的

每一次 w240 對 demo 的比較，最後的數字都是掉音距離。那說明了差距**多大**，沒說差距**在哪**。

兩支韌體其實都拿得到 radio 自己的單位 —— link margin。w240 一直在報：健康時 115、掉音那一刻 0，
`rx/s` 同時從 598 崩到 11（§10.1）。**demo 從來沒印過這個數字。** 所以兩者從未在同一距離、
同一單位下被比過。

### 14.2 儀器

`D:\w_audio_demo_v140\bin_local\lm-trace-headphone-bottom\`
dongle `3edc8787…` / headset `1b48e82c…`，兩顆都燒。

就是量到 8 m 的那個組態（`TEST_LOCK_HEADPHONE_BOTTOM=1`、`TEST_PIN_RUNG=0` ＝ 釘最底階
48 kHz ADPCM mono），加一行：

```
[LM] <ms> fb=<mode index> lm=<link margin> cca_fail=<count>
```

headset 主迴圈 `APP_STATE_PAIRED` 分支，每秒一次，來源 `swc_connection_get_fallback_info(audio_rx_conn)`。
不需要按統計鍵、不看 `enable_stats_flag`。`DEMO_LM_TRACE` 包著，預設 1。

（`TEST_PIN_RUNG=0` 要明寫 —— CMake cache 會留著 mode 3 那次的 4。）

### 14.3 這才是量測本體

**兩支韌體、相同距離、各讀 lm。** 建議 1 m / 3 m / 5 m，demo 再加 8 m，同一條路線同一姿勢。

| 讀到 | 方向 |
|---|---|
| **w240 在 1 m 就明顯較低** | 固定偏移。發射功率沒送出去、天線路徑、或接收增益。**是個常數，所以找得到** |
| 1 m 相同，w240 掉得比較快 | 不是偏移。是隨距離或隨時間放大的東西 —— 時序、擷取、重傳行為 —— 搜尋範圍移到 runtime，不再是任何一張表 |
| 一路到 5 m 都相同 | 那 w240 的掉音就不是 radio 失去餘裕，故障在 PHY 之上 —— 儘管 §10 已用 `rx/s` 排除了消費端 |

三種都是方向。**現在的位置一個方向都沒有。**

---

## 15. timeslot 300 µs

`TIMESLOT_US` 加進 `swc_cfg.h`，預設 **250**（＝原本的值，未設的 build 行為不變），套用到 21 格全部、兩個角色。

`bin/demo-align/arm-lock24k-phy-slot300/`
coord `5b69725b…` / node `6fdd4cce…`，**兩顆都要燒** —— schedule 是兩端數格子的依據，配不上根本不會連，
看起來會像配對問題而不是時序問題。

底座 `arm-lock24k-phy`（釘第四階 + ISI 2），對照就是它的 5 m / `rx/s 11` / `lm 0`。

### 15.1 不是對齊項

demo 也是 21 格 × 250 µs（§10.2 逐格驗過）。所以這不往 demo 靠，它是**診斷**：目前少數幾個
「不動任何 demo 也設的值」還能改變實體鏈路的旋鈕之一。

### 15.2 買到什麼

前導碼跟訊框共用同一格，而訊框大小跟著連線的 `max_payload_size` 走，不是跟著釘住那階實際送的量
—— 這顆預留 242 B、實送 48 B。那個預算就是 ISI level 3 在階梯頂端表現為**可聽破音**而不是 init
報錯的原因，也是 1.50 FEC 那顆訊框可能塞不下的原因。300 µs 是多 20 % 的空間。

### 15.3 代價，以及這顆為什麼不乾淨

週期從 21 × 250 = 5250 µs 變成 21 × 300 = 6300 µs。coordinator 的 20 格從每秒 3810 次發射機會
降到 3175 —— 那正是 `[DG]` 行的 `idle/s`，**可以讀回來驗，不用假設**。音訊封包率由 SAC 生產端決定
而不是 schedule，第四階 600 pkt/s 仍然綽綽有餘；縮的是每包重傳嘗試，約 6.35 → 5.29。

**所以一顆裡有兩個方向相反的東西**：前導碼空間變多、每包嘗試變少。**空結果不代表兩個都沒用，
也可能是互相抵消。** 有進步或有退步才可讀，打平不可讀。

量測時順便看 `[DG]` 的 `idle/s` 是不是約 3175 —— 那是新 schedule 真的生效的檢查。

---

## 16. 300 µs 的量測：封包沒掉，但還是斷音

### 16.1 schedule 確實生效

```
[DG] v240 ... fb=4 24kHz ADPCM  tx=0/s idle=3175/s cca_fail=0/s tx_drop=0/s
```

`idle=3175/s`，正是 21 × 300 µs 週期下 20 格的預測值（250 µs 時是 3810）。改動有進去。

### 16.2 HS 在斷音當下：封包一個都沒少

```
[HS] v240 169208 fb=4 24kHz ADPCM  rx=599/s rej=1727/s miss=2446/s fill=19% lm=0
[HS] v240 172208 fb=4 24kHz ADPCM  rx=600/s rej=272/s  miss=2414/s fill=19% lm=0
```

**`rx=599/s` 就是協調器產生的全速 600 pkt/s。斷音當下一個封包都沒掉。**

對比 §10.1 在 250 µs 量到的：斷音時 `rx/s = 11`。**這是真的變化，而且方向是好的** ——
但這一份 log 沒有距離，所以還不知道它是「同距離下鏈路變好」還是「在更近的地方就斷了」。

### 16.3 `miss` 和 `fill` 一直都是正常的

node 的程式碼註解本身就寫了：`rx + miss` 是排給這條連線的接收時槽數。
599 + 2446 = 3045 ≈ 3175，對得上。而第四階協調器每秒閒置約 2575 格 —— **`miss` 絕大部分是協調器
的空槽，不是餓死**。

所以 §9 的飢餓假說有兩個死因，不只 §10.1 那一個：那個數字**從來就不異常**。之前把
`miss=2925/s fill=16%` 當成病徵是誤讀。

### 16.4 `rej` 是重傳，不是損壞

228 → 1947 /s 之間大幅擺盪，遠大於 600 的到達率。那是同一個封包的重複接收被丟棄，
高 `rej` ＝ 鏈路在硬撐。

### 16.5 `[DG] tx=0/s` 是正常的

那份 log 是在 HS 已經關機時錄的 —— 沒有對端就沒有東西要送，`idle` 吃掉全部時槽，
`cca_fail` 和 `tx_drop` 自然都是 0。不是矛盾，也不是儀器壞掉。

（`device_pairing_state` 仍是 `DEVICE_PAIRED`，那是儲存的配對關係，跟對端有沒有在線無關，
所以統計照印。）

### 16.6 找到正確的儀器了：`swc_statistics_t` 有真正的 dB

一直在用的 `fallback_info.link_margin` 是 0–255 的粗略位元組（健康 115、斷音 0）。
`swc_statistics_t` 裡有的是完全不同等級的東西：

```c
uint32_t rssi_avg;                        /* 十分之一 dB */
uint32_t rnsi_avg;                        /* 十分之一 dB */
uint32_t link_margin_avg;                 /* 十分之一 dB */
uint32_t rssi_block_avg_tenth_db;
uint32_t rnsi_block_avg_tenth_db;
uint32_t link_margin_block_avg_tenth_db;
```

**這才是 §14 要的量測**，而且它做得到 lm 做不到的事 —— **把「訊號比較弱」和「雜訊比較大」分開**：

| 相同距離下 w240 對 demo | 意義 |
|---|---|
| **rssi 較低**、rnsi 相同 | 到達的能量比較少 —— 發射功率沒送出去、天線路徑、或接收增益 |
| rssi 相同、**rnsi 較高** | 雜訊或干擾比較大，或接收機本身比較吵 |
| 兩者都相同 | 鏈路預算一樣，差異不在 PHY |

而且是**十分之一 dB 的絕對值**，不是 0–255 的代理值，也不用兩台主機互相對時。
兩支韌體都拿得到。下一版兩邊都印這三個數。

---

## 17. slot300 是空結果；改用 dB 量

### 17.1 結果

**還是五到六米就斷，跟 250 µs 一樣。**

`arm-lock24k-phy-slot300` 的 manifest 事先寫過這顆不乾淨：前導碼空間多 20 %、每包重傳嘗試從
6.35 掉到 5.29，兩件事方向相反。**打平是不可讀的** —— 可能兩個都沒用，也可能互相抵消。所以這顆
既不能把 timeslot 排除，也不能證明它有用。它進「已測為 5 m」的清單，不進任何結論。

`TIMESLOT_US` 保留在樹裡，預設 250。

### 17.2 §16.2 的解讀要收窄

當時看到斷音當下 `rx=599/s`（250 µs 那次是 11）而寫「方向是好的」。距離既然沒動，那個對比就
不是同一件事的兩次量測 —— 兩份 log 的擷取時機不同（一份在鏈路已經崩掉之後，一份在剛開始斷的
瞬間），不足以支持任何結論。**收回。**

### 17.3 儀器換成 dB，兩支韌體都有

`swc_statistics_t` 的 `rssi_avg` / `rnsi_avg` / `link_margin_avg` 都是**十分之一 dB**，
v1.4.0 與 v2.4.0 欄位同名、註解同單位。三個數都加進 log 了：

```
[HS] ... lm=115 rssi=<x.x> rnsi=<x.x> lma=<x.x>      w240 node
[DG] ... tx_drop=0/s rssi=<x.x> rnsi=<x.x> lma=<x.x> w240 coord（TX 連線，讀的是 ACK 回程）
[LM] ... cca_fail=0 rssi=<x.x> rnsi=<x.x> lma=<x.x>  demo headset
```

| 檔 | 內容 | coord / node |
|---|---|---|
| `bin/demo-align/arm-lock24k-phy-db/` | w240，250 µs，釘第四階 + ISI 2 | `6da6b434…` / `a72da3b0…` |
| `D:\w_audio_demo_v140\bin_local\db-trace-headphone-bottom\` | demo，8 m 組態 | `3edc8787…` / `d9b89943…` |

### 17.4 量法

**同一距離、兩支韌體各讀一次。** 1 m 起，然後 3 m、5 m。要比的是 **node/headset 那一行**
—— 那是音訊實際走的方向。

| 相同距離下 w240 對 demo | 意義 |
|---|---|
| **rssi 較低**、rnsi 相同 | 到達的能量比較少 → 發射功率、天線路徑、或接收增益 |
| rssi 相同、**rnsi 較高** | 雜訊或干擾比較大，或接收機比較吵 |
| **兩者都相同** | 鏈路預算一樣，差異不在 PHY —— 那 §10 說「配置面走完」就必須重讀，因為它假設了差異在 PHY |

第三種是目前最沒被準備的結果，也最該先排除。

---

## 18. 第一次有 dB：w240 斷掉時，平均餘裕還剩十幾 dB

### 18.1 量到的（w240，`[DG]`＝ACK 回程，slot300 版）

| 距離 | rssi | rnsi | lma |
|---|---|---|---|
| 30 cm | 49.6 | 13.5 | **36.1** |
| 4 m | 34.0 | 13.5 | **20.5** |

`lma = rssi − rnsi`，三個數自洽。

### 18.2 rnsi 是平的

13.5 在兩個距離上完全不動。**雜訊底噪是常數**，所有變化都在訊號側。
這一格的意義是：之後如果 demo 的 rnsi 不是 13.5，那就是**接收機的性質差異**，不是環境。

### 18.3 斜率比自由空間還平 —— 30 cm 那點可能是壓縮的

30 cm → 4 m，距離 13.3 倍，訊號只掉 **15.6 dB**。自由空間應該掉 22.5 dB。
等效路徑指數 **n = 1.39**，比自由空間還低。

兩種解釋：走廊型的波導環境，或者**近端讀數被接收機 AGC 壓縮**了。後者較可能，
而且有實務後果 —— **近端讀數不能拿來當基準點，比較要在 4 m 做。**

### 18.4 這是本節的重點：它斷掉的時候，餘裕還很多

從 4 m 的 20.5 dB 往外推：

| 假設斜率 | 5.5 m（它斷的地方） | 8 m（demo 到得了的地方） |
|---|---|---|
| 實測 n=1.39 | lma **18.6** | lma 16.3 |
| 自由空間 n=2 | lma **17.7** | lma 14.5 |
| 室內 n=3 | lma **16.4** | lma 11.5 |

**w240 是在還有 16–19 dB 平均餘裕的情況下斷掉的。而且就算走到 8 m，平均餘裕仍有 11–16 dB。**

所以 —— 在 DG 這個方向、在這兩點所能支持的範圍內 —— **殺死鏈路的不是平均訊號強度。**
一個平均餘裕十幾 dB 的鏈路不該斷。剩下的形狀是**衰落、突發、或時序**，不是預算。

保留：不知道解調器實際需要多少餘裕。如果門檻真的在 16–18 dB，那它就還是預算問題 ——
但那會是異常高的門檻。這一格要靠 demo 的數字來釘。

### 18.5 這對「鏈路預算」假設不利，也給出可證偽的預測

如果 8 m 是靠多 5–8 dB 換來的，demo 在 4 m 應該讀到 lma ≈ 26–28。

- **demo 明顯更高** → 是預算差距，`rssi` 對 `rnsi` 直接說是哪一邊
- **demo 也是 ~20** → 兩支的預算一樣，8 m 不是餘裕換來的。那 §10 之後整條 PHY 路線的前提要重讀，
  問題移到「同樣的餘裕下，兩支韌體對衰落與重傳的處理不同」

### 18.6 還缺的兩個數

1. **w240 的 `[HS]` 行**，同樣 30 cm 和 4 m。`[DG]` 讀的是 node→coord 的 ACK 回程，
   而 ACK 功率是**整條梯子共用的單一值**，不隨階層變。音訊走的是 coord→node，
   **如果病在音訊方向，DG 這一行永遠看不到。**
2. **demo 在同樣兩個距離的 `[LM]` 行**。

---

## 19. 三個距離、遠場斜率，以及一個必須修的量測缺陷

### 19.1 量到的（w240 `[DG]`，300 µs 版）

| 距離 | rssi | rnsi | lma |
|---|---|---|---|
| 30 cm | 49.6 | 13.5 | 36.1 |
| 4 m（剛開機） | 34.0 | 13.5 | 20.5 |
| 6 m 無遮擋 | 29.5 | 13.5 | 16.0 |

### 19.2 遠場斜率 n = 2.56，而 30 cm 那點確實是壓縮的

4 m → 6 m：訊號掉 4.5 dB，距離 1.5 倍 → **n = 2.56**，正常的室內值。
用 0.3 m → 4 m 算出來的 1.39 因此是假的 —— **近端讀數被 AGC 壓縮，不能當基準。**

外推：8 m → lma **12.8**；10 m → 10.3。

### 19.3 6 m 無遮擋是活的

`tx≈950–1020/s`、`cca_fail=0`、`tx_drop=0`，穩定十七秒。**所以「5–6 m 斷」不是無遮擋的直視極限**
—— 之前那個數字含了身體遮擋或姿勢。這一格改變了要問的問題：不是「為什麼 6 m 就不行」，
而是「為什麼一擋就垮」。

### 19.4 我選錯欄位了，已修

`rssi_avg` 的註解是「Average of **ALL** RSSI values」—— **從開機起的累積平均**，不是窗口平均。

證據就在 6 m 那份 log 裡：**靜止不動十七秒，rssi 從 29.8 一路飄到 28.5。** 那是累積平均還在
往下收斂，不是訊號在變。也就是說走出去之後的讀數會被近端樣本污染，真值比顯示的**更低**。

三份 log 的歷史也不一致：4 m 那份時間戳從 3460 ms 開始（剛開機，最乾淨），
30 cm 和 6 m 兩份都是 97–115 s（帶著先前位置的歷史）。

`swc_statistics_t` 同時有 `rssi_block_avg_tenth_db` / `rnsi_block_avg_tenth_db` /
`link_margin_block_avg_tenth_db`，是**分塊平均**。三支韌體全部改用這組，重編。

| 檔 | coord / node |
|---|---|
| `bin/demo-align/arm-lock24k-phy-db/`（250 µs） | `2adc3af4…` / `e661adb5…` |
| `bin/demo-align/arm-lock24k-phy-slot300-db/`（300 µs） | `e27be923…` / `ef3ea3f9…` |
| `D:\w_audio_demo_v140\bin_local\db-trace-headphone-bottom\` | `3edc8787…` / `7226846b…` |

§18 的數字先當作**趨勢正確、絕對值偏高**看待。斜率是兩個遠場點相減得到的，
兩點被同方向污染，所以 n=2.56 比單點數值可信。

### 19.5 §18.4 的結論站得更穩

6 m 實測 lma 16.0（真值更低），8 m 外推 12.8。**在無遮擋、平均餘裕十幾 dB 的情況下鏈路是活的，
而一遮擋就斷。** 這正是「殺死它的不是平均訊號強度」的直接證據 —— 是**衰落的深度與持續時間**，
不是預算。

---

## 20. 6 m 遮擋：損耗只有 3.5 dB，但協調器整個安靜下來

### 20.1 量到的（w240 `[DG]`，300 µs，與 §19 的 6 m 同一次開機）

| | tx | idle | lma |
|---|---|---|---|
| 無遮擋 | ~1000/s | ~2050/s | 16.0 |
| **遮擋瞬間（一秒）** | **3233/s** | **303/s** | 12.5 |
| **遮擋持續（14 秒）** | **77–404/s** | **3400–3730/s** | 12.5 |
| 解除 | 2257 → 2116 | 1086 → 1090 | 12.4 |
| 回穩 | ~1000/s | ~2000/s | 12.2 |

`cca_fail=0`、`tx_drop=0` 全程。

### 20.2 `idle` 的定義讓這件事變得明確

`swc_api.h`：`no_packet_tranmission_count` —— **"Increments when there is nothing to send at
the start of a TX timeslot."**

所以遮擋期間，協調器在**絕大多數時槽裡沒有東西可送**。不是被 CCA 擋（`cca_fail=0`），
不是佇列滿了丟掉（`tx_drop=0`）。**它連試都沒在試。**

### 20.3 遮擋只值 3.5 dB

lma 16.0 → 12.5。**3.5 dB。** 那是很小的損耗，而 §19 的外推說 8 m 無遮擋還有 12.8 dB ——
也就是說**遮擋後的 6 m 大約等於無遮擋的 8 m，而 demo 在無遮擋 8 m 是好的。**

一條還有 12.5 dB 平均餘裕的鏈路不該垮。

### 20.4 形狀是斷線重連，不是漸進劣化

遮擋瞬間**全速重傳**（3233/s，吃掉幾乎全部時槽）→ **整段安靜** → 解除後**灌出積壓**
（2257、2116）→ 回穩。中間沒有任何「降階、變差、再變差」的過程，而且梯子被釘住也無處可降。

### 20.5 `tx` 是加總的，分不出兩種故障 —— 已拆開

`tx = packet_sent_and_acked_count + packet_sent_and_not_acked_count`，兩者相加就看不出
「試了但沒人回」和「根本沒試」的差別，而那正是這裡要問的。加了三個欄位：

```
txok=<acked>/s  txna=<not acked>/s  to=<packet_dropped_count>/s
```

| 讀到 | 意義 |
|---|---|
| **txna 高、txok 低** | 有在發、沒人回。無線層在努力而失敗，idle 是佇列排空得比補充快所剩下的 |
| **兩個都趨近 0** | 根本沒在發。故障在無線層**之上** —— 連線斷了，或管線停了 —— 3.5 dB 不是終結鏈路的原因 |

`to` 是 `packet_dropped_count`（核心自己的逾時丟棄），跟已經在印的 `tx_drop`
（fallback info 的 `tx_pkt_dropped`）是不同的計數器。

| 檔 | coord / node |
|---|---|
| `bin/demo-align/arm-lock24k-phy-db/`（250 µs） | `e5062997…` / `e661adb5…` |
| `bin/demo-align/arm-lock24k-phy-slot300-db/`（300 µs） | `87eddaa1…` / `ef3ea3f9…` |

### 20.6 現在最該做的一次量測

**6 m 遮擋，兩支韌體各做一次。** 這是實際會斷的條件，而且 §19 已經確立無遮擋的 6 m 兩邊
都不是問題。demo 在同樣 3.5 dB 的遮擋下如果 tx 穩住，那就把差異釘在「同樣的餘裕下對衰落的
處理」，而不是任何一張設定表。

---

## 21. 拆開之後：無線層在拚命發而收不到 ACK，而且我前兩節的數字是錯的

### 21.1 量到的（w240 `[DG]`，300 µs，**block average**）

| 6 m | txok | txna | rssi | rnsi | **lma** |
|---|---|---|---|---|---|
| 無遮擋 | **600/s（分毫不差）** | 242–479/s | 20.0 | 11.6 | **8.4** |
| 遮擋 | 14–124/s | **815–2701/s** | 11.4 | 11.5 | **0.0** |

`to=0`、`cca_fail=0`、`tx_drop=0` 全程。

### 21.2 §20.2 作廢：它有在發，而且發得很兇

`txna` 衝到每秒 2701 次未被確認的發射，`txok` 掉到每秒 14–124。**是「試了但沒人回」，
不是「根本沒試」。** §20 猜的兩種讀法裡是第一種。

`idle` 高不是因為沒東西可送，是因為**佇列被重傳排空得比補充快**。

### 21.3 §18.4、§19、§20.3 的數字全部作廢 —— 累積平均灌水 7.6 dB

同樣 6 m 無遮擋：**累積平均說 lma 16.0，分塊平均說 8.4。灌水 7.6 dB。**
我在 §19.4 已經指出 `rssi_avg` 是「Average of **ALL** values」會被近端樣本污染，
但當時仍用那些數字做了推論。那些推論全部收回：

- §18.4「斷掉時還有 16–19 dB 平均餘裕」→ **錯**
- §20.3「遮擋只值 3.5 dB」→ **錯，是 8.6 dB**
- §19.2 的 n=2.56 是兩個被污染的點相減，同方向誤差會部分抵消，但不再可信 ——
  要用分塊平均重量

### 21.4 修正後的圖像是乾淨的物理，而且鏈路預算假設回來了

| | |
|---|---|
| 6 m 無遮擋 | 餘裕 **8.4 dB**，`txok=600/s` 分毫不差，每包 1.4–1.7 次嘗試 |
| 身體遮擋 | **−8.6 dB → 餘裕 0.0**，訊號等於雜訊 |
| 8 m 外推 | 餘裕約 **5.2 dB** |

**w240 在 6 m 只有 8.4 dB，一擋就歸零。** 這不是什麼詭異的機制 —— 就是餘裕不夠。
§18 到 §20 之所以看起來「斷得莫名其妙」，純粹是因為我用了灌水 7.6 dB 的數字。

順帶：無遮擋時每包就已經要 1.4–1.7 次嘗試，`txna` 佔三到四成。那是一條**已經在硬撐**的鏈路。

### 21.5 所以問題回到最初，但這次有數字

**demo 在 6 m 無遮擋讀到多少？** 這是整條線現在唯一需要的數字。

| demo 的 lma | 意義 |
|---|---|
| **明顯高於 8.4**（例如 14–16） | 就是鏈路預算差距，差額直接可讀。`rssi` 高 → 能量差；`rnsi` 低 → 接收機差 |
| **也是 ~8.4** | 兩支預算相同，8 m 另有來源 |

w240 的 rnsi 是 11.5–11.6，非常穩。demo 若不是這個數，差異就在接收端。

---

## 22. demo 的讀數比 w240 差，而它走得比較遠

### 22.1 量到的（demo `[LM]`，headset，距離未記錄）

| | 範圍 | 典型 |
|---|---|---|
| rssi | 13.9 – 17.2 | ~14.8 |
| rnsi | **15.0，32 筆完全不動** | 15.0 |
| lma | 0.0 – 2.2 | **多數為 0.0** |
| lm（0–255 位元組） | 0 – 40 | ~10 |

對照 w240 在 6 m 無遮擋：rssi 20.0、rnsi 11.6、**lma 8.4**、lm 115。

### 22.2 走得遠的那一支，每一個餘裕指標都比較差

demo 的 rssi 較低、rnsi 較高、lma 幾乎是 0、lm 位元組只有 w240 的十分之一 ——
**而它是能走 8 m 的那一支。**

`lma ≈ 0` 顯然不代表故障，因為 demo 在這個讀數下音訊是好的。
所以 §21.4 說「w240 只有 8.4 dB、一擋歸零，就是餘裕不夠」**不成立**。收回。

### 22.3 我連續兩次犯同一類錯誤：拿不可比的東西相減

- §18–§20：拿**累積平均**當瞬時值用（灌水 7.6 dB）
- §21–§22：拿 **w240 的 DG（ACK 回程）** 去比 **demo 的 HS（音訊方向）**，
  而且是**跨 SDK 版本**比絕對值

第二點尤其危險：`rssi_avg` / `rnsi_avg` 在 v1.4.0 和 v2.4.0 是同名欄位，但原始值到 dB 的換算
在兩個核心之間**沒有任何保證相同**。demo 的 rnsi 是 15.0 一動也不動、w240 是 11.5–11.6 也幾乎不動，
兩邊都像是配置值或底線而不是活量測 —— 這正是跨版本絕對值比較不可靠的徵候。

### 22.4 方法修正：只比同一支韌體內部的「差值」

絕對值跨韌體不可比，**變化量可比**。每支韌體各自量兩個條件，比的是各自的落差：

| 每支韌體各量 | |
|---|---|
| 6 m 無遮擋 | 基準 |
| 6 m 身體遮擋 | 遮擋損耗 = 兩者相減 |

w240 已知（DG）：20.0 → 11.4，**遮擋 −8.6 dB，且 txna 衝到 2701/s、txok 崩到 14/s**。
需要的是 demo 在同樣兩個條件下的落差，以及**同樣是 HS 方向**。

### 22.5 還缺的

1. **這份 demo log 的距離**沒有記錄。沒有距離，這組數字什麼都不能比。
2. **w240 的 `[HS]` 行**。到目前為止 w240 全部讀數都是 `[DG]`＝ACK 回程，
   而音訊走的是 coord→node。node 的 `[HS]` 已經有同樣三個欄位，還沒被讀過。
3. **兩支各自的遮擋落差**，而不是絕對值。

---

## 23. 350 µs arm

`bin/demo-align/arm-lock24k-phy-slot350-db/`
coord `49d550c0…` / node `d460ddbb…`，**兩顆都要燒**。

底座是 `arm-lock24k-phy-slot300-db`，帶同一套儀器（分塊平均 rssi/rnsi/lma、txok/txna/to 拆開），
所以跟 300 µs 那顆可以直接對比。

| slot | 週期 | 協調器每秒發射機會 | 600 pkt/s 下每包嘗試 |
|---|---|---|---|
| 250 µs | 5250 µs | 3810 | 6.35 |
| 300 µs | 6300 µs | 3175 | 5.29 |
| **350 µs** | 7350 µs | **2721** | **4.53** |

### 23.1 用你自己量到的數字說為什麼機會不大

§21 的 6 m 遮擋 log 裡，協調器**幾乎吃光所有時槽**：`tx=3130`、`idle=38`，
`txna` 衝到每秒 2701 次未確認發射而 `txok` 掉到 14。**重傳引擎在 3175 格下就已經飽和了。**
350 µs 再抽掉 14 % 的格子，抽的正是失效那個條件所需要的容量。

對面是：350 µs 比 250 µs 多 40 % 的槽內空間給前導碼，而那個預算跟著 `max_payload_size` 走
—— 這顆仍預留 242 B 而釘住的第四階只送 48 B。

### 23.2 但它比 300 µs 那顆有價值，因為它更可能動

300 µs 打平，而打平是不可讀的（§17.1）。350 µs 把兩個相反效應拉得更開。
**如果它變差，那本身就是結果** —— 會說重傳容量比前導碼空間重要，
也會說 250 µs 這個預設是站在權衡的正確一側，而不只是繼承來的。

### 23.3 量法

先確認 `tx + idle ≈ 2721/s`，那是 schedule 生效的檢查。

然後量 6 m 的**兩點一組**（這現在才是重點）：

| | 讀什麼 |
|---|---|
| 6 m 無遮擋 | 基準 rssi/rnsi/lma，`txok` 應該正好 600/s |
| 6 m 身體遮擋 | 相對基準的**落差**，以及 `txok`／`txna` 的走向 |

同一組也在 300 µs 那顆量一次。**跨韌體的絕對 dB 不可比（§22），但同一支韌體的兩個 build 之間可比。**

---

## 24. 崖邊在 lma ≈ 2–3 dB，而 demo 就活在崖下

### 24.1 350 µs、走出去再走回來（w240 `[DG]`）

`tx + idle ≈ 2520/s`（預測 2721，取樣誤差內），schedule 生效。

| lma | txok | txna | 每包嘗試 | 狀態 |
|---|---|---|---|---|
| 35.6 | **600** | 329 | 1.55 | OK |
| 29.1 | **599** | 338 | 1.56 | OK |
| 13.3 | **601** | 313 | 1.52 | OK |
| 5.8 | **600** | 312 | 1.52 | OK |
| **3.2** | **600** | 336 | 1.56 | **OK** |
| **2.8** | **599** | 672 | 2.12 | **OK** |
| **2.0** | **316** | 1281 | 5.05 | **崩** |
| 2.0 | 23 | 356 | — | 崩 |
| 2.0 | 0 | 111 | — | 崩 |
| 0.9 | 32 | 624 | — | 崩 |

**`txok` 一路維持在正好 600/s 直到 lma 2.8，然後在 2.0 崩掉。**
崖邊很利，落在 **lma 2.8 與 2.0 之間**。從 35.6 到 3.2 這 32 dB 的範圍裡，
封包一個都沒少 —— 餘裕大小在崖上完全無關。

### 24.2 §22 那組 demo 讀數落在哪裡

demo 的 `[LM]`：**lma 0.0 – 2.2，多數 0.0。**

**demo 的工作點就在 w240 崖下。** 若兩支的 dB 尺度可比，那差異就一句話：
**demo 能在比 w240 低 2–3 dB 的餘裕下正常收音。** 那是接收端解調靈敏度的差異，
不是發射功率的差異 —— 也解釋了為什麼 §8 那十七顆改功率、改 ISI、改 FEC、改 timeslot 的 arm 全部打平：
**它們都在移動餘裕，而 w240 缺的是崖邊的位置。**

保留：§22 記過跨 SDK 版本的絕對 dB 不保證可比。但這個巧合太準，值得當主要假設追。

### 24.3 新的異常：點對點也有 35 % 的封包要重傳

看崖上任何一列：`txok=600`、`txna≈330`。**600 個封包用掉 930 次發射。**

lma **35.6** —— 幾乎貼著的距離、32 dB 以上的餘裕 —— 仍然有三分之一的發射沒有被確認。
那不該發生。`cca_fail=0`、`to=0`，所以不是被擋也不是核心逾時。

而且這個 ~330/s 的底線**跟餘裕無關**：lma 35.6 是 329，lma 3.2 是 336。
一條與訊號強度無關的固定失敗率。

**ACK 是 node→coord 方向**，而它的功率是整條梯子共用的**單一值**，不隨階層變 ——
`swc_cfg_node.h` 裡的 `TX_ACK_PULSE_WIDTH` / `TX_ACK_PULSE_GAIN`。
分支在 stage 03 把 `TX_PULSE_WIDTH_MAX` 從 1 改成 0，**ACK 寬度因此從 7 降到 5**（§附錄，主線對比）。

arms ledger 記過「ACK 拉到天花板」量測 NG —— 但那是量**距離**，當時 `txna` 這個計數器還不存在。
**距離沒動不等於 txna 沒動。**

### 24.4 接下來兩件事

1. **350 µs 的掉音距離有沒有變？** log 只有走出走回，沒有記錄距離。
   §23 說了：變差本身也是結果。
2. **`ACK_TX_POWER_MAX=1` 跑一次，只看 `txna` 那條底線會不會掉。**
   這是診斷不是補償 —— 問的是「那 330/s 是不是 ACK 太弱造成的」。
   如果底線掉了而崖邊沒動，那 §24.2 的假設更強；如果崖邊跟著動，那就是另一回事。

---

## 25. 使用者澄清：那是一個定點的深衰落，不是距離極限

### 25.1 實際的失效條件

掉音距離**一直固定在 6 m 的同一個點**，而那個點除了人體遮擋，中間還有**書架**。
**換個位置、只有人體遮擋，6 m 完全沒問題。** 而 demo 在同樣的「人體＋書架」雙重遮擋下不斷。

所以這從頭到尾就不是距離問題，是**一個定點的深衰落**，而兩支韌體在那個點的行為不同。

前面所有以「幾米」為單位的比較，包括 §8 那張 5 m 清單，量的其實都是「走到那個點」。

### 25.2 和 §24 的崖邊完全吻合

| | |
|---|---|
| w240 崖邊 | `txok` 從正好 600/s 崩掉，發生在 **lma 2.8 → 2.0 之間** |
| demo 工作點 | **lma 0.0 – 2.2** |

書架那一點把餘裕壓到**兩者之間**：低於 w240 的崖邊，仍高於 demo 的。

**所以差異是低餘裕下的解調能力，不是鏈路預算。** 這正是為什麼 §8 的十七顆 arm 全部打平 ——
功率、ISI、FEC、timeslot、payload 都在**移動餘裕**，而 w240 缺的是**崖邊的位置**。
在 lma 35 到 3.2 之間封包一個都沒少，多給餘裕沒有任何用處。

### 25.3 §13.2 的說法要修正

我說 FEC 是「從空中時間買餘裕」。**錯了。** 編碼增益降低解調器需要的 Eb/N0 ——
**它移動的是崖邊，不是餘裕。** 那正是現在要找的軸。
（demo 用 1.25 就有較低的崖邊，所以 FEC 不是 demo 的成因；但提高 w240 的 FEC 仍會降低 w240 的崖邊。）

### 25.4 兩顆崖邊 arm

底座都是 `arm-lock24k-phy`（250 µs ＝ demo 的 schedule、釘第四階、ISI 2），帶完整儀器。

| arm | 改了什麼 | coord / node |
|---|---|---|
| `arm-lock24k-phy-calib` | `RADIO_USE_SAVED_CALIB` **false → true** | `5d0a8e35…` / `b517d40d…` |
| `arm-lock24k-phy-fec150-db` | `CONN_FEC_RATIO` 1.25 → **1.50** | `76de57ee…` / `392ecff5…` |

**calib 是重點。** w240 一直傳 `false`（從 SDK 範例繼承），**demo 在同一塊 EVK 上傳 `true`**。
校正正是解調器賴以工作的東西 —— 它是崖邊參數。arms ledger 記過它 NG，
但那是量**掉音距離**、在 ISI 1、還沒釘階、而且當時沒有任何計數器看得到崖邊在哪。

### 25.5 量法變了，而且變得便宜很多

不用再走距離。**站到書架那個定點**，讀 `txok` 崩掉時的 `lma`：

| 基準（§24） | `txok` 在 lma **2.8 仍是 600**，**2.0 崩** |
|---|---|
| arm 讓崖邊往下 | lma 2.0 甚至 1.5 還維持 600 → 找對軸了 |
| 崖邊不動 | 那個參數不是崖邊，換下一個 |

這是 w240 對 w240 的比較，不受 §22 跨 SDK 版本 dB 尺度不可比的影響。

---

## 26. 崖邊不是 lma 的函數 —— 殺手是路徑結構，不是訊噪比

### 26.1 量到的（DG 移位繞開書架）

| lma | txok | txna | cca_fail |
|---|---|---|---|
| 3.1 | **600** | 386 | 0 |
| **0.9** | **600** | 546 | 0 |
| 1.0 | **599** | 274 | 0 |
| **0.0** | **600** | 430 | 0 |
| **0.6** | **600** | 785 | 3 |
| **0.7** | **600** | 596 | 8 |
| **0.0** | **600** | 832 | 3 |
| 1.4 | **599** | 1284 | 1 |
| **0.2** | **600** | 512 | 0 |

**每一行都是 `txok = 600/s`，包括 lma 0.0。**

### 26.2 §24.1 的「崖邊在 lma 2–3」作廢

§24 是**穿過書架**量的：lma **2.0** 時 `txok` 就崩到 316。
這一份是**繞開書架**量的：lma **0.0** 時 `txok` 仍是 600。

**同樣的平均餘裕，兩種結果。** 所以崖邊不是 lma 的函數，
`txok` 崩不崩跟平均訊噪比沒有直接關係。

### 26.3 那殺手是什麼

書架路徑和空曠路徑在**平均**上一樣差，差別在**結構**：書架製造的是多重反射與延遲擴散。
`lma` 是個區塊平均，**它看不到延遲擴散**。

這一格一口氣解釋了整份 ledger：

| 一直沒解的事 | 現在的解釋 |
|---|---|
| §8 那十七顆 arm 全部打平 | 功率、ISI 值、FEC、timeslot、payload **都在移動餘裕**，而失效跟餘裕無關 |
| demo 的 lma 更差卻能 work（§22） | 餘裕本來就不是決定因素，比它沒有意義 |
| 失效永遠是同一個定點（§25） | 那是特定的多重路徑幾何，不是特定的距離或衰減量 |
| §21「8.4 dB 不夠」、§24「崖邊 2–3 dB」 | 兩個都是把平均值當成因，**兩個都作廢** |

### 26.4 這把嫌疑推回解調器

能改變「相同平均訊噪比下對延遲擴散的耐受度」的東西很少，而設定面已經逐格比對過（§10.2、§19）：
ISI 等級（兩邊都是 2）、chip rate（都是 20.48 MHz）、調變、FEC、功率表、schedule、通道 —— 全部相同。
`chip_repet` 查過了，**demo 也沒設**，不是它。

剩下的就是**解調器本身**，也就是 v1.4.0 對 v2.4.0 的無線核心。
§10.3 已經記過 §7 的 core A/B 從來沒有真正排除過核心。

### 26.5 正確的 core A/B：在書架那個點做

`core-ab-coded` 那兩顆（同一支原廠範例、兩個 SDK 版本）之前是用**掉音距離**比的，兩邊都在 3 m 內斷 ——
但 §25 已經確立距離不是有鑑別力的條件。**同一組 bin，改在書架那個定點量**，
看 v1.4.0 那側會不會在 v2.4.0 那側崩掉的地方活下來。

同一支 app、同一組設定、唯一的變數是核心。這是目前唯一還沒被正確執行過的關鍵實驗。

### 26.6 待確認

這份 log 的 `tx + idle ≈ 2900/s`，對不上 250 µs 的 3810、300 µs 的 3175、350 µs 的 2721。
**需要知道這是哪一顆 bin** —— §24 那份是 350 µs，兩份必須同一顆才構成 26.2 的對照。

---

## 27. 實驗重新設計：在雙遮擋點做變數隔離

### 27.0 為什麼要重設計

§26 之後，「掉音距離」這個量測本身已經作廢：失效是一個定點的多重路徑幾何，
不是距離，也不是平均餘裕。之前的 arm 都是「改一個參數 → 走一次距離」，
在一個跟失效機制無關的軸上量，所以十七次打平。

新設計把量測固定在**那個點**，把「demo 為什麼活」拆成四個互斥的假說，
每個實驗只回答一個二元問題。

### 27.1 先固定量測條件（protocol）

- DG、HS、身體站位**用膠帶標死**，書架路徑一組、繞開路徑一組
- 每次讀數：站定 **60 秒**，取整段 log
- 指標：coord 的 `txok/s`、node 的 `rx/s`（＝計數器，不是耳朵），lma 順帶記
- **耳朵只當旁證** —— 理由見 H4
- 每顆 bin 先在近距離確認 `txok=600` 再上點

### 27.2 四個假說

| # | 假說 | 一句話 |
|---|---|---|
| **H1** | 前向解調 | v2.4.0 解調器對延遲擴散的耐受度比 v1.4.0 差 |
| **H2** | ACK 回程 | w240 貼著就有 ~330/s 的 ACK 損失（§24.3）；深衰落下重傳預算被已送達的封包燒光 |
| **H3** | 頻率分集 | 書架把四個通道全滅（帶內等化才救得了）或只滅一兩個（通道跳躍該救卻沒救） |
| **H4** | **聽感掩蓋** | demo 的 radio 在那個點**一樣爛**，只是它的音訊管線（mute_packet / mute_on_underflow / 隱藏）把洞蓋住了 —— 「不斷」是耳朵的判斷，從來沒用計數器驗過 |

H4 特別要放進來：整條調查建立在「demo 的無線比較強」上，但這件事**從未被計數器證實過**。

### 27.3 實驗序列（便宜的先做）

**E1 — 分方向。** 0 個新 build。w240（350 µs 那顆）站上書架點，
**兩條 CDC 同時錄** `[DG]` 和 `[HS]`。
- HS 的 `rx` 跟著 DG 的 `txok` 一起崩 → 前向路徑死 → H1/H3 活，H2 降權
- HS 的 `rx` 維持 ~600 而 DG 的 `txok` 崩 → **ACK 路徑死** → H2 當選，
  修正候選完全不同（ACK 功率／時序），且 §24.3 的 330/s 底線就是同一件事

**E2 — demo 上同樣的儀器，量同樣的點。** 一個小改（demo dongle 加 txok/txna，
v1.4.0 的 `swc_statistics_t` 同欄位）。三個問題一次回答：
- demo 貼著的 txna 底線是多少？**~330 → 那是平台常態，§24.3 銷案；~0 → w240 特有，H2 加權**
- demo 在書架點 `rx/s` 有沒有掉？**有掉但聽起來沒斷 → H4 當選** —— 修的是音訊層不是無線層
- demo 靠「重傳成功」活（txna 暴增但 txok 撐住）還是「根本不太需要重傳」（txna 平靜）？
  後者指向 H1/H3 的實質差異

**E3 — core A/B，這次在對的條件。** 0 個新 build（`core-ab-coded` 就是）。
同一支原廠範例、兩個核心，站上書架點：
- v1.4.0 側活、v2.4.0 側死 → **H1 當選**，升級 SPARK 的證據拿到了
- 兩側都死 → 範例缺 demo 有的東西 → H1 降權，回頭看 app 層（配合 E2 結果）
- 兩側都活 → 失效需要 pinned 組態參與 → 交互作用，另開分支

**E4 — per-channel 能見度。** 一個小改：w240 node 加
`swc_connection_update_stats_per_channel()`，四個通道各印 rssi/rej。站上書架點：
- 只有一兩個通道崩 → 衰落是窄帶的，通道分集**本該救**，去看重傳的通道分佈 → H3
- 四個全崩 → 衰落比通道間距寬，只有解調器等化救得了 → H1 加權

**E5 — 已編好的崖邊 arm，改在點上量。** `arm-lock24k-phy-calib`（saved calib，demo 傳 true
我們傳 false）和 `arm-lock24k-phy-fec150-db`（編碼增益）。指標不是距離，
是**在點上 `txok` 撐不撐得住**。E1–E3 出結果前這兩顆是順手插隊用。

### 27.4 判決表

| E1 | E2 | E3 | 結論 |
|---|---|---|---|
| 前向死 | demo rx 也掉 | — | **H4：掩蓋差異**，修音訊層（w240 補 concealment） |
| 前向死 | demo rx 不掉 | v140 活 v240 死 | **H1：核心解調**，證據包給 SPARK |
| 前向死 | demo rx 不掉 | 兩側都死 | app 層還有沒找到的東西，E4 接手 |
| ACK 死 | demo txna 底線 ~0 | — | **H2：w240 的 ACK 路徑**，查 ACK 功率／時序 |
| ACK 死 | demo txna 底線 ~330 | — | 平台常態＋前向邊際，回 H1/H3 |

### 27.5 這個設計修掉舊方法的三個毛病

1. 距離 → 定點（量失效機制本身，不是走到它的路程）
2. 每 arm 一個變數但**指標錯了** → 指標改成計數器在點上的行為
3. 「demo 比較好」從耳朵來 → **E2 用計數器驗 demo**，H4 第一次被放上檯面

---

## 28. E1 的收穫：那個點是駐波死角，而先死的是 ACK 回程

### 28.1 使用者的觀察被數字證實：定點本身就是凹洞

6 m 那個掉音點**不用任何遮擋**就已經 lma=0.0。HS 在該點讀 rssi **7.7–10.8**，
而同距離別處讀 20–29 —— 一個 10 dB 以上的反射相消凹洞（駐波死角）。
書架與人體只是把本來就在洞底的訊號再往下壓。

### 28.2 前向鏈路在儀表歸零以下還在工作

HS 在 lma=0.0、rssi 低於 rnsi 的整段時間裡，**`rx=600/s` 一行都沒掉**。
v2.4.0 的解調器在死角裡仍然收下每一個封包 —— 前向路徑不是先斷的那個。

### 28.3 rej 與 lma 完全反相 —— ACK 回程先死

| HS 狀態 | rej |
|---|---|
| lma 3–6 | 24–41/s |
| **lma 0.0** | **102–367/s** |

`rej` 是**重複封包**被丟棄：HS 收到了、ACK 沒能回去、DG 白白重傳。DG 側同一時間 txna 拉高
（536、714/s）。§24.3 那條貼著也有 ~330/s 的 txna 底線是同一個現象的常態版本。

方向的不對稱有物理理由：**音訊前向有階梯功率（L4 寬度 6），ACK 回程是單一固定值** ——
而 stage 03 關掉 `TX_PULSE_WIDTH_MAX` 時把 ACK 寬度從 7 降到 5。
**每一顆 demo-align arm 的 ACK 都比主線原始狀態弱一格。**

### 28.4 E1 還沒完全結案

DG 與 HS 兩份 log 是不同次開機（時間戳 115k 對 35k），**崩潰瞬間的兩側對照還沒拿到**。
現有證據指向 H2 但不排除「人體加上去之後前向也跟著死」—— §10.1 在舊 build 上量過 rx 崩到 11/s。
補一次同時錄影即可結案。

### 28.5 H2 的直接檢驗：`arm-lock24k-phy-ackmax`

node 音訊 ACK 拉到滿軌（寬 7、gain 0、四個 band），其餘與 `arm-lock24k-phy` 完全相同。

`bin/demo-align/arm-lock24k-phy-ackmax/`
coord `ca904179…` / node `0efcaa3e…`，兩顆都燒。

arms ledger 記過「ACK 拉滿 NG」——但那是量**掉音距離**。這次的指標：

| 讀什麼 | H2 成立時應該看到 |
|---|---|
| 貼著的 txna 底線 | 從 ~330/s 明顯下降 |
| 死角（不遮擋）的 rej | 從 102–367/s 回到 ~30/s |
| 死角＋人體 | `txok` 撐住，斷音消失或明顯減輕 |

三個一起動 → H2 定案，而且 w240 與 demo 的差就要去 demo 的 ACK 路徑上找對應物。
底線不動 → ACK 功率不是那 330/s 的成因，H2 剩時序類解釋。

### 28.6 一個必答的問題（H4 還活著）

**HS 在死角 lma=0.0、rx=600/s 那一段時間，音有沒有斷？**
- 沒斷 → 一致：不遮擋時凹洞還不夠深
- **有斷** → 封包全到卻斷音 → 故障在音訊層，H4 直接升為領先

---

## 29. 崩潰瞬間的兩側對照：前向自己垮，H2 退位

### 29.1 這次兩側同一次開機、涵蓋崩潰全程

| | 深凹洞（遮擋）崩潰段 |
|---|---|
| HS `rx` | **600 → 42–441/s**（前向自己崩） |
| HS rssi | **6.3–7.3**（比雜訊底 11.6 低約 5 dB） |
| HS lma | 0.0 |
| DG `txok` | 600 → 100–500/s |
| DG `txna` | → **3000+/s**（重傳打滿，idle 一度歸零） |

### 29.2 §28.3「ACK 先死」修正

§28 那份是**淺凹洞**：不遮擋、HS rssi 7.7–10.8，前向 `rx` 撐在 600、只有 `rej` 上升 ——
在那個深度，確實是 ACK 回程先受影響。

但這份**深凹洞**（加遮擋、HS rssi 6.3）顯示：**前向 `rx` 自己崩到 42–441**。
不是 ACK 拖垮前向，是前向解調在 rssi 低於雜訊底 5 dB 時直接失敗。
`txna` 3000+ 是重傳把整個 slot 打滿的結果，不是 ACK 單獨的問題。

**所以主要故障是前向解調的靈敏度下限，H2 從領先退為次要**（ACK 較弱在淺凹洞仍有影響，
但不是深凹洞斷音的主因）。這把問題乾淨地推回 H1：demo 在同一個深凹洞下不斷。

### 29.3 唯一還沒被否證的假說：demo 的接收機在更低訊號下還能解

- H2（ACK）：淺凹洞成立、深凹洞不是主因 → 次要
- H3（頻率分集）：待 E4 per-channel 資料，但四通道 rssi 齊步下降不像窄帶
- H4（掩蓋）：使用者已確認淺凹洞「沒斷」＝一致；深凹洞是真斷（rx 真的掉），不是掩蓋 → 降權
- **H1（前向解調 / 接收靈敏度）：唯一與全部現象一致的** ——
  w240 在 rssi≈7（lma 0）保 600，rssi≈6.3 崩；demo 工作在 lma 0.0 的讀數（§22）。
  問題變成：**demo 的解調器地板是不是比 v2.4.0 低那 1–2 dB？**

### 29.4 E3 現在是決定性實驗

`core-ab-coded`（同一支原廠範例、v1.4.0 對 v2.4.0），站上這個深凹洞點，兩側各錄崩潰段。

| 結果 | 結論 |
|---|---|
| v1.4.0 側 `rx` 保 600，v2.4.0 側崩 | **H1 定案**：v2.4.0 核心解調地板較高，證據可交 SPARK |
| ~~兩側都崩~~ | ~~範例本身缺 demo 有的東西 → 不是純核心，回 app 層（E2 的 demo 儀器接手）~~ **作廢，見 §31** |
| ~~兩側都保~~ | ~~需要 pinned 組態才觸發 → 交互作用~~ **作廢，見 §31** |

E3 不需要新 build（bin 已存在），只需要在這個點量。這是目前信息量最大的一步。

### 29.5 附帶：ackmax 仍值得一測，但只為淺凹洞與 txna 底線

深凹洞主因既是前向，ackmax 不會救深凹洞的斷音。但它仍能回答 §24.3 的
330/s txna 底線是不是 ACK 太弱 —— 那是獨立的一格，且關係到整體重傳效率。

---

## 30. E3 儀器化：原廠範例只有整段 stat，改成每秒率

### 30.1 為什麼那份 stat block 不能用

`core-ab-coded` 是原廠 audio_unidirectional 範例，沒有 puretone 的 `[DG]`/`[HS]` 精簡行，
只有內建的完整 stat block。三個問題：

- **累積值，不是每秒率** —— 深凹洞的崩潰是動態的，累積百分比看不出來
- **手動按鍵才印一次** —— 對不上崩潰的時間點
- **兩個 SDK 版本格式不同**（v1.4.0 走 `sac_pipeline_format_stats`），不能直接並排

（附帶：那份 v2.4.0 的 stat `Link Margin Block Average: 343` = 34.3 dB，是近距離讀數，正常。）

### 30.2 加了跟 puretone 一致的 `[EX]` 行

兩側 node 的 `print_stats()` 開頭各插一段，每秒印：

```
[EX] <sdk> rx=<n>/s rej=<n>/s miss=<n>/s rssi=x.x rnsi=x.x lma=x.x
```

`rx/rej/miss` 是 `swc_connection_update_stats(rx_audio_conn)` 的每秒差分，
`rssi/rnsi/lma` 是 block average（十分之一 dB）。v2.4.0 用 `facade_get_tick_ms` 算窗口，
v1.4.0 的 `print_stats` 本來就每秒觸發，用固定 1000 ms 窗口。**兩側欄位與尺度相同，可並排。**

### 30.3 E3 的 bin（node 都重編，coord 未變）

| | coord / node |
|---|---|
| `bin/demo-align/core-ab-coded/v240/` | `72cd2100…` / `064da381…` |
| `bin/demo-align/core-ab-coded/v140/` | `ad9085df…` / `25b95bf9…` |

> **node 的 hash 於 2026-09-07 更正。** 本節寫於 09-04 11:36，而 `b3b8686`（11:47）修掉
> 「v2.4.0 範例的 `[EX]` 插在錯的函式裡」之後兩顆 node 重編過，原本記的
> `0d667c5d…` / `e4e911bd…` 是**修正前**的。coord 未受影響，兩個仍相符。
> 燒錄前對 hash 的話，以這一版為準。

**一個目錄裡的兩顆一起燒；兩個 SDK 版本不互通。**

### 30.4 量法與判決（同 §29.4）

站上那個深凹洞點（不用遮擋就已 lma=0，加人體到崩），各錄 node 的 `[EX]` 崩潰段：

| 結果 | 結論 |
|---|---|
| v1.4.0 `rx` 保 600、v2.4.0 崩 | **H1 定案**：v2.4.0 解調地板較高 |
| ~~兩側都崩~~ | ~~範例缺 demo app 有的東西 → 回 app 層~~ **作廢，見 §31** |
| ~~兩側都保 600~~ | ~~需 pinned 組態才觸發 → 交互作用~~ **作廢，見 §31** |

注意：範例是 ISI 0、每包約 1.33 次嘗試（§8 附記），不是 pinned 組態。

> **本節的判決表已被 §31 取代。** 上面兩列標作廢的理由：這支範例只有兩階、
> 缺 ADPCM／accumulator／resampler／mono，「它缺 demo app 有的東西」是恆真句，
> 不是量測結果。同時「保／崩」的二元讀法也不適用 —— 以這支宿主的體質，
> **兩側都崩才是最可能的結果**，而那恰好是原表裡唯一沒有資訊的一格。

---

## 31. E3 的判決表要改：範例不是 demo app，「差異在 app 層」是恆真句

> 2026-09-08。起因是使用者指出：拿 demo 的 unidir **範例**去對 demo 的 24-bit
> **headphone**，兩者本來就不是同一支 app，所以「差異在 app 層」這個結論沒有用。
> 這個反對成立，而且事實比印象更極端。

### 31.1 那支範例到底有多不像

`lib/sdk/app/example/audio_unidirectional` 的整條階梯只有兩階：

| | 範例 | demo mode 1（24-bit headphone） |
|---|---|---|
| 階數 | **2**（`fallback_mode_full` 24-bit、`fallback_mode_packed` 16-bit 打包） | **5** |
| ADPCM 壓縮 | 無 | rung 3、4 |
| accumulator | 無 | 每階都有 |
| resampler | 無 | 1:2、1:4 |
| stereo→mono | 無 | rung 4 |
| fallback CCA | 單一格 `SWC_CCA_AUDIO_FBK_TRY_COUNT 6` | 四格 8/11/13/15 |
| ISI | 0 | 1 |
| 每包嘗試次數 | 約 1.33（§8 附記） | 隨階梯 |

§9 的表早就記過「幾乎整條管線」都缺，也記過它「本來就是個爛宿主」。
**§30.4 第二列因此不是判決，是套套邏輯** —— 範例缺東西從來就不是待證命題。
第三列（兩側都保）同理：保或不保都不能反推 pinned 組態的作用。

### 31.2 但 E3 沒死，死的是讀法

E3 的設計 —— **同一支 app、兩個核心** —— 仍然是唯一能把核心單獨拉出來的做法，
這一點沒有被上面的反對動搖。範例爛只影響**靈敏度**，不影響**隔離性**。

真正的毛病是判決是二元的。以這支宿主的體質，**兩側都崩是最可能的結果**，
而那恰好是原表裡唯一沒有資訊的一格 —— 等於這個實驗最可能什麼都不回答。

所以要換的是「量什麼」：不是**有沒有崩**，是**在什麼條件下崩**。

### 31.3 陷阱：不可以拿兩個核心的 rssi 相減

直覺會說 `[EX]` 每秒都印 `rssi/rnsi/lma`，比兩側崩潰當下的 rssi 就好了。

**不行，而且這正是本文件已經犯過兩次的同一類錯**（§21.3 累積平均灌水 7.6 dB、
§22.3 拿不可比的東西相減）。§22.4 訂下的方法規則就是為了這個：
**只比同一支韌體內部的差值。**

rssi 是核心算出來的數字。跨 v1.4.0 與 v2.4.0 比絕對值，量到的「解調地板差 1–2 dB」
可能整個是刻度差，而這正好是待證命題的大小 —— 誤差和訊號同量級，等於沒量。

**能跨核心比的只有不經過任何一個核心的量**：位置、遮擋程度、姿勢。

### 31.4 新的判決表（固定點、漸進逼近）

量法：站在那個深凹洞定點，用**物理條件**當自變數（逼近凹洞的深度／人體遮擋的程度），
兩側各自找出「開始崩」的那個條件，比的是條件本身。

| 結果 | 結論 |
|---|---|
| v1.4.0 要**更深／更多遮擋**才崩 | **H1 成立**，差距用物理條件表達，不引用 rssi |
| 兩側在**同一條件**崩 | **這支探針解析不出核心差異** —— 不是「差異在 app 層」 |
| 兩側都不崩 | 該點對這支範例太淺，換更深的點 |

`rssi/rnsi/lma` 仍然要錄，但只當**同一支韌體內部**的趨勢用
（確認崩潰確實發生在凹洞底、而不是別的原因），不跨核心相減。

### 31.5 先講清楚的限制

範例跑 ISI 0、每包約 1.33 次嘗試，崩得比任何一個真實組態都早。
**解析度可能粗到看不出 1–2 dB。**

所以「兩側在同一條件崩」要讀成「這支探針不夠利」，**不是 H1 被否證**。
把它讀成否證，就會是第三次拿不可比的東西下結論。

若真的落在這一格，下一步是換更利的探針 —— E2（demo 自己的儀器）而不是 app 層溯源。
