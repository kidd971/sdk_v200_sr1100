# datalink 延遲量測：量到的是哪一段、怎麼量才不漏

> **全部是讀程式的推論與估算，尚未上板量測。** 量到後把數字填進 §6。
> 對象：`app/example/datalink/`（preset `datalink-quasar`）。記錄日期：2026-12-01。

## 1. 結論

1. **在 `datalink` 上量到的 end to end，就是 radio 連線這一段的完整延遲**：app 交給 SWC → 佇列 →
   空中 → 對端 app 驗完 CRC。資料是 TIM6 中斷裡 `dataforge` 自己生的，收到就丟，兩端沒有外部介面。
2. **它不等於產品的 end to end。** 產品還要加兩端的介面延遲（§5），full-speed USB 光輪詢就 1 ms，
   比整段 radio 延遲長。
3. **「總時間 ÷ 包數」量不到延遲**，得到的是封包間隔。延遲是固定偏移不會累加，除以 N 後只剩 1/N。
   要每一包各量一次再統計。

## 2. 延遲的三段

設定：slot 250 µs（`SCHEDULE {250}`）、產生週期 125 µs（`timeslot / 2`）、`SWC_QUEUE_SIZE 2`。

| 段 | 從哪到哪 | 界線 | 換 MCU 會變 |
|---|---|---|---|
| 佇列等待 | `swc_connection_send()` 到 radio 發射 | 不積壓時 0 到 250 µs，會漂移（兩個時鐘不同步） | 會 |
| 空中傳輸 | radio 發射到 HS radio 收完 | 單次小於 250 µs；每次重傳多一個 slot | 不會 |
| 接收端處理 | HS radio IRQ 到 callback 驗完 CRC | SPI 讀出 + PendSV + CRC | 會 |

**推論（未驗證）：** 產生速率是消耗的兩倍，佇列長期塞滿，原廠設定量到的數字會多出約一個 slot。
要量下限，把產生週期改成比 slot 長（例如 1 ms）。

## 3. 量法：GPIO 帶序號 + 邏輯分析儀

盲目 toggle 會漏 —— 掉包或重傳後邊緣對不上是哪一包。

- **DG 埋點**：`swc_connection_get_payload_buffer()` 成功之後（不是中斷入口，佇列滿時那次沒送包）。
- **HS 埋點**：`dataforge_validate_pseudo_crc()` 之後。
- 匯出後逐包配對，看最大值、p99.9 與配不上的包數，不要只看平均。
- 要拆三段：再接 DG radio 的 TX 動作腳（SYNC_TXEN，datalink 尚未接 `DEBUG_IO_TXEN`）與 HS radio IRQ。

**「帶序號」的做法**：腳位不是每包翻一次，而是電位直接等於該包序號的一個 bit。封包裡本來就有
`dataforge` 的 8-bit 序號，兩端各用兩支腳，HS 用的是**收到的**序號：

```c
/* DG：序號加一之後。HS：驗完 CRC 之後，seq 換成 dataforge_extract_seq_num(payload)。 */
if (seq & 1)  { quasar_debug_io_set(IO_A); } else { quasar_debug_io_clear(IO_A); } /* 資料腳 = 序號最低位 */
if (seq == 0) { quasar_debug_io_set(IO_B); } else { quasar_debug_io_clear(IO_B); } /* marker = 序號歸零 */
```

- **marker 腳**約每 256 包一個脈衝。DG 與 HS 的 marker 是同一包，是配對的起算點。
- **資料腳**從 marker 往後數，DG 的第 n 個邊緣配 HS 的第 n 個邊緣，相減就是那一包的延遲。

| 情況 | 盲目 toggle | 腳位 = 序號最低位 |
|---|---|---|
| 掉一包 | 照樣翻，看不出來，之後全部配錯 | 序號偶數跳偶數，腳位不翻，少一個邊緣 |
| 重傳後才收到 | 邊緣晚到，配對仍對 | 同左，延遲多出整數個 slot |

**極限**：只帶一個 bit 時，連掉兩包腳位又會翻，會誤判成「一包延遲很久」。補救有二 ——
marker 每圈重新對齊，邊緣數不對的那一圈整圈丟掉；或確認錄製期間 HS 的 `invalid_payload_count`
沒有增加，那就一包都沒掉，照順序配對完全正確。想更穩就多用幾支腳帶更多 bit。

## 4. 待確認

- 板上哪幾支 debug IO 有拉出來（查 `quasar_def.h`）。
- 這條 connection 的重傳預設值（app 沒有明寫）。

## 5. 各輸出入介面的延遲估計（64 bytes 一包，未實測）

| 介面 | 傳 64 bytes 本身 | 等待時間（通常才是主要的） | 合計量級 |
|---|---|---|---|
| USB full-speed，interrupt / isochronous | 約 50 µs（12 Mbps，含 token 與 handshake） | 0 到 1 ms，平均 0.5 ms：裝置要等 host 下一次輪詢 | 0.5 到 1 ms |
| USB full-speed，bulk（CDC） | 約 50 µs | bus 上可以比 1 ms 快，但 host 驅動常按 frame 整批交給應用程式；視 host | 幾百 µs 到 1 ms 以上 |
| USB high-speed | 約 1 µs（480 Mbps） | 0 到 125 µs，平均約 60 µs（microframe） | 約 100 µs |
| SPI 40 MHz | 12.8 µs（512 bits ÷ 40 MHz） | 我們當 slave 時要等 master 來讀；視 master | 十幾 µs 起，上限看 master |
| SPI 24 MHz | 21.3 µs | 同上 | 同上 |
| UART 3 Mbps | 213 µs（每 byte 10 bits） | 判斷一包結束：用 idle 偵測約多 1 個字元時間（約 3 µs） | 約 0.2 ms |
| UART 921600 | 0.69 ms | 同上，約 11 µs | 約 0.7 ms |
| UART 115200 | 5.56 ms | 同上，約 87 µs | 約 5.6 ms |

- 進和出各算一次，介面延遲要加兩次。
- SPI 佔時間的是握手（拉 IRQ、等 master 發起），不是時脈本身。
- USB 只算到 bus，host 驅動與作業系統另計。u535 只有 full-speed。
- 音訊介面不按包算：I2S 看 DMA 一塊幾個取樣，USB audio 通常數 ms。

## 6. 實測數字

| 條件 | 包數 | 平均 | p99.9 | 最大 | 掉包 | 日期 / commit |
|---|---|---|---|---|---|---|
| （尚無資料） | | | | | | |
