# Update — the 96 kHz park follows the u535 dual-radio *node*, and it hits seconds after sync

Follow-up to `dualradio_fb0_park_HQ_followup.md` (which follows `dualradio_resync_HQ_report.md`).
Read those first; this one only adds a bench matrix and one observation that does not fit the
hypothesis in §4 of the follow-up. **Draft for review — not sent.**

**Short version:** with the fallback open to mode 0 we ran five DG/HS pairings. Four were fine.
The fifth, a **U5A5 coordinator with a U535 dual-radio node**, parks 2–3 s after connecting, with
the same signature as before. The same node is fine at 48 kHz. That pairing is **mixed-MCU**, which
the "same-MCU-only" hypothesis in §4 of the follow-up said should not park.

---

## 1. Bench matrix

All runs: SR1100, **ISI mitigation 1** on both ends, `SWC_TIMESLOT_US = 250` (21 timeslots, 20 of
them coordinator TX), fallback open to mode 0 with the node and coordinator both **starting** on
mode 0, close range, SDK v2.4.0-rc2 wireless core (prebuilt). The coordinator is always single
radio — this application has no dual-radio coordinator.

| Coordinator (DG) | Node (HS) | 96 kHz (mode 0) | 48 kHz |
| --- | --- | --- | --- |
| U5A5 | U5A5, dual radio | fine | not run |
| U535 (LDO) | U5A5, single radio | fine | not run |
| U535 (LDO) | U5A5, dual radio | fine | not run |
| U5A5 | U535 (LDO), single radio | fine | not run |
| U5A5 | **U535 (LDO), dual radio** | **parks 2–3 s after connecting** | fine (same node) |

Follow-up runs the same day, same pairing family:

| Coordinator (DG) | Node (HS) | Result at 96 kHz |
| --- | --- | --- |
| U5A5, 250 µs | U535 (LDO), **single radio on radio 2** (`SWC_SINGLE_RADIO_ID=2`) | no park; `rx` steady at 2400/s, `dgap` 11–13 ms, `rej` mostly 0 with bursts to 3 and 17/s, `lm` swinging 25–175; audible faint hiss; the coordinator's ladder did **not** drop to fb4 during the run (run length not recorded) |
| U5A5, **260 µs** | U535 (LDO), dual radio, **260 µs** | no park over the 41–57 s of uptime captured: `rx` steady at 2400/s, `rej=0`, `dgap` 14–19 ms, `lm` 225–255; then the coordinator's ladder dropped 0 → 4 within one second (no link loss: `dgap` 38 ms, no `LE_UWB_DISCONNECTED`) and climbed back one rung at a time |

The single-radio-on-radio-2 node did not park at 250 µs, so the dual node's park is not simply
"something wrong with the U535's radio 2". Its `dgap` (11–13 ms) is smaller than the dual node's
(14–19 ms at 260 µs), which fits more per-slot work with two radios but proves nothing about the cause.

"Fine" means audio played and the node's counters kept moving for the length of the bench session.
**The session lengths were not recorded and were short — minutes at most.** Nothing was soaked, and
no range or interference was tried, so a "fine" cell is not evidence the pairing cannot park; given
§4 of the follow-up it may only mean a lower hit rate.

For the 48 kHz cell the only change was rebuilding the U5A5 coordinator with the 96 kHz rung
deactivated; the U535 node image was not touched.

## 2. What the parked node prints

Node console, one line per second. The node boots on mode 0, pairs, and connects at t ≈ 1.3 s:

```
[HS] dual 1353 fb=0 96k-24b rx=0/s    rej=0/s miss=0/s    fill=0%  lm=0   dgap=0ms    tim4: cen=1 arr=5387  cnt=2156
+EVENT: LE_UWB_CONNECTED
[HS] dual 2353 fb=0 96k-24b rx=1604/s rej=0/s miss=2014/s fill=44% lm=250 dgap=106ms  tim4: cen=1 arr=65533 cnt=2649
+EVENT: LE_UWB_DISCONNECTED
[HS] dual 3353 fb=0 96k-24b rx=689/s  rej=0/s miss=356/s  fill=65% lm=210 dgap=720ms  tim4: cen=1 arr=65533 cnt=43196
[HS] dual 4353 fb=0 96k-24b rx=0/s    rej=0/s miss=0/s    fill=0%  lm=210 dgap=1720ms tim4: cen=1 arr=65533 cnt=55235
[HS] dual 5353 fb=0 96k-24b rx=0/s    rej=0/s miss=0/s    fill=0%  lm=210 dgap=2720ms tim4: cen=1 arr=65533 cnt=1831
[HS] dual 6353 fb=0 96k-24b rx=0/s    rej=0/s miss=0/s    fill=0%  lm=210 dgap=3720ms tim4: cen=1 arr=65533 cnt=13961
```

`+EVENT: LE_UWB_DISCONNECTED` is the application's own link-down report (data heartbeat silent for
200 ms plus a 400 ms debounce), not an SWC event. `dgap` is the longest wait between two received
packets since the previous line; from t = 4.3 s it grows by exactly 1000 ms per line, i.e. nothing is
received at all.

Read against the earlier signature:

| Signature item (follow-up §2) | This run |
| --- | --- |
| `tim4: arr=65533` pinned at max period | see the caveat below: this value alone does not distinguish a park |
| radio IRQ / DMA counters frozen | `rx=0` **and** `miss=0` from t = 4.3 s — not even scheduled receptions are counted |
| `cnt` still advancing | yes, but jumping (55235, 1831, 13961) — free-running, no sync |
| recovers on its own | not within the ~5 s captured; the application tears nothing down on dropout, so nothing else tried to revive it |

**Caveat on `arr`.** We sample once per second, and on a healthy dual-radio node `arr` also reads 65533
on most samples, alternating with roughly 5100–5300 (a 41–57 s healthy run at 260 µs, `rx` steady at
2400/s throughout, shows both values). So on our builds a single `arr=65533` snapshot is **not** a
symptom. What marks the park in the capture above is `rx=0` and `miss=0` together, `dgap` growing by
1000 ms per line, and `arr` never leaving 65533 across many consecutive lines while `cnt` free-runs.
We mention it because the earlier reports list the pinned `arr` as a signature, and a one-line
snapshot could be misread either way.

## 3. Two things that differ from the original reproduction

1. **Time to park.** Previously ~11 s after reaching `fb = 0` at 250 µs, on a link that had been
   running at a lower mode. Here the node **starts** on mode 0 and `rx` is already falling (1604/s against 2400 needed) one
   second after connecting; the stream is gone by 3 s. There is no up-shift event to point at. At
   260 µs the same pairing did not park over the 41–57 s of uptime we captured (see the follow-up
   table in §1), which fits follow-up §4 in direction, but the slot count here (21) differs from that
   sweep (9) and we have not looked for the edge between 250 and 260.
2. **Mixed MCU.** The follow-up's inference for the "same-MCU-only" pattern was that identical
   clocks hold a bad phase while mixed clocks slide through it. This pairing is U5A5 → U535 and parks
   within seconds. Meanwhile U5A5 ↔ U5A5 and U535 → U5A5 (dual) did not park in our short runs. The
   one thing the parking cell has that the others lack is **a U535 dual-radio node**. We read that as
   pointing at the receiving side — the U535 node's two-radio servicing at 96 kHz payload size —
   but each cell is a single short run and we are not claiming more than that.

## 4. What this does and does not change

- Both asks in §6 of the follow-up stand, and this strengthens ask 2: a stack-level re-arm or
  watchdog would turn this into a re-sync instead of a dead link. The application side has no
  recovery for it (no reconnect state machine by design, and `swc_disconnect()` + `swc_connect()` does
  not clear the park, as reported before).
- Our final shipping default is **96 kHz**, so this is a blocker for us and not only an open defect:
  until it is closed we ship with a 48 kHz ceiling as an interim configuration. The ceiling is enforced
  on the coordinator only, because the node follows the mode in the received header, so no node image
  needs to differ.
- We do **not** yet know whether U5A5 dual nodes would park under a longer or harsher run. The earlier
  note that U5A5 ↔ U5A5 had not parked was measured at default slot width; we have not re-run it at
  exposure counted in main slots as the follow-up said we would.

## 5. What we can run if it helps

- The same pairing at 260 µs and at 280 µs, to compare against the 9-slot sweep.
- A soak of the four "fine" pairings, counting main slots rather than wall-clock.
- Any instrumentation you want in `wps_phy_multi_process_radio_timer()` around the max-period writes.
  The node image and a periodic dump already show `arr` and `cnt`.

## Appendix — build

| Item | Value |
| --- | --- |
| Source | branch `investigate/u535-96k` of the puretone fork, at `51d64c1` or later; node banner stamp `Oct 6 2026 16:49:13` |
| Coordinator | preset `unidir-u5a5-rjf-single-DG+HS-isi1`, coordinator image (ISI 1) |
| Node | preset `unidir-u535-ldo-dual-HS`, node image (`MULTI_TRANSCEIVER=DUAL_TRANSCEIVER`, ISI 1) |
| 96 kHz | `MAIN_CHANNEL_ALLOW_96K=1` on both; 48 kHz arm = coordinator rebuilt with it set to 0 |
| Radio | `SWC_TIMESLOT_US=250`, 21 timeslots; the application sets no `tx_wakeup_mode` or fast-sync of its own, so these are SDK defaults — please check against the earlier reports' values |
| Link | close range, `link_margin` 200–250 |

Available on request: `.elf` / `.map` for both images and the full console capture.
