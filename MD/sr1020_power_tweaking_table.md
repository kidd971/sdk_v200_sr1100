# SR1020 發射功率設定順序表（Power Tweaking）

> 用途：改 `swc_cfg_coord.h` / `swc_cfg_node.h` 的 pulse width / gain，或動 `SR1100_PULSE_COUNT`
> 之前的對照表。回答的是「哪一組設定比哪一組大」。
> 來源：SPARK《SR1020 UWB Certification Application Note》Table 8: Power Tweaking（第 11–12 頁，共 19 頁）。
> 留存日期：2026-12-01，由文件截圖轉錄。

---

## 1. 先讀這三點限制

1. **這是 SR1020 的表，不是 SR1100 的。** 本專案用的是 SR1100，只能當順序參考。
   `swc_cfg_coord.h` 的 `FB4_PWR_WIDTH` 註解提到 SR1100 datasheet 有自己的一張
   pulse count / width / PA gain 表，並說 width 6 / gain 1 是它的「Default」列 ——
   那一列在下面這張表裡不存在，所以兩張表確定不相同。SR1100 那張表不在這個 repo。
2. **表裡沒有 dB。** 它只給 21 個設定的大小順序，沒有說每一級差多少，也沒有說各級等距。
   「pulse count 1→2 是 +3 dB」這類數字**不能**從這張表得到，仍然只是推算。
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
- **實際差幾 dB 仍然要量。** 這張表只保證順序。需要確切數字時，用頻譜儀或功率計比兩個 build，
  或向 SPARK 要 SR1100 的對應表。
