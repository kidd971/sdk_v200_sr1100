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


### 2.1 已經一致的（不要再動）

| 項目 | 值 | 來源 |
|---|---|---|
| schedule | 21 slots × 250 µs，coord 20 : node 1 | demo `app_mode.c` mode 1 `.network` |
| modulation / FEC / chip rate | `SWC_MOD_IOOK` / `SWC_FEC_1_2_5_0` / `20.48 MHz` | 兩邊逐值相同 |
| channel freq / sequence | `{164,174,184,194}` / `{0,1,2,3}` | 相同 |
| `SR1100_PULSE_COUNT` | **1** | demo `wireless_common.c:16`，全樹唯一定義 |
| ISI mitigation | **level 1** | demo `dongle.c:1178`、`headset.c:1165`，各一處、非 mode 相關 |
| radio 數 | **single** | demo `Quasar-R1` preset 為 `SINGLE_TRANSCEIVER` |
| 階梯階數 | 5 階 | 相同 |
| main audio CCA `retry_time_pll` | 96（4.688 µs） | 相同 |

> `SR1100_PULSE_COUNT` 這格把總帳 §5 留下的兩個候選關掉了一個：demo 也跑 1，
> 調到 2 或 3 是**超出**參考值而不是對齊它。
>
> **2026-09-03 修正**：這張表原本還有兩列 ——「audio TX power width `1/1/1/1` gain `5/5/4/2`」與
> 「node ACK power width `5` gain `1`」，註明「總帳已記錄」。**兩列都是 mode 0 的值**，
> 跟 §1.2 修正掉的是同一個錯誤：總帳是在對照組被更正成 mode 1 之前讀的。
> 它們已經移到 §2.2 的 E、F、G，並在 stage 03 施工。
> 這也表示總帳 §5「發射設定逐值對齊後距離仍然輸」那個結論**沒有成立過** ——
> 當時對齊的是 mode 0，而 mode 0 的功率階梯比 mode 1 保守得多。

### 2.2 仍然不同的（施工清單）

| # | 項目 | demo mode 1 | W240 目前 |
|---|---|---|---|
| A | main audio CCA `try_count` | **4** | **2** |
| B | fallback 各階 CCA try count | **8 / 11 / 13 / 15** | 7 / 13 / 14 / 14 |
| C | fallback 各階 threshold（payload B） | **182 / 154 / 60 / 47** | 由 sample count 算出，mode 3 為 54 |
| D | 底部階格式 | 48k ADPCM **mono** | 24k ADPCM **stereo** |
| E | base audio TX power | **`1/4 · 1/4 · 1/4 · 2/2`** | `1/5 · 1/5 · 1/4 · 1/2` |
| F | fallback L1–L3 TX power | **L1 `3/5·3/5·3/4·3/2`**<br>**L2 `5/5·5/5·5/4·5/2`**<br>**L3 `6/2·6/2·6/1·6/0`** | L1 `2/5·2/5·2/4·2/3`<br>L2 `3/4·3/4·3/3·4/3`<br>L3 `3/1·3/1·4/0·5/0` |
| G | node audio ACK power | **`5/0` 四個 band** | `7/1`（`TX_PULSE_WIDTH_MAX=1` 把 5 拉成 7） |

> E、F、G 的格式為 `width/gain`，四個 band 依序 164 / 174 / 184 / 194。
> gain **0 是最大振幅**（0 dB），數字越大越弱。
>
> **注意 A**：總帳 §1 寫「demo 是 15，差這一格不用管」，那讀的是 **mode 0** 的值。
> 單向的 mode 1 主聲道只要 `try_count = 4`。W240 的 2 距離它只差兩格，不是十幾格。
>
> **注意 C**：threshold 是那一階的 payload 大小，由 sample count 與 accumulator 推導，
> 不能單獨填。要對齊得連 `MAIN_CHANNEL_FBK_*_SAMPLE_COUNT` 與 acc 比例一起看。
> 總帳把 mode 3 縮回 **54** B 是照 mode 0 的值；mode 1 對應的是 **60** B。
>
> **C 重做時必須連 accumulator 一起搬，否則 rung 2 是靜音的。** stage 02 就是這樣翻車的：
> 它搬了 sample count 與 rung 3 的 acc，卻把 rung 1、2 的 acc 留在 mode 0 的 17/10。
> accumulator 是對 producer payload 以**位元組**運算的（base 36 時是 288 B ＝ 36 × 2ch × 32-bit I2S），
> 17/10 收 489 B ＝ 61.125 個 stereo frame，不是整數格，除以 2 之後也不是宣告的 30 與 38 ——
> rung 2 宣告 38、實際約 30。而 `sac_fallback` 把 mode 的 `sample_count` 寫進
> `current_sample_count`，node 的內插路徑拿它比對收到的封包（`sac_src_cmsis.c`，
> 不合就回 `SAC_ERR_INVALID_PACKET_SIZE`），所以那一階不是變難聽，是**整階靜音**。
>
> 正確的一組是 demo mode 1 的 rung 1 `5/3`、rung 2 `19/9`，在 base 36 下整除：
> 288 × 5/3 ＝ 480 B ＝ 60 格、288 × 19/9 ＝ 608 B ＝ 76 格。這已經寫在 `02a`（`61e152b`）裡，
> **02 重做時把 02a 一起 cherry-pick**。
>
> 現在退回後 base 是 40，acc 17/10 收 320 × 17/10 ＝ 544 B ＝ 68 格、除以 2 ＝ 34，與宣告值相符，
> 階梯回到 242 / 206 / 138 / 54 / 48。
>
> **注意 D**：D 不是設定搬移。W240 的 `core/audio/processing/` 沒有 `sac_mode_conversion.c`，
> `sac_compression.h` 也沒有 `sac_compression_stereo_mono_process()`。而且兩者空中位元率相同
> （24k×2×4 = 48k×1×4 = 192 kbit/s），換過去買不到 link budget。排最後，或不做。
>
> **注意 E、F、G**：這三項是 2026-09-03 才發現的 —— §2.1 原本把它們列為「已經一致」，
> 依據是 mode 0 的值。E 與 F 的差距集中在階梯中段：demo 的 L2 是 width 5、L3 是 width 6，
> 這裡卻還停在 3 到 5，也就是 **demo 在鏈路開始劣化時把功率拉得更早更猛**。
>
> F 有一半是往**下**改的：L2、L3 的 band 1–3 gain 反而弱一格（4→5、1→2、0→1），
> 因為 demo 在那兩階是用脈寬而不是振幅買 margin。照 §2.0 一起照抄。
>
> **注意 G**：`TX_PULSE_WIDTH_MAX` 預設是 1，它同時把 L4 的 width 從 6 拉到 7、
> 把 node ACK 的 width 從 5 拉到 7。**只要它是 1，這兩格就永遠到不了 demo 的值**，
> 所以 stage 03 一併把它的預設關成 0。這是個 raise，本來就不屬於對齊系列。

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
| 03 | `03-power-align` | §2.2 **E＋F＋G**：base、fallback L1–L3、node ACK 全部填 demo mode 1 的值；`TX_PULSE_WIDTH_MAX` 預設 1 → 0 | `658a743` ＋ 退回 | **已建** | — | — | **疊在 01 上，不含 02／02a** —— 階梯回到 242/206/138/54/48。純數值複製，只動兩個 header。§2.1 原本說這些「已經一致」，那是 mode 0 的值。**兩顆都要燒**（G 在 node 端） |
| 04 | `04-fbk-latency` | 底部兩階 latency 40/40 ms → demo 的 10/15 ms | — | 規劃 | — | — | 同樣是純數值複製，五個常數。**與總帳直接衝突**，見 §5 |
| 05 | `05-saved-calib` | `RADIO_USE_SAVED_CALIB` false → true，兩個角色 | — | 規劃 | — | — | 一個 `-D`。直接對應量到的 rx_rej 失效模式 |
| 06 | `06-data-power` | 資料連線四張功率表填 demo mode 1；node 資料 CCA 15 → 14 | — | 規劃 | — | — | 純數值複製。link margin 走資料連線，弱了會拖累階梯判斷 |
| 07 | `07-rung3-thresholds` | rung 3 補上 demo 有設的 `cca_bad_*`（60 % / 0.1 s）與 buffer load 48 | — | 規劃 | — | — | 兩行，收尾用 |
| — | — | §2.2 D：48k mono 底階 | — | 擱置 | — | — | 需要移植 audio core，且位元率中性，見 §2.2 注意 D |

### 每一階要填的欄位

- **近端遮擋**：身體遮擋下是否斷音；同時記 node 的 `rx_rej` 走勢
- **遠端掉線距離**：公尺；同時記掉線當下的 `lm` 與 coord 的 `cca_fail`
- **備註**：跟預期不符的地方寫在這裡，這比符合預期的結果有價值

---

## 5. 已知的空白

- **A、B、C 全部預期無效。**（A 與 B 合併為 stage 01 一起建，因為兩者都只動 coordinator 的 CCA，分開燒兩次沒有辨別力。） 總帳 §1 量到兩種失效的 `cca_fail` 都是 0，CCA 這條線已經關掉；
  §5 也記錄發射設定逐值對齊後距離仍然輸。所以這三階的價值是**排除**，不是修復。
- **latency 是目前最值得看的一格。** 底部兩階這裡是 40/40 ms，demo mode 1 是 10/15 ms —— 只有四分之一。
  而 40 ms 正是總帳 §2 列為「四項缺一不可」之一（30 ms 不夠、近端斷音會回來）。
  **demo 用四分之一的 buffer、single radio、ISI 1，近端和遠端都不斷音。** 這兩件事不可能都對，
  除非 demo 有別的東西在做那份工。這是 stage 04，也是這整個調查目前最尖銳的問題。
- **E、F、G 不在「預期無效」那一列。** 上面第一點說 A、B、C 的價值是排除而不是修復，
  那是因為它們對應的機制都已經被量測關掉了。功率不是 —— 總帳判定「發射設定已對齊」時
  比對的是 mode 0，而 mode 1 的中段功率比 mode 0 寬 2 到 3 格。
  **這是這個系列裡第一階有理由預期會動到遠端距離的改動。**
- **真正的差異可能不在 `app_mode.c` 裡。** demo 與 W240 的無線參數對齊到這個程度之後仍有距離差，
  下一個該看的是兩邊 SWC 函式庫本身的版本差異，以及 demo 有而 unidir 沒有的執行期行為
  （階梯遲滯、連線優先權、pairing 後的參數）。這需要在 demo 樹上插樁量測，
  而那現在做得到了 —— 見 §1.1。
