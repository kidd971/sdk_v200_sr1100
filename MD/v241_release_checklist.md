# v2.4.1 正式版 —— 工作清單與測試計畫

> 建立於 2026-11-12。基準 `rel/v2.4.1`（rc7 `4d19e55` + 之後 8 個 commit）。
> 範圍決定（2026-11-02）：**只出 `rel/v2.4.1` 現有內容**。`exp/v241-hq-range`、`fix/hs-slave-cdc`、
> `investigate/u535-96k` 三條分支都不合，正式版之後再做。11-12 例外：`fix/hs-slave-cdc` 裡跟產品有關的
> 兩個 commit（軟體 CDC、MCLK 旋鈕）cherry-pick 進來，只對 set-H 生效，見 §0。
> 相關：[unidir_audio_test_readme.md](unidir_audio_test_readme.md)（測試步驟的細節在那裡）、
> [v241_release_history.md](v241_release_history.md)（rc2–rc7 每版改了什麼、每包給了誰）、
> [customer-h 出貨範圍 → `script/make_release.py` 檔頭]、[console_at_uart_routing.md](console_at_uart_routing.md)。

---

## 0. 已定的事

| 項目 | 決定 | 日期 |
|---|---|---|
| 程式碼範圍 | `rel/v2.4.1` 現狀，不合任何調查分支 | 2026-11-02 |
| u5a5 端 I2S 格式 | **rjf**（`unidir-u5a5-rjf-single-radio-isi1`） | 2026-11-12 |
| u5a5 std | 也進包（`unidir-u5a5-std-single-radio-isi1`，`0ad0998`，rc7 tag 之後加的；已隨 `rc7_off_dbg_msg` 包交給 H，見 [v241_release_history.md](v241_release_history.md)） | 2026-11-12 |
| u535 | SMPS set-H，SR（DG+HS）與 DR（HS） | 2026-10-13 |
| u535 LDO、Oneodio 的 SMPS 三個 | **只建不驗**（preset 可見、進 build-all；MANIFEST 寫 builds, not run on hardware since rc5）。Oneodio 要新版時再驗 | 2026-11-13 |
| ISI | 單 radio 也維持 **ISI 1**（決定 A）。ISI 2 配方（24k 底階 + ISI 2 + 40 ms）近端不斷音但常駐階 4，與 rc4 的品質事件對策（階 4 = CRITICAL → H 的 host 切藍牙）衝突；兩個 ISI 2 preset 藏起來當對照臂 | 2026-11-13 |
| 回連逾時 8 s | `a8f1180` 留在 rel，進 official | 2026-11-17 |
| 回連失敗自動配對 | **全部打開，從程式碼設**：`BOOT_RECONNECT_REPAIR_MS` 在 coord.c 與 node.c 的預設改 3000，不走 preset（`da1bc4d` 那種每個 preset 設的做法已 revert）。要關就把兩處改回 0。後果：rc7 與 rc8 不能混用；會跟附近任何配對中的 unidir 配上 | 2026-11-17 |
| set-H 的 CDC 與 MCLK | 從 `fix/hs-slave-cdc` **只 cherry-pick 兩個 commit**：軟體 CDC（`e2735f9` → `6a800cc`）與 MCLK 旋鈕（`3269047` → `efeffc7`）。兩個 set-H preset 明寫 `HS_CDC_RESAMPLE=1`、`SAI_SLAVE_MCLK_OUT=0`，其他 preset 不帶、行為不變 | 2026-11-12 |
| 版本字串 | 先 `v2.4.1_rc8` 驗完，最後改 `v2.4.1_official` 重編出正式包，見 §1 | 2026-11-12 |

## 1. 版本字串：rc8 → official

**完成 2026-11-19**：客戶跑 rc8 一天沒有回報問題，`da8c0fb`（`[ver] cut v2.4.1_official`）只改
`fw_version.h`，重跑 §3 出 `bin/Puretone_gen2_v2.4.1_official/`（五個產品 preset + `cert/` 四顆），
十一顆映像都讀回 `v2.4.1_official`，無殘留 `rc8` 字串。tag `v2.4.1`。

決定（2026-11-12）：先以 `v2.4.1_rc8` 建包、跑完 §4–§5；全部通過後把 `FW_VERSION_RELEASE` 改成
`"_official"`，**同一個 commit 的程式碼**只改版號重編，出 `bin/Puretone_gen2_v2.4.1_official/`，tag `v2.4.1`。

* `make_release.py official ...` 直接可用：它補底線後得 `_official`，映像讀回 `v2.4.1_official`，
  compact 形式 `v241official`。
* `fw_version.h` 的註解寫「Always `_rcN`」（2026-09-17 的政策），改版號那個 commit順手把註解改成
  「`_rcN` 或 `_official`」，不然下一個人會以為 `_official` 是誤植。
* rc8 與 official 之間除了版號**不准有任何程式碼差異**；有就回到 rc9 重驗。

## 2. 工作清單（依序）

| # | 工作 | 落點 | 備註 |
|---|---|---|---|
| 1 | 切到 `rel/v2.4.1` | `D:\w2401` | 它目前沒掛在任何 worktree。先把 `diag/sr1120-wake` 上未提交的 u5a5 validator preset commit 掉，再 checkout；用同一棵樹省得新樹裝 pixi |
| 2 | 版號 | `app/common/fw_version/fw_version.h` | `FW_VERSION_RELEASE` 預設 `"_rc8"`；commit `[ver] cut v2.4.1_rc8` |
| 3 | readme 版本 | `MD/unidir_audio_test_readme.md` | 標題、`AT+VER` / `AT+FW_VERSION?` / `AT+MODULE_INFO?` / `+EVENT: BUILD` / `[BOOT]` / 統計行範例，從 rc6 改到 rc8 |
| 4 | readme 極性 | 同上 | `AT+LE_UWB_GET_ROLE?` 的 NODE/COORDINATOR 對應寫反了，以 `AT+HELP` 文字為準改正 |
| 5 | readme 已知限制 §8 | 同上 | 加：(a) set-H 隨機突發雜音，調查中，證據指向 1595 接收端；(b) 臨界距離走回時 UWB 斷開重連，定位到 SWC 內部 data 連線停排程，已交 HQ；(c) 連續運轉約 2 小時後 radio stall，需重開；(d) set-H 軟體 CDC 的兩個已知現象：補/丟交替較頻繁、首次播放佇列會先塞到 92/93 再回落，皆不影響聲音但統計行看得到。96k 那條已有 |
| 6 | 建包 | `script/make_release.py` | 指令見 §3。乾淨樹，腳本拒絕 dirty |
| 7 | MANIFEST Verified | `bin/Puretone_gen2_v2.4.1_rc8/MANIFEST.md` | 腳本刻意留空，**手寫**日期、板子、跑過的項目（§4 的表直接抄） |
| 8 | official | `fw_version.h` | §4 全過後 `FW_VERSION_RELEASE` 改 `"_official"`，commit `[ver] cut v2.4.1_official`，重跑 §3 的指令（`rc8` 換 `official`），每塊板燒一次確認 `AT+VER` 讀到 `v2.4.1_official`、能配對出聲 |
| 8a | tag | | `v2.4.1_rc8` 指 rc8 commit；annotated tag `v2.4.1` 指 official commit，訊息照 `git show v2.4.0` 的格式：驗了什麼、沒驗什麼、已知限制 |
| 9 | 推送 | | push 分支與兩個 tag；HQ GitLab 只推 unidirectional |
| 10 | 版本紀錄 | `MD/v241_release_history.md` | 兩張表各接一列：rc8 改動、rc8 包的對象 |

## 3. 建包指令

```
./.pixi/bin/pixi.exe run python script/make_release.py rc8 --name H \
    unidir-u5a5-rjf-single-radio-isi1 \
    unidir-u5a5-std-single-radio-isi1 \
    unidir-u535-smps-slave-std-SR-set-H \
    unidir-u535-smps-slave-std-DR-set-H
```

* 每個 preset 自己一個新 build 目錄，每個映像讀回 `+FW_VERSION:` 比對，MANIFEST 記 commit。
* set-H 兩個 preset 已帶 `CONSOLE_SILENT=1`，不要再加 `-D`；腳本也不接受額外 `-D`，這是刻意的。
* 輸出 `bin/Puretone_gen2_v2.4.1_rc8/`，每塊板一個平的子目錄 `u5a5/`、`u535_smps/`、`u535_ldo/`。
  檔名是 `<family>-DG.bin` / `-SR_HS.bin` / `-DR_HS.bin`（`807a0eb` 起），family 是 preset 名去掉角色與 radio 數：
  `unidir-u535-ldo-DG.bin`、`unidir-u535-ldo-DR_HS.bin`、`unidir-u5a5-rjf-isi1-SR_HS.bin`。
  名字帶 `DG` 的 preset 只出 DG、帶 `HS` 的只出 HS；u535 DG preset 順便編出的 node 是 I2S-slave HS，**不進包**。
* 包好後再 `grep` 一次每個 `.bin` 的 `+FW_VERSION: `，不要信腳本一次。

**認證映像（2026-11-18 加）**：同一支腳本，落在產品包裡的 `cert/` 子目錄、平放、自己一份 MANIFEST；只出 u535（決定 2026-11-18，u5a5 不需要）：

```
./.pixi/bin/pixi.exe run python script/make_release.py rc8 --name H-cert     unidir-u535-smps-slave-std-set-H-cert-DG unidir-u535-smps-slave-std-set-H-cert-HS     unidir-u535-smps-slave-std-set-H-cert-HS-r2 unidir-u535-smps-slave-std-set-H-cert-DR-HS
```

* 輸出 `bin/Puretone_gen2_v2.4.1_rc8/cert/`（平放，`cert/MANIFEST.md` 是它自己的，產品包的 MANIFEST 與手寫的 Verified 不動），
  檔名 `<family>-cert-DG.bin` / `-cert-SR_HS.bin` / `-cert-r2-SR_HS.bin` / `-cert-DR_HS.bin`。
  cert preset 都是隱藏的（u5a5 的兩個也留著，要時加進指令即可），腳本只認名字帶 `cert` token 的，透過可見的母 preset 配置。
* DG 是認證模式 2（48k/24，出貨天花板）加 `FALLBACK_FORCE_MODE=1` 釘階；HS 是模式 5（只有 data 連線，每 10 ms 一包 5 bytes）。
  `-r2` 是單 radio 綁到實體 radio 2 的 HS，給雙 radio 板量第二顆用（headset 線 cert-hs-radio2 的作法）。
  `-DR_HS` 是雙 radio 兩顆一起開的出貨狀態，**認證模式下沒試過**，給要量產品狀態的實驗室；每顆 radio 分開量以 SR/r2 兩顆為準。
* 認證模式：位址寫死（PAN 0xABC、DG 0x1、HS 0x2）、跳過配對/flash/回連/AT/按鍵，SWC 最大功率、模擬 ACK，單機就打。
  schedule、連線、調變、FEC 跟產品一樣。RGB 閃表示主迴圈活著（DG 綠、HS 藍）。
* **set-H 的 DG 是 I2S slave**：沒有外部 I2S master（1595）就沒有 audio 包，空中只剩 data。認證要在產品上做，不是裸板。
* 腳本拒絕 cert 與產品 preset 同一次跑；cert 以外的 preset 帶 `CERTIF_FORCE_MODE` / `FALLBACK_FORCE_MODE` / `SWC_SINGLE_RADIO_ID` 照舊拒絕。

## 4. 測試矩陣

| 組合 | 映像 | 深度 | 為什麼 |
|---|---|---|---|
| **u5a5 rjf DG + u5a5 rjf HS** | `unidir-u5a5-rjf-single-radio-isi1` 兩端 | **完整**（§5 全部） | 唯一能聽聲音的台架（MAX98091） |
| u5a5 std DG + u5a5 std HS | `unidir-u5a5-std-single-radio-isi1` 兩端 | 開機、配對、出聲、階梯一次 | 格式只影響本地 I2S，鏈路與 rjf 同一份碼；交過 H 一包（`rc7_off_dbg_msg`）但沒有 tag、沒在我們台架驗過 |
| u535 SMPS DG + u535 SMPS HS（單 radio） | `SR-set-H` 的 DG 與 HS | 鏈路層（§5.1–5.2、5.4–5.5） | 兩端都是 I2S slave，台架沒有 1595 當 master，**音訊路徑驗不到** |
| u535 SMPS DG + u535 SMPS 雙 radio HS | `SR-set-H` DG + `DR-set-H` HS | 同上，加確認雙 radio 連得上 | |

需要的板子：u5a5 ×2、u535 SMPS 單 radio ×2、u535 SMPS 雙 radio ×1、u5a5 的音源與耳機。
u535 LDO 不用。

**set-H 的兩個台架限制，MANIFEST 要寫明：**

1. 音訊未在我們這裡驗證，驗證在客戶端（1595 當 master）。
2. `CONSOLE_SILENT=1` 把開機橫幅、統計行、錯誤追蹤都關了。辨識映像只能靠 `AT+VER` /
   `AT+FW_VERSION?` 與 `+EVENT: BUILD`，沒有 `[BOOT]` 行。
3. `SAI_SLAVE_MCLK_OUT=0`：台架上用萬用表或示波器量 PB8，開機後應為高阻（不是 12.288 MHz）。這是 set-H 在我們這裡唯一能驗的 I2S 項目。
4. `HS_CDC_RESAMPLE=1`：沒有外部 master 就沒有漂移可補，台架驗不到；客戶端 rc7_hscdc 包的 log 已看到它在工作（淨漂移 1–2 ppm、uf/of 不增）。MANIFEST 寫「客戶端驗證」。

## 5. 測試項目（u5a5 rjf 跑全部；其他組合照 §4 的深度挑）

每項的操作細節與預期字串在 readme，這裡只列項目與判準。

### 5.1 映像辨識
* u5a5：開機橫幅印 role、`BOARD_NAME`、`RADIO_TAG`、`v2.4.1_rc8`、`__DATE__`。
* 全部：`AT+VER`、`AT+FW_VERSION?`、`AT+MODULE_INFO?`、`+EVENT: BUILD` 都是 `v2.4.1_rc8`。
* 判準：四處版本一致，而且 DG 印 COORDINATOR、HS 印 NODE。

### 5.2 配對與回連
* mass-erase 後開機 → 進配對 → 配對成功。
* 按鍵（配對中長按）解除配對 → 下次開機是配對不是回連。
* 回連兩種順序：DG 先開 / HS 先開，各自 10 s 內回來。
* IDLE 路徑（rc8 起）：一端單獨開機，8 s 等不到對方、再過 3 s 自動進配對；對方開機後也一樣
  逾時進配對，兩端配上。這條路徑**有** PAIR 事件是預期的（rc7 以前是只等不配對）。
* 判準：`+EVENT:` 序列與 readme §4、§5 一致；回連成功的路徑沒有 PAIR 事件。

### 5.3 音訊與階梯（u5a5 才做得到）
* 放音樂，連上後停在第 1 階（48k/24-bit），`AT+LE_UWB_GET_QUALITY?` 回 GOOD。
* 遮擋（身體擋住、走遠）掉到第 4 階，`+EVENT: LE_UWB_QUALITY` 依階數 WEAK → CRITICAL。
* 放開後爬回第 1 階，不是一步跳回（SETTLE 2 s）。
* 判準：readme §7.3，看**有沒有斷音**，不是看階數。停在第 4 階不算失敗（§7.1）。
* 走回來的那段特別聽：臨界距離往回走會不會 `LE_UWB_DISCONNECTED` 再 `CONNECTED`。會的話記下距離與板子，這是已知限制 (b)，不擋，但要記進 MANIFEST。

### 5.4 AT
* `AT+HELP` 列 22 條。
* 媒體鍵 `AT+PLAY` / `STOP` / `NEXT_TRACK` / `PRE_TRACK` 兩個方向都到對面，而且**不會**彈回來（10 ms 一次的回音是這裡最容易壞的地方）。
* `AT+VOL` 在 HS 生效，DG 回 OK 不動作（設計如此）。
* `AT+LE_UWB_DISCONNECT` → `LE_UWB_DISCONNECTED`，紀錄仍在，`AT+LE_UWB_CONNECT` 走重開回連。
* 斷線 debounce：拔 HS 電源，DG 在約 600 ms（200 + 400）後才出 `LE_UWB_DISCONNECTED`，不會抖。
* 兩支腳本，**都在放音樂的狀態下跑**：

```
python script/vendor_cmd_test.py --tx COMx --rx COMy --rate 1      # 診斷條件，看掉/重複/亂序
python script/vendor_cmd_test.py --tx COMx --rx COMy --ack
python tools/at_rx_stress.py --port COMx                           # UWB 空閒一次
python tools/at_rx_stress.py --port COMx                           # 連線 + 音樂再一次，比 delta
```

* 判準：vendor_cmd 零掉、零重複、零亂序；at_rx_stress 兩次的差是 RX 路徑的 pass/fail。

### 5.5 認證映像（上板只驗「活著、在打」）
* 每顆 cert 映像單獨開機：RGB 以 250 ms 翻轉（DG 綠、HS 藍），不需要對端。
* set-H 四顆沒有 console，只看 LED；有頻譜儀的話看 UWB 頻段有能量。（u5a5 cert 映像若有建，統計行會多 `Cert. Mode: 2` / `5`。）
* 判準：四顆都會閃、都有發射（`-DR_HS` 不閃或不打就記下來，改用 SR/r2 兩顆）。功率與頻譜由實驗室量，這裡不量。

### 5.6 Soak
* 一對 u5a5 放音樂連續跑 ≥ 2 小時，最好過夜；radio stall 已知大約 113 分鐘出現。
* 判準：出現就記時間與現象進 MANIFEST，列已知限制 (c)。這條不擋正式版，但要有數字。

## 6. MANIFEST「Verified」範本

```
## Verified

| 日期 | 組合 | 映像 | 項目 | 結果 |
|---|---|---|---|---|
| 2026-11-xx | u5a5 rjf DG + HS | unidir-u5a5-rjf-isi1-DG/-SR_HS.bin | §5.1–5.5 全部 | 過 / 第 x 項備註 |
| 2026-11-xx | u5a5 std DG + HS | unidir-u5a5-std-isi1-DG/-SR_HS.bin | §5.1、5.2、5.3 一次 | |
| 2026-11-xx | u535 SMPS SR DG + HS | unidir-u535-smps-slave-std-set-H-DG/-SR_HS.bin | §5.1、5.2、5.4 | 音訊未驗（無 I2S master） |
| 2026-11-xx | u535 SMPS SR DG + DR HS | unidir-u535-smps-slave-std-set-H-DR_HS.bin |
| 2026-11-17 | u535 LDO DG + DR HS | unidir-u535-ldo-DG/-DR_HS.bin | §5.1、5.2、5.4 | DG 輸出正常；**LDO HS 板雜音很大，判定板子問題，先記錄不 debug**（2026-11-17 決定）。回頭查時先用第一版 rc8（`807a0eb`）對照，再換板 | §5.1、5.2、5.4 | 同上 |

未驗：set-H 音訊路徑（客戶端 1595 當 master，台架沒有）；u535 LDO（不在範圍）；近端遮擋在 u535（無設施）。
```

## 7. 估時

| 工作 | 工作天 |
|---|---|
| §2 的 1–5（切分支、版號、readme） | 0.5 |
| §2 的 6–7（建包、讀回、MANIFEST） | 0.5 |
| §4 四個組合上機 | 1，soak 另算（過夜） |
| tag、推送 | 0.5 |

合計約 2 個工作天，加一晚 soak。若要先給客戶跑一週再補 `v2.4.1` tag，日曆時間約 2 週。

## 8. 正式版之後再做（不要混進這次）

* `fix/hs-slave-cdc` 剩下的部分：`SAI_ERR_LOG`、`SAI_ERR_LED`、HS 精簡統計行。都是診斷用。軟體 CDC 的補/丟交替與首播佇列 92/93 若要調，在正式版之後另開。
* `exp/v241-hq-range`：190 µs timeslot 預設、`NODE_FAST_SYNC`。實驗，要先有結論。
* `investigate/u535-96k`：preset 改名合併。會改到客戶文件與 `make_release.py` 的 preset 名。
* 走回斷線的 `DG_DATA_FIRST` 繞道 A/B（未 commit）。
* **階 4 回升太慢**（2026-11-18 上板觀察，決定先記錄、正式版之後調）。rc8 釘底已關（`FALLBACK_PIN_AT_BOTTOM=0`），
  階梯會從第 4 階爬回，但條件是 HS 回報的 link margin 與 CCA 失敗率**兩個同時連續**達標，任一取樣不合格就歸零重數：
  4→3 要 lm ≥ 50 連續 3 s 且 CCA 好 15 s；3→2 lm ≥ 60 / 2 s、CCA 10 s；2→1 lm ≥ 60 / 4 s、CCA 30 s
  （`puretone_unidirectional_coord.c` 的 `mode_cfg.cca_good_time_sec` / `link_margin_good_time_sec`，
  hysteresis 20 在 `sac_fallback.c` 預設）。乾淨鏈路 4 回 1 也要近一分鐘。要調的是這幾個秒數，4→3 的 15 s 是刻意最慢
  （3/4 之間換 resampler 有 pop，見該段註解），縮短前先聽震盪。
* ~~readme §7.1 仍寫「掉到 fb=4 就釘住」~~ 已於 2026-11-19 改成上面的回升條件（純文件，official 之前）。
