# SR1020 發射功率設定順序表（Power Tweaking）

> 用途：改 `swc_cfg_coord.h` / `swc_cfg_node.h` 的 pulse width / gain，或動 `SR1100_PULSE_COUNT`
> 之前的對照表。回答的是「哪一組設定比哪一組大」。
> 來源：SPARK《SR1020 UWB Certification Application Note》§7.4 Step 3 – Power Tweaking，Table 8
> （第 11–12 頁，共 19 頁）。
> 留存日期：2026-12-01，由文件截圖轉錄。

---

## 1. 先讀這三點限制

1. **這是 SR1020 的表，不是 SR1100 的。** 本專案用的是 SR1100，只能當順序參考。
   `swc_cfg_coord.h` 的 `FB4_PWR_WIDTH` 註解提到 SR1100 datasheet 有自己的一張
   pulse count / width / PA gain 表，並說 width 6 / gain 1 是它的「Default」列 ——
   那一列在下面這張表裡不存在，所以兩張表確定不相同。SR1100 那張表不在這個 repo。
2. **每一級約 0.5 dB，是原文給的近似值。** §7.4 原文：
   "you can use the table below to increase or decrease the average/peak power. There is a
   difference of approximately 0.5 dB between settings." 所以級數差 × 0.5 dB 可以當估算，
   但它是「approximately」、是 SR1020 的數字、而且講的是認證量測的 average/peak power ——
   不是在這條鏈路上量到的鏈路預算。確切值仍然要用頻譜儀或功率計量。
   附帶更正：先前推算的「pulse count 1→2 = +3 dB」（能量加倍）與此表不符。照表，
   同 width 下 count 1→2 是 5 級，約 **+2.5 dB**。
3. **「Power Amplifier Backoff」對應 `tx_pulse_gain` 是推論。** 依據是 `swc_api.h` 把
   `tx_pulse_gain` 定義為 0 = 最大（0 dB）、3 = 最小（−1.8 dB），方向與「backoff」一致。
   原文件沒有直接寫出這個對應。

---

## 2. 原表

Setting 越大輸出越大。

| Setting | Pulse Count | Pulse Width | PA Backoff |
|---|---|---|---|
| 21（max） | 3 | 7 | 0 |
| 20 | 3 | 6 | 0 |
| 19 | 3 | 5 | 0 |
| 18 | 2 | 7 | 0 |
| 17 | 2 | 6 | 0 |
| 16 | 2 | 5 | 0 |
| 15 | 2 | 4 | 0 |
| 14 | 2 | 3 | 0 |
| 13 | 1 | 7 | 0 |
| 12 | 1 | 6 | 0 |
| 11 | 1 | 5 | 0 |
| 10 | 1 | 4 | 0 |
| 9 | 1 | 3 | 0 |
| 8 | 1 | 2 | 0 |
| 7 | 1 | 1 | 0 |
| 6 | 1 | 1 | 1 |
| 5 | 1 | 1 | 2 |
| 4 | 1 | 0 | 0 |
| 3 | 1 | 0 | 1 |
| 2 | 1 | 0 | 2 |
| 1（min） | 1 | 0 | 3 |

---

## 3. 從表上讀得出來的事

- **優先順序是 pulse count > pulse width > PA backoff。** 表是嚴格分層的：
  先比 count，同 count 再比 width，backoff 只在最底下當微調。
- **count 2 的最低一級（width 3，Setting 14）排在 count 1 的最高一級（width 7，Setting 13）之上。**
  也就是 count 1 能到的頂就是 Setting 13，再往上只能加 pulse count。
- **count 2 只列 width 3–7，count 3 只列 width 5–7。** 表上沒有「count 2 + 窄 width」的組合，
  原因文件截圖裡沒有說明。
- **PA backoff 只出現在 width 0 和 1。** width 2 以上表列全部是 backoff 0。
  表上沒有任何「寬 width + 非零 backoff」的列。
- **要在 count 2 之內往下修，表的做法是減 width（18→14），不是加 backoff。**

---

## 4. 現行設定落在表的哪裡

對照 `rel/v2.4.2`（`SR1100_PULSE_COUNT` = 1）。「表外」表示該組合不在表列，位置是依
「同 width 下 backoff 越大越小」推估的。

### DG 音訊 fallback（階 1–4 = SWC level 1–4）

| level | width（band 1–4） | gain（band 1–4） | 表上位置 |
|---|---|---|---|
| 1 | 2 2 2 2 | 5 5 4 3 | 表外，低於 Setting 8。gain 5、4 另外超出 `swc_api.h` 的 0..3 |
| 2 | 3 3 3 4 | 4 4 3 3 | 表外，低於 Setting 9 / 10。gain 4 超出 0..3 |
| 3 | 3 3 4 5 | 1 1 0 0 | band 3 = Setting 10、band 4 = Setting 11；band 1–2 表外，略低於 9 |
| 4 | 6 6 6 6 | 1 1 1 0 | band 4 = Setting 12；band 1–3 表外，略低於 12 |

### 其他

| 用途 | width | gain | 表上位置 |
|---|---|---|---|
| HS 音訊 ACK（不隨階梯動） | 5 5 5 5 | 1 1 1 1 | 表外，略低於 Setting 11 |
| DG / HS 資料 | 6 6 6 6 | 2 2 1 0 | band 4 = Setting 12；其餘表外，低於 12 |
| HS 資料 ACK | 6 6 6 7 | 3 3 2 2 | 表外，低於 Setting 12 / 13 |
| `FBK4_TX_POWER_REF=2`、`ACK_TX_POWER_MAX=1`（lab arm） | 7 | 0 | Setting 13，count 1 的頂 |

現行表有大量「寬 width + 非零 backoff」的組合，這些都不在 SR1020 的表列上。
它們逐值等於 SPARK 自家 audio demo 的設定（見 [link_rf_settings_baseline.md](link_rf_settings_baseline.md)），
所以不是我們自己發明的，但也無法用這張表判斷它們的確切大小。

---

## 5. 對「要加功率」的含意

- **階 4 在 count 1 之內只剩一級。** 現在約在 Setting 12，頂是 13（width 7 / gain 0）。
  那一級已經量過兩輪，掉線距離沒有動（[link_dropout_arms_ledger.md](link_dropout_arms_ledger.md) §5）。
- **再往上只能動 `SR1100_PULSE_COUNT`。** 它是全域的：每一階、資料連線、兩個 ACK 一起動，
  兩端必須同值（理由見 `swc_cfg.h` 該巨集的註解）。
- **動了 count 之後要細調，照表是調 width。** count 2 有 width 3–7 五級可選（Setting 14–18）。
  例如 count 2 / width 3 是「比 count 1 的頂再高一級」的最小增量。
- **階 1–3 在 count 2 下會落到表外。** 它們現在是 width 2–5，而表上 count 2 最低只列到 width 3。
  階 1 的 width 2 配 count 2 沒有對應列，行為未知，要上板驗證。
- **實際差幾 dB 仍然要量。** 下面的估算用的是原文的「約 0.5 dB / 級」。需要確切數字時，
  用頻譜儀或功率計比兩個 build，或向 SPARK 要 SR1100 的對應表。

### 5.1 以 0.5 dB / 級估算（階 4，起點約 Setting 12）

| 目標 | 級數 | 落點 | count / width / gain | 建置旗標 |
|---|---|---|---|---|
| +0.5 dB | 1 | 13 | 1 / 7 / 0 | `-DFBK4_TX_POWER_REF=2`（已量過，掉線距離沒動） |
| +1 dB | 2 | 14 | 2 / 3 / 0 | `-DSR1100_PULSE_COUNT=2 -DFB4_PWR_WIDTH=3 -DFB4_PWR_GAIN=0` |
| +2 dB | 4 | 16 | 2 / 5 / 0 | `-DSR1100_PULSE_COUNT=2 -DFB4_PWR_WIDTH=5 -DFB4_PWR_GAIN=0` |
| +2.5 dB | 5 | 17 | 2 / 6 / 0 | `-DSR1100_PULSE_COUNT=2 -DFB4_PWR_WIDTH=6 -DFB4_PWR_GAIN=0` |
| +3 dB | 6 | 18 | 2 / 7 / 0 | `-DSR1100_PULSE_COUNT=2 -DFB4_PWR_WIDTH=7 -DFB4_PWR_GAIN=0` |
| +4.5 dB（全表最大） | 9 | 21 | 3 / 7 / 0 | `-DSR1100_PULSE_COUNT=3 -DFB4_PWR_WIDTH=7 -DFB4_PWR_GAIN=0` |

讀這張表要知道的：

- **band 1–3 的起點略低於 12**（gain 1 而非 0），所以它們的實際增量比表列多一點點。
- **`FB4_PWR_*` 同時改 HS 的音訊 ACK**（`swc_cfg_node.h`）。ACK 起點約 Setting 11，比 DG 階 4 低一級，
  所以同一組旗標下 ACK 的增量比上表多約 0.5 dB。
- **`SR1100_PULSE_COUNT=2` 不只動階 4。** 其他每一張表的 width 都不變，所以凡是 width ≥ 3 的項目
  （階 2、階 3、資料連線、資料 ACK）都各上去 5 級，約 +2.5 dB。階 1（width 2）落在表外。
- **只下 `-DSR1100_PULSE_COUNT=2`、不帶 `FB4_PWR_*`**：階 4 是 count 2 / width 6 / gain 1,1,1,0，
  約 Setting 17，約 +2.5 dB；ACK 是 count 2 / width 5 / gain 1，約 Setting 16。
- **兩端都要帶同一組旗標**，各自編在獨立的 build 目錄。
