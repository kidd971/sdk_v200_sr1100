# puretone_unidirectional v2.4.2_rc1 —— 測試說明

指令和事件列在最前面 —— 那是 ODM 整合時最常翻的兩節。
音訊、fallback、回連在第 4 節之後。

單向音訊：**DG（coordinator）送，HS（node）收**。24 kHz stereo、5 階 fallback、ISI 1。

檔名結尾 `-DG.bin` 是送端，`-SR_HS.bin` / `-DR_HS.bin` 是收端（單 / 雙 radio）。
**燒錯角色的症狀是「完全沒聲音」**，跟其他故障長得一樣 —— 開機那行會告訴你燒的是哪一包。
哪塊板、驗到什麼程度，看同目錄的 `MANIFEST.md`；版本沿革看 `REVISION_HISTORY.md`。

---

## 1. AT 指令

以下是**程式碼實際註冊的全部 22 個**。與 PRD 有出入時以這裡為準。

| 指令 | 回應 |
|---|---|
| `AT+PING` | `OK` |
| `AT+HELP` | `+HELP:` 後接指令清單 |
| `AT+VER` | `+VER: SPARK SDK SR1100 v2.4.2_rc1` |
| `AT+FW_VERSION?` | `+FW_VERSION: v2.4.2_rc1` |
| `AT+MODULE_INFO?` | `+MODULE_INFO: HW=<n>,FW=v2.4.2_rc1,Chip=<n>,SN=<16 hex>,Addr=0x<xx>` |
| `AT+MODULE_RESET` | `OK`，然後 MCU reset |
| `AT+LE_UWB_CONN_STATUS?` | `+LE_UWB_CONN_STATUS: <n> (<NAME>)`，`0=STANDBY 1=PAIRING 2=CONNECTED 3=CONNECTING` |
| `AT+LE_UWB_GET_ROLE?` | `+LE_UWB_GET_ROLE: <n> (<NAME>)`，`0=NODE/HS 1=COORDINATOR/DG`（與 `AT+LE_UWB_CONN_STATUS?` 同格式；注意極性與配對模組內部的角色編號相反，以韌體 `AT+HELP` 為準） |
| `AT+LE_UWB_PAIR` | `OK`，立刻進配對 |
| `AT+LE_UWB_CONNECT` | `OK`，重建已儲存的鏈路（實作是 MCU reset）|
| `AT+LE_UWB_DISCONNECT` | `OK`，拆鏈路、**保留**配對紀錄 |
| `AT+LE_UWB_SHUTDOWN` | `OK`，拆鏈路並關掉 radio 電源；MCU 繼續回應 AT |
| `AT+VENDOR_CMD=<id>[,"<hex>"[,"ACK"]]` | `OK`；`id` 1–223，payload 最多 **8 bytes** |
| `AT+VOL=<0-100>` / `AT+VOL?` | `OK` / `+VOL: <n>`。**只有 HS 有輸出**，DG 不轉發 |
| `AT+PLAY` / `AT+STOP` / `AT+NEXT_TRACK` / `AT+PRE_TRACK` | `OK`。**兩端都能下**，對面吐對應的 `+EVENT`。見 §8 的重要注意 |
| `AT+BATTERY?` | `+BATTERY: <0-100>` |
| `AT+CONN_LM?` | `+CONN_LM: <n>dB` 或 `+CONN_LM: N/A` |
| `AT+CONN_QUALITY?` | `+CONN_QUALITY: GOOD` / `WEAK` / `CRITICAL` / `N/A`，見 §2 |
| `AT+I2S_MUX` | `+I2S_MUX: <sel>`，切換板內 codec / 外部 I2S。與**按鍵 2** 共用同一個狀態（`v2.4.2_rc1` 起，見 §4） |

**`AT+CONN_LM?` 兩端意義不同**（PRD 未收錄，依決定不收）：
兩端都量**自己的 data 連線**（每 10 ms 無條件收到，所以沒在播音訊時也有數字），
回真正的 dB。但方向相反 —— HS 量的是 DG→HS（音訊同方向），**DG 量的是 HS→DG，
是反方向的代理值**，不等於音訊鏈路的餘裕。
`0` 代表「沒有量測」（未配對），**不是 0 dB**。

v2.4.1_rc3 起才是 dB；更早的版本回的是 transceiver 原始碼值（近距離約 200），
卻也加了 `dB` 字尾。**診斷用，不要拿它做切換判斷** —— 判斷看 `AT+CONN_QUALITY?`。

---

## 2. 事件（`+EVENT:`）

主動送出，不需要查詢。以下是**程式碼實際會送的全部**，格式照抄。

### 開機

```
+EVENT: BUILD: v2.4.2_rc1 role=<COORDINATOR|NODE> <date> <time>
+EVENT: LE_UWB_READY
+EVENT: LE_UWB_RECONNECTING  flash 有配對紀錄，開始開機回連（v2.4.2_rc1 之後的版本才有）
```

`LE_UWB_RECONNECTING` 之後，對方有回就送 `LE_UWB_CONNECTED`，不論等多久。等不到對方時不會再送任何事件
（`v2.4.2_rt05` 起；`v2.4.1_rc8` 到 `v2.4.2_rt03` 是等 3 s 後送 `LE_UWB_PAIRING`）。flash 沒有紀錄時不會送，`LE_UWB_READY` 之後直接是 `LE_UWB_PAIRING`。

### 致命錯誤

```
+EVENT: FATAL: <訊息>        例如 +EVENT: FATAL: Quasar Error! Code: 123
```

模組送出這行之後就停住，不再回應 AT，只有 reset 能恢復。BSP / SAC / SWC / 配對模組的致命錯誤都走這裡。
以前這個訊息只印在 console，而 set-H 的 u535 把 console 關掉了，所以看起來只是「模組沒反應」。

### 配對

```
+EVENT: LE_UWB_PAIRING       進入配對
+EVENT: LE_UWB_PAIRED        配對成功
+EVENT: LE_UWB_PAIR_FAIL     逾時 / app code 錯 / 中止，三者共用這一個
+EVENT: LE_UWB_UNPAIRED      配對紀錄已擦除
```

**`LE_UWB_UNPAIRED` 只會由按鍵觸發**，因為只有按鍵會擦掉紀錄（見 §5）。
下完 AT 指令不要等這個事件。

### 連線

```
+EVENT: LE_UWB_CONNECTED
+EVENT: LE_UWB_DISCONNECTED
+EVENT: LE_UWB_CONNECT_FAIL
+EVENT: LE_UWB_STANDBY
```

### 鏈路品質

```
+EVENT: LE_UWB_QUALITY:GOOD
+EVENT: LE_UWB_QUALITY:WEAK
+EVENT: LE_UWB_QUALITY:CRITICAL
```

**判準是 fallback 階數，不是 link margin**（v2.4.1_rc3 起；舊版用 5/10 dB 門檻，
在 0.5 m 也會報 WEAK，因為它比較的是原始碼值不是 dB）。對應關係：

| 階 | 音訊格式 | 事件 | SoC 該做什麼 |
|---|---|---|---|
| 0–2 | 48k 24-bit / 16-bit | `GOOD` | 可以用 UWB |
| 3 | 48k ADPCM | `WEAK` | 可以用 UWB；藍芽**必須已經可以出聲** |
| 4（最底階） | 24k ADPCM | `CRITICAL` | 切藍芽 |

（`v2.4.1_rc3` 是階 2 就 `WEAK`、階 3–4 就 `CRITICAL`，掉到 48k ADPCM 就叫 host 切走，太早。）

**兩端都會送 `CRITICAL`。** 上面那張表對 DG 和 HS 一視同仁：階 4 就是 `CRITICAL`，
哪一端都一樣。

**HS 另有保底**：只要輸出真的斷了一次（consumer underflow，每次 30 ms 靜音），
不管在第幾階都直接送 `CRITICAL`。DG 沒有這一條 —— 斷音發生在 HS 的喇叭上，DG 量不到。
所以兩端的 `CRITICAL` 意思略有差別：HS 的可能是「階數掉了」也可能是「真的斷過音」，
DG 的只會是前者。**DG 不會比 HS 晚發現階數問題**，它少的只是「還沒掉到第 4 階、
但實際上已經斷過音」這一種情況。

**SoC 的切換規則（快切慢回）**：

- **收到 `CRITICAL` → 切到藍芽。**
- **在藍芽上時，只有收到 `WEAK` 或 `GOOD` 才切回 UWB。** 收到 `CRITICAL` 就留在藍芽。
- **`+EVENT: LE_UWB_CONNECTED` 不是切回 UWB 的訊號。** 連上後約 2 秒才會送出第一則品質事件，
  在那之前鏈路好壞還不知道（`AT+CONN_QUALITY?` 回 `N/A`）。
- **重連後第一則品質事件通常是 `CRITICAL`**：斷線那段時間佇列堆積把階梯推到了底階，
  重連後從那裡往上爬。這時 SoC 本來就在藍芽上，**留在藍芽**，等收到 `WEAK` 或 `GOOD`
  再切回。鏈路正常的話大約連上後 5 秒（settle 2 秒 + 階梯爬出底階要 3 秒）。
  在 `CONNECTED` 就切回 UWB 的 host 會在 2 秒後收到這則 `CRITICAL`，又切回藍芽 ——
  這就是「重連後來回切」的原因，不是鏈路又壞了。
- 開機第一次連上時階梯從最高階開始，第一則就是 `GOOD`，約 2 秒就能切到 UWB。

**時序**：

- **連上後約 2 秒會主動送一次當前等級**，不用輪詢。`+EVENT: LE_UWB_CONNECTED` 之後
  等這一則就對了。
- 那 2 秒內不評估也不送，`AT+CONN_QUALITY?` 這段時間回 `N/A`。這不是還沒實作：
  那時 DG 的階梯還在 hold，鏈路還沒被真正評估過。
- 之後**只在等級改變時送**，不重送。
- **變壞變好都立刻送**，而且送的就是當下的階數對應的等級。
  階梯自己往上爬就要好幾秒（階 4→3 要 link margin 連續 3 秒夠高，階 3→2 要 2 秒），
  往下掉每階約 100 ms，所以「快掉慢升」是階梯本身的特性，事件層不再另外延遲。
  （`v2.4.1_rc4` 之前變好要連續 5 秒、一次只回一階，結果 `WEAK` 送出時階梯往往已經到階 2 了。）

> **舊韌體沒有連上後這一則。** `v2.4.1_rc3`（`c057a45`）之前是跨門檻觸發的：
> 一條連上就正常的鏈路兩個門檻都沒跨過，從頭到尾一個事件都不會送。
> 如果 host 端看到的是「連上之後完全沒有品質回報」，先確認韌體版本 ——
> 打 `AT+CONN_QUALITY?`，舊版沒有這個指令，會吐 help 而且不回 `OK` 也不回 `ERROR`。

**重要**：從 `WEAK` 到 `CRITICAL` 最快只有約 100 ms，從 `GOOD` 到 `CRITICAL` 約 300 ms
（階梯每 10 Hz 取樣才降一階）。
藍芽不能等收到 `WEAK` 才開始暖機，來不及；必須常態保持隨時可出聲。
理由與實測見 `MD/uwb_quality_indicator_decision_spec.md`。

### Vendor pass-through

```
+EVENT: VENDOR_CMD:<id>,"<hex>"     收到對面的 vendor 指令
+EVENT: VENDOR_CMD_ACK:<id>         對面確認收到（只有下 "ACK" 才會有）
+EVENT: VENDOR_CMD_FAIL:<id>        重送用完仍未被確認
```

### 媒體鍵（由對面轉來）

兩個方向都會轉：DG 下的鍵在 HS 吐，HS 下的鍵在 DG 吐。

```
+EVENT: PLAY
+EVENT: STOP
+EVENT: NEXT_TRACK
+EVENT: PRE_TRACK
```

**沒有 `+EVENT: VOL=<n>`。** `AT+VOL` 不過線——它設的是 HS 自己的輸出級，
兩端的轉發都明確濾掉它，所以不會有哪一端收到對面的音量。舊版的說明列過這一行，
那是錯的：韌體裡沒有任何路徑會送出它。

---

## 3. 序列埠

每塊板有 **AT** 和**除錯 console** 兩條，落點依板子而定。全部 **115200 8N1**。

| 板子 | AT 指令 | 除錯 console |
|---|---|---|
| **u535 LDO** | **UART4 — PC10 (TX) / PC11 (RX)**，即 ST-Link VCP，插 USB 就有 | LPUART1 — PA3，只發 |
| **u535 SMPS** | **LPUART1 — PA3 (TX) / PA2 (RX)** | **同一條**，見下 |
| **u5a5** | **USART2 — PA2 (TX) / PA3 (RX)**，**expansion 排針**，要外接轉接板 | **USB CDC** — 插著供電的那條線就有 |

u5a5 的 ST-Link VCP 是另一個 UART，**上面什麼都沒有** —— 那是這塊板最先會走錯的地方。

**u5a5 的 console 自 `36847a5` 起走 USB CDC**，不再與 AT 共用 USART2。在那之前預設是
共用的，所以**比這個 commit 早的 binary（含已出貨的 v240 套件）console 仍在 expansion
排針上**，插 USB 是看不到東西的。`-DCONSOLE_ON_CDC=0` 可以編回舊行為。
走線的完整對照見 [console_at_uart_routing.md](console_at_uart_routing.md)。

**SMPS 上 AT 和統計共用一條線。** 那不是疏漏 —— 那塊板只有一個可用的埠，
而把統計靜音會讓板子完全沒有診斷輸出。兩者走**同一個傳送佇列**，
所以**交錯只會發生在整行之間**：

```
[DG] v241_official 12340 fb=1 48kHz 24-bit  tx=600/s idle=0/s ...
+EVENT: LE_UWB_CONNECTED
[DG] v241_official 13340 fb=1 ...
```

不該出現 `[DG] v241_official 1234 fb=+EVENT: LE_` 這種字元中間被切斷的情況。**看到就回報。**

開機第一行（送到 console；SMPS 上就是 AT 那一條，u5a5 上是 USB CDC）：

```
[BOOT] puretone_unidirectional coordinator u535 r1 v2.4.2_rc1 <date> <time>
```

**這行是接電之後幾毫秒就送出的**，terminal 開得晚就會錯過。想看它就先開 terminal 再上電。

---

## ⚠️ rc01 不能和之後的版本混在同一對板子上

線上格式從 2 bytes 變成 5 bytes（帶 vendor 指令時最多 14）。這個改動本身是安全的，
**但 rc01 的接收路徑有一個 bug**：收到比自己長的封包時會漏掉一個接收緩衝區，
每 10 ms 一個，佇列塞滿之後 data connection 永久死掉。
那個修正從 rc02 起才有，**到不了已經交出去的 rc01 binary**。

**兩端要燒同一版。** 混用的症狀是「配對成功、link margin 不再更新、階梯亂跳」，
看起來很像 RF 問題。

---

## 4. 配對與回連

| 情況 | LED |
|---|---|
| 進入配對 | 慢閃 ×2（250 ms） |
| 連線中 | u535：**藍燈恆亮**，斷線（`LE_UWB_DISCONNECTED`）即熄、重連再亮；不再有封包閃爍（`v2.4.1_rc5` 起）<br>u5a5：配對成功後綠燈恆亮 |
| 開機回連中 | **快閃 ×5**（100 ms） |
| 回連逾時 | 單次慢閃（300 ms） |
| I2S 來源（僅 u5a5，`v2.4.2_rc1` 起） | 板內 codec：DG 亮 **LINE IN** 燈、HS 亮 **HP JACK** 燈<br>外部 I2S：亮 **USB** 燈<br>兩者互斥、恆亮，配對/解除配對不影響 |

**按鍵 2 切換內部 / 外部 I2S**（`v2.4.2_rc1` 起，DG 與 HS 都是，僅 u5a5 有 mux）：短按一次切一次，
console 印 `[I2S] mux -> EXT` 或 `[I2S] mux -> ON_BOARD`，效果與 `AT+I2S_MUX` 完全相同。
**每次開機都回到板內 codec**，選擇不存 flash。u535 沒有 mux，I2S 永遠走擴充座。

- 按鍵 2 原本在 DG 上的「手動循環 fallback 階」已移除；台架要釘階請用 `-DFALLBACK_FORCE_MODE=<n>`。
- 按鍵 2 不再點亮對面的 LED_USER_4（`button_state` 欄位保留、固定送 0）。
- 開機時按住按鍵 2 進 certification 選單的行為不變。
- 切到外部 I2S 而擴充座沒有 clock 時聲音會停（SAI 是 slave），切回板內後是否自行恢復**尚待台架確認**。

**第一次要配對**：兩邊都按配對鍵，或兩邊都下 `AT+LE_UWB_PAIR`。
之後**開機會自動回連**，配對結果存在 flash 裡。

**`v2.4.2_rt05` 起不再自動重新配對**，兩個角色都是：回連等不到對方就一直等，對方之後開機仍會連上；沒有紀錄時
開機配對一次（10 s），逾時後要按配對鍵、下 `AT+LE_UWB_PAIR` 或重開機才會再配。兩端要同版，rt03 和 rt05 不能混用。

以下是 `v2.4.1_rc8` 到 `v2.4.2_rt03` 的行為（回連逾時後會自動重新配對）：等 3 s 沒等到對方就拆鏈路進配對
（v2.4.1 是等 8 s 再多等 3 s；2026-12-03 起改成 3 s、不再多等，u5a5 已驗證、u535 待驗證）；
配對視窗 10 s，逾時或解除配對之後每 3 s 再進一次配對，所以裝置是持續可被配對的，
不只一個配對視窗。flash 裡的紀錄不會被這個流程擦掉，只有配對成功才覆寫。
`AT+LE_UWB_DISCONNECT` / `AT+LE_UWB_SHUTDOWN` 之後不再自動配對，到下次 reset 為止。

**所有 preset 都是這個行為**，包含 u535 set-H（set-H 曾短暫改成「每次開機都配對」，已拿掉）。

**由 SoC 啟動（`-DHOST_LINK_CONTROL=1`，預設關）**：開機只送 `BUILD`、`LE_UWB_READY`，radio 與音訊都不啟動，等 SoC 下指令。

| 指令 | 結果 |
|---|---|
| `AT+LE_UWB_CONNECT` | 有紀錄：`LE_UWB_RECONNECTING`，對方出現時 `LE_UWB_CONNECTED`，**沒有逾時**，一直等到 SoC 下別的指令。沒紀錄：立刻 `LE_UWB_CONNECT_FAIL` |
| `AT+LE_UWB_PAIR` | 配對一次，`LE_UWB_PAIRED` 或 `LE_UWB_PAIR_FAIL`，不自動重試 |
| `AT+LE_UWB_DISCONNECT` | 拆鏈路、保留紀錄、回到等待 |

這個模式下沒有任何自動行為（不回連、不重配）；配對鍵仍有效。`AT+LE_UWB_SHUTDOWN` 之後再下
`AT+LE_UWB_CONNECT` 會先 reset 模組（radio 斷電後只有 reset 能重新上電），等 `LE_UWB_READY` 再下一次。
此模式僅編譯通過、**尚未上板驗證**。

兩件事要注意：**兩端必須同版**（rc7 以前是「逾時就一直等」，一邊 rc7 一邊 rc8 會永遠對不上）；
以及它會跟**附近任何在配對模式的 unidir 裝置**配上，現場有兩套時先確認只有一對在配對。

---

## 5. 要重新配對 —— 三條路

**配對紀錄存在 flash，重開機不會清掉。這是刻意的**，也是自動回連能運作的原因。
所以「重開機再配對一次」**沒有用** —— 它會直接回連到原本那台。

| 方式 | 效果 |
|---|---|
| **按配對鍵**（配對狀態下按一下） | **擦掉紀錄**，下次開機回到配對模式。發 `+EVENT: LE_UWB_UNPAIRED` |
| **`AT+LE_UWB_PAIR`** | 立刻進配對。舊紀錄保留到新配對成功才被覆寫。**沒有配對鍵的板子用這個** |
| **flash 全擦除**（chip erase） | 回到出廠狀態 |

**全擦除要用 chip erase，不能只擦 application 區**：紀錄放在 flash 最後一頁，
不在程式碼那一段裡，只重燒 firmware 不會動到它。

**換對板子測之前務必先擦掉。** 兩台各自記得舊夥伴的板子湊在一起，
症狀是「配對成功但沒聲音」或「一直在回連」，而那看起來很像 RF 問題。

---

## 6. 一行 log 怎麼讀

```
[HS] v241_official 55493 fb=4 24kHz ADPCM   rx=600/s rej=0/s miss=3106/s fill=16% lm=170
[DG] v241_official 55493 fb=4 24kHz ADPCM   tx=600/s idle=1187/s cca_fail=0/s tx_drop=0/s
```

`55493` 是開機毫秒數。`fb=` 是目前階數：

| fb | 模式 |
|---|---|
| 1 | 48 kHz 24-bit ← **開機從這裡開始** |
| 2 | 48 kHz 16-bit |
| 3 | 48 kHz ADPCM |
| 4 | 24 kHz ADPCM stereo ← 最底階 |

要看的欄位：**HS 的 `rx=`** 和 **DG 的 `tx=`**。兩個接近就是鏈路正常。

`miss=` 在 fb=3 或 4 會偏高，因為 DG 有很多空的 timeslot 也被算成 miss
（DG 的 `idle=` 就是那些）。**只在 `idle=0` 的階數（fb 1 和 2）拿 miss 來算到達率**，
其他階只能拿來比較相對值。

雙 radio 的 HS 會在同一行尾端多帶 `tim4:` 的排程器狀態，單 radio 沒有。

---

## 7. 測 audio 時最需要注意的三件事

### 7.1 掉到 24 kHz 之後回升很慢，是預期行為，不是故障

階梯因為鏈路變差掉到 fb=4 之後**會**爬回來，但爬得慢：每升一階都要 HS 回報的 link margin
與 CCA 失敗率**兩個條件同時連續**達標，任一次取樣不合格就歸零重數。
4→3 要 link margin 連續 3 s 且 CCA 連續 15 s 乾淨；3→2 要 2 s 且 10 s；2→1 要 4 s 且 30 s。
鏈路完全乾淨時從 fb=4 回到 fb=1 也要將近一分鐘；鏈路在邊緣就會一直待在低階。

這是刻意的：掉到底的鏈路若急著往上爬，爬上去、失敗、再掉下來的震盪比多待幾十秒在 24 kHz
更難聽；4→3 特別慢是因為 fb=3 與 fb=4 之間切換重取樣器會有一聲 pop。

**「一直停在 24 kHz」不要當成 bug 回報**，除非 `lm=` 一直很高、`cca_fail=0/s` 持續超過一分鐘
還沒升階。舊版說明寫「掉到底就釘住、印 `[FB] stepped down to the bottom rung; pinned`」，
那是 rc2 之前釘底開著時的行為，現在不釘底、也不印那行。

### 7.2 重開機不會把階梯拖下去

**任一邊單獨重開機，另一邊的階數應該不動。**
如果看到「HS 重開之後 DG 就掉到 fb=4」，那是 bug，請回報。

### 7.3 遮擋測試要看的是「有沒有斷音」

不是看 fb 掉到幾階 —— **掉階正是它該做的事**。
掉階但聲音連續 = 正常運作；聲音斷掉才是問題。

回報時請一起附上**斷音當下前後幾行 log**，`fb=`、`rx=`/`tx=`、`lm=` 都要。

---

## 8. 已知限制

| 項目 | 狀況 |
|---|---|
| **96 kHz** | **關閉**。這條線上 96 kHz 會斷音，原因未明。不要嘗試打開 |
| **媒體鍵沒有執行確認** | `AT+PLAY` / `STOP` / `NEXT_TRACK` / `PRE_TRACK` 回 `OK` **只代表「已排入下一個封包」**，不代表對面收到或執行了。它們是 edge 觸發、無序號、無重送，所以沒有東西可以確認。PRD 已明確說明模組不提供這層確認。**要可靠的東西請走 `AT+VENDOR_CMD` 的 ACK 模式** |
| **解除配對** | 沒有 AT 指令會擦掉紀錄。見 §5 |
| **set-H 的 u535 隨機突發雜音** | H 客戶 set-H（HS 端 1595 當 I2S master）回報播放中隨機出現持續雜音，暫停後恢復。調查中：我們的無線掉包、緩衝、CDC、SAI 時序、MCLK 打架、溫度都已排除，線上 I2S 錄到的是乾淨音訊，證據指向 1595 接收端。rc8 的 set-H 改用重取樣 CDC 並不輸出 MCLK（見下），雜音問題本身未結案 |
| **臨界距離走回時 UWB 斷開重連** | 走到剛好會掉階的距離再走回來，HS 可能送出 `LE_UWB_DISCONNECTED` 再 `CONNECTED`，音訊其實沒斷。已定位到無線核心停止排程 DG 的 data 連線，在 SPARK 的 prebuilt 內，已交 HQ。host 照「快切慢回」規則處理即可 |
| **連續運轉約 2 小時後 radio 停住** | 少數情況下放著跑約 110 分鐘後無線核心卡住、自動復原無效，需重開機。已記錄，未修 |
| **set-H 的重取樣 CDC**（rc8 起） | set-H 的 HS 是 I2S slave，時脈來自 host 自己的晶振，PLL 微調碰不到，所以 rc8 起改用重取樣補漂移（`HS_CDC_RESAMPLE=1`），並讓兩端的 MCLK 腳位保持高阻（`SAI_SLAVE_MCLK_OUT=0`）。兩個已知現象，不影響聲音：補/丟樣本的計數交替較頻繁；首次播放佇列會先塞到接近滿再回落。只有 set-H 的映像有這兩項，u5a5 與其他 u535 不變 |
| **set-H 映像沒有 console** | set-H 的兩個 preset 帶 `CONSOLE_SILENT=1`：沒有 `[BOOT]` 橫幅、沒有 `[DG]`/`[HS]` 統計行、沒有錯誤追蹤，因為 u535 的 console 與 AT 共用同一個 UART，統計行會干擾 host。辨識映像用 `AT+VER` / `AT+FW_VERSION?` 與 `+EVENT: BUILD`。u5a5 與其他 u535 映像不受影響 |
| **開機回連逾時後不自動配對（`v2.4.2_rt05` 起）** | 見 §4。以下是之前的版本：rc7 是 10 s 且逾時後只等不配對；rc8 / v2.4.1 是 8 s 再 3 s 才進配對；2026-12-03 起是 3 s 直接進配對，見 §4。rc7 與 rc8 以後不能混用 |
| **u5a5 的 console** | **預設走 USB CDC**（`36847a5` 起），插著供電的 USB 就看得到。更早的 binary 是跟 AT 共用 USART2 expansion 排針。`-DCONSOLE_ON_CDC=0` 可編回去。見 [console_at_uart_routing.md](console_at_uart_routing.md) |

各板子還有什麼驗過、什麼沒驗過，看 `MANIFEST.md`。

---

## 9. 回報什麼

1. 板子和**開機那行**
2. 單 radio 還是雙 radio
3. 症狀：**斷音** / 沒聲音 / 配對不上 / 回連不上 / AT 沒回應
4. 斷音前後幾行 log，以及當下的 AT 往來
5. 距離、有沒有遮擋（人體、金屬）
6. 這對板子測之前**有沒有做過 flash 全擦除**
