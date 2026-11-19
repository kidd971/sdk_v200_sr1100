# v2.4.1 rc 版本紀錄

`bin/` 各包的 MANIFEST 不寫客戶名；「對象」是從硬體組態反推：Oneodio = u535 雙 radio HS、HS 當 I2S
master、LDO/SMPS；H（Horn）= u5a5（rjf/ljf/std）+ u535 SMPS 兩端 I2S slave、STD（set-H）。
rc3–rc5 沒有 tag，只有 MANIFEST 記 commit；rc6 起在 `rel/v2.4.1` 打 tag `v2.4.1_rcN`；正式版 tag `v2.4.1`。
出新版時在最下面接一列。

## 各版改動

| 版本 | 日期 | 切版 commit | 改動 |
|---|---|---|---|
| rc2 | 09-03（包 09-17 自 `e73585f`） | `6ba35b9` | `AT+I2S_MUX` 接上（`cd1ae4e`）；`FW_VERSION_RELEASE` 正確轉給編譯器（`bc1533f`）；u5a5 console 預設 USB CDC（`36847a5`）；`FALLBACK_FORCE_MODE` 旋鈕（`40d5afe`）；品質由階數決定、連上約 2 s 主動送 `LE_UWB_QUALITY`、新增 `AT+CONN_QUALITY?`、`AT+CONN_LM?` 回真實 dB（`c057a45` `45038ed`）；階梯不再鎖底階（`5833661`）；媒體鍵 HS→DG（`f007628`） |
| rc3 | 09-17 | `cb84353` | 同 rc2 程式碼。修正 rc2 包 u5a5 誤標 `v2.4.1.1_r1`；從此出包前必讀回版本字串。u5a5 rjf 實機驗證音訊、媒體鍵、品質事件 |
| rc4 | 09-23 | `305de24` | 品質等級上移一階：0–2 GOOD、3 WEAK、4 CRITICAL（`81fb834`）；變好立即回報（`732fba5`）。Host 規則：CRITICAL 切藍牙，WEAK/GOOD 才切回，`CONNECTED` 不是切回訊號 |
| rc5 | 09-24 | `002bc38` | u535 藍燈連線恆亮（`d173e27`）；脈衝數旋鈕（`04f221d`）；u5a5 單 radio 改 ISI 2（`48f6428`，與 u535 不互通）。只出 u535 功率 A/B 包 |
| rc6 | 09-29 | `e736eb0` | u5a5 改回 ISI 1（ISI 2 在 10 cm 即 20–40% 重送，非退化）；EXT 後 disconnect 不再當機（`635fa0f`）；`TX_PULSE_WIDTH_MAX` 預設 0（`78b3ecd`）；`SWC_TIMESLOT_US` 旋鈕（`f676671`）。rc6 u5a5 不能連 rc5 u5a5 |
| rc7 | 10-13 | `4d19e55` | 射頻/功率/ISI/階梯/配對不變。新增 u535 SMPS set-H preset 單/雙 radio（`e58cab5` `452d377`）、u5a5 std preset（`0ad0998`）、`CONSOLE_SILENT`（`e7976df`）；統計行加 `dtx/dack/dslot/dcca/dfull` 與 `dgap=`（`d8ad5e0`）；預設關閉：認證模式、FB4 功率表、`DG_DATA_FIRST`；`make_release.py` 建包 |
| rc8 | 11-17（包 11-17 自 `a05022e`，cert 11-18 自 `bac219d`） | `c60ceb2` | 回連逾時 10→8 s（`a8f1180`）；回連失敗／未配對時自動進配對，`BOOT_RECONNECT_REPAIR_MS` 0→3000 兩端程式碼預設（`a05022e`，**rc7 與 rc8 不互通**）；set-H 兩個 preset 帶軟體 CDC `HS_CDC_RESAMPLE=1` 與 `SAI_SLAVE_MCLK_OUT=0`（自 `fix/hs-slave-cdc` 只挑 `6a800cc` `efeffc7`）；u5a5 ISI 2 兩個 preset 隱藏；`make_release.py` 改 `<family>-DG/-SR_HS/-DR_HS` 命名、只出 preset 自己的角色、cert 映像進 `cert/`；六個隱藏 cert preset；readme 到 rc8、角色極性修正、已知限制 §8 |
| official | 11-19 | `da8c0fb` | **程式碼與 rc8 相同**，只有 `FW_VERSION_RELEASE` `_rc8`→`_official`（`fw_version.h` 註解改成「`_rcN` 或 `_official`」）。客戶跑 rc8 一天未回報問題即出。readme §7.1 改成階 4 回升條件（之前仍寫釘底）、版本範例改 official；tag `v2.4.1` |

## 各包對象

| 套件（`bin/`） | 日期 | 來源 | 對象 |
|---|---|---|---|
| `old/v2.4.1_rc2`、`rc2_mode1_pinned` | 09-17 | `e73585f` | 兩邊（u5a5 + u535 LDO/SMPS） |
| `old/v2.4.1_rc2_u5a5_i2s` | 09-08 | ~`6ba35b9` | H（u5a5 ljf，版本字串誤標） |
| `old/v2.4.1_rc3`、`rc4`、`Puretone_gen2_v2.4.1_rc6` | 09-17 / 09-23 / 09-29 | `cb84353` / `732fba5` / `e736eb0` | H（u5a5 三格式） |
| `old/v2.4.1_rc5_u535_power_ab`、`rc5_power_max*` | 09-24 | `002bc38` | **Oneodio 最新**（u535 LDO/SMPS 雙 radio HS，A 參考 / B 最大功率） |
| `Puretone_gen2_v2.4.1_rc7` | 10-13 | `452d377` | H，第一包含 u535 set-H |
| `Puretone_gen2_v2.4.1_rc7_off_dbg_msg` | 10-14 | `0ad0998` | **H 最新正式包**（加 u5a5 std，u535 console 關） |
| `rc7_off_dbg_msg_no96k` | 10-20 | `e4420cc` | H；按鍵 2 跳 96k，後決定不改，作廢 |
| `rc7_hscdc*`、`rc7_nomclk*`、`rc7_sairx` | 10-21 ~ 10-27 | `fix/hs-slave-cdc` `e2735f9`~`a9c322c` | H 雜音診斷包，非正式版；最新 `rc7_sairx` |
| `rc7_mode1_pinned_dualradio` | 10-29 | `c76fe48` | Oneodio 組態的延遲量測版，不可出貨 |
| `Puretone_gen2_v2.4.1_rc8` | 11-17 / 11-18 | `a05022e`（cert `bac219d`） | **H 最新**：u5a5 rjf SR、u535 SMPS set-H DG + SR_HS + DR_HS、u535 LDO DG + DR_HS（LDO 只建；LDO HS 板雜音另記）；`cert/` 四顆 u535 set-H 認證映像。客戶跑一天未回報問題，11-19 出 official |
| `Puretone_gen2_v2.4.1_official` | 11-19 | `da8c0fb` | **H 正式版**：內容與 rc8 包一樣（u5a5 rjf SR、u535 SMPS set-H DG + SR_HS + DR_HS、u535 LDO DG + DR_HS、`cert/` 四顆），只差版號字串 |
| `rc4_pwrmax*`、`rc5_u535ldo_single_r1`、`old/NG/v241rc6_fb4pwr*`、`v241cert_u5a5`、`diag_sr1120_wake` | — | — | 實驗室 / 認證 / porting 診斷，不屬客戶 |

Oneodio 目前實際在跑的是 headset 線 v2.3.1（`rel/v231-oneodio-pa`，`D:\woneodio`），不在這條線上。
H 雜音調查的狀態與結論見 memory `customer-h-slave-hs-cdc`；正式版範圍（不合併 `fix/hs-slave-cdc`）見 `v241-official-scope`。
