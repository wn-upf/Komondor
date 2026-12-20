# Komondor Release Notes

**Simulator:** Komondor — IEEE 802.11bn (Wi-Fi 8) Event-Driven Simulator  
**Build constraint:** `g++ -std=c++98` (Linux, via `Code/main/Makefile`)  
**Validation suite:** `cd Code && bash validate.sh`

(the release notes were generated with the aid of generative AI tools, but they were carefully reviewed manually)

---

## What's New in v4.2

This release fixes several MAPC bugs found while validating the results of the MAPC tutorial paper (arXiv:2606.13759), corrects the RTS/CTS dynamic-bandwidth procedure, and adds an EDCA access category for AI traffic, AC-aware Co-TDMA TXOP sharing, retransmissions, and proper seeding.

> **Note:** several fixes below change simulation outputs (Co-BF, Co-SR, Co-TDMA, and any scenario using RTS/CTS with channel bonding). Results obtained with v4.1 are not directly comparable.

### Bug Fixes

| Area | Bug | Effect | Fix |
|------|-----|--------|-----|
| Co-BF (`beamforming_methods.h`) | `SolveComplexLinearSystem` indexed the ZF matrix with stride `M`, while `ComputeZFBeamWeights` filled it with stride `MAX_ZF_CONSTRAINTS` | The solver read uninitialized memory: Co-BF steered the main lobe but placed no nulls | Consistent stride in both functions |
| Co-BF / Co-SR (sequential ACK phase) | The ACK TF carried no NAV and was not decoded in `STATE_SENSING` | The coordinator ignored the peer's ACK TF and contended in the middle of the BA exchange (~30% ICF collisions) | ACK TF NAV = ACK TF + SIFS + BA; the ACK TF is decoded and deferred to in SENSING, and own-group STAs stay in SENSING on ICF/TF/ACK TF |
| Co-TDMA (MAPC round NAV) | Third parties re-armed their NAV from the MU-RTS to the end of the peer's *allocated* slot, although the peer's DATA can be shorter | Non-coordinated BSSs restarted contention later than the coordinated APs, which penalized them unfairly | The NAV is truncated to the end of the slot holder's actual DATA (`mapc_nav_slot_holder_id`) |
| Co-SR (time-sharing fallback) | When the Co-SR power computation was infeasible (selfish/continuous/discrete policies), the coordinator halved its DATA as in Co-TDMA, but never granted the MU-RTS to the peer | The peer never transmitted in fallback rounds | The round becomes a real Co-TDMA round (`mapc_time_sharing_round`, `MapcTimeSharingTxop()`, `TxInfo.mapc_time_sharing`); the peer detects it and waits for the MU-RTS |
| Co-SR (`node_backoff_methods.h`) | The transmit power was not reset after a Co-SR transmission | Later non-coordinated transmissions used the Co-SR power | Power reset in `RestartNode` |
| RTS/CTS + channel bonding (#146) | The CTS bandwidth was derived from the CCA state at the *end* of the RTS, which also depended on the order of same-time events | DATA was sometimes sent on fewer channels than available (~13% of DATA airtime at 20 MHz in 2-BSS scenarios) | Dynamic-bandwidth rule: the primary is validated by NAV, and a secondary channel is included only if it was idle for PIFS *before* the RTS started (`SnapshotCcaAtRtsStart`, `timestamp_last_idle_period_start`) |
| Seeding (`komondor_main.cc`) | `--seed` did not seed `std::rand()`, used by all backoff draws | Runs with different seeds were identical | Both the COST RNG and `std::rand()` are seeded from `--seed` |
| Agent logs (`reward_function.h`) | `Average delay` logged the end-to-end delay; minimum/maximum delays were scaled by `1e-3` instead of `1e3` | Wrong delay metric and units in agent logs | `Average delay` logs the channel access delay (`sum_waiting_time / num_waiting_time_measurements`); units fixed |
| Statistics (`node_statistics_methods.h`) | `bandwidth_used_txing` was not reset before being accumulated, and the statistics are computed twice | The reported average TX bandwidth was doubled (e.g. 281 MHz in a 160 MHz BSS) | Reset before the accumulation loop |
| BSS color 0 (`spatial_reuse_methods.h`, `node.h`, `IsInterBssFrame`) | Color 0 enabled SR, but `CheckPacketOrigin` needed a color > 0 to call a frame intra-BSS, while `IsInterBssFrame` (NPCA/DSO) called 0/0 intra-BSS | A node with color 0 treated the frames of its own BSS as inter-BSS (OBSS-PD SR applied to them), and SR and NPCA disagreed | Color 0 (like -1 or an empty column) means no color everywhere: SR off, and BSS membership from the WLAN |
| Build | `backoff_methods.h` included an unfinished, uncommitted ML channel-access module | Clean checkouts did not compile | References to the unfinished module removed |

### New Features and Improvements

- **EDCA access category for AI traffic (`AC_AI`, simulation-only):** a fifth AC between VI and BE (AIFSN = 4, CW = [8, 64], single PPDU per access). Set `traffic_type = 4` in the node CSV. `GetAcPriorityRank()` defines the AC priority order (VO > VI > AI > BE > BK). The VO CWmin and VI AIFSN were also aligned with the 802.11 defaults (`CW_MIN_AC_VO = 4`, `AIFSN_VI = 2`).
- **LLM traffic models:** `TRAFFIC_LLM_TOKENS` (4), with uniform inter-arrival times of 5–20 ms per token, and `TRAFFIC_LLM_TOKENS_BURSTY_REALISTIC` (5), with bursts of realistic duration (10–60 s).
- **AC-aware Co-TDMA TXOP sharing:** new per-group `ExtraParams` keys in the MAPC config CSV:
  - `txop_split=equal|remainder` (default `equal`): `equal` splits the TXOP 50/50 with a same-or-higher-priority peer and denies lower-priority peers. `remainder` protects the coordinator's own need and offers the rest of the TXOP to eligible peers.
  - `max_rank_gap=<N>` (default `COTDMA_PROPORTIONAL_MAX_RANK_GAP`): the maximum AC-priority gap for a lower-priority peer to be eligible under `remainder`.
  - New coordinator counters for denied or granted slots (no data, AC priority, ICR timeout, proportional).
- **Retransmissions:** optional node CSV column 45, `max_retries`. The default (0) keeps the previous behavior, where a frame is dropped after its first failure.
- **Default ULA for Co-BF:** an AP in a Co-BF group whose nodes file has no `bf_*` columns gets an 8-element ULA (`DEFAULT_COBF_N_ELEMENTS`). Explicit `bf_*` columns take precedence, and a warning is printed if they disable nulling.
- **Run summary:** a `SUMMARY:` line with aggregate throughput, losses, and delay is printed at the end of each simulation.
- **Validation:** NAV early-reset scenarios (`Code/input/validation/nav_reset_scenarios/validate_nav_reset.sh`).

---

## Table of Contents

1. [Multi-AP Coordination (MAPC): Co-TDMA, Co-SR, Co-BF](#1-multi-ap-coordination-mapc)
2. [Per-TXOP ULA Beamforming](#2-per-txop-ula-beamforming)
3. [Preamble Puncturing (802.11ax)](#3-preamble-puncturing-80211ax)
4. [Per-STA Bandwidth Adaptation](#4-per-sta-bandwidth-adaptation)
5. [EDCA](#5-full-edca-ieee-80211e--80211ax)
6. [Dynamic Subband Operation (DSO)](#6-dynamic-subband-operation-dso)
7. [Non-Primary Channel Access (NPCA)](#7-non-primary-channel-access-npca)
8. [Adaptive ACK Suppression](#8-adaptive-ack-suppression)
9. [External ML Model Integration](#9-external-ml-model-integration)
10. [Bug Fixes](#10-bug-fixes)
11. [Internal Refactoring Summary](#11-internal-refactoring-summary)
12. [Previous Release Notes](#12-previous-release-notes)

---

## 1. Multi-AP Coordination (MAPC): Co-TDMA, Co-SR, Co-BF

### Overview

Implements coordinated multi-AP operation for IEEE 802.11bn. Three coordination modes are supported:

- **Co-TDMA**: the coordinator AP transmits first on its own channel, then signals a coordinated AP to transmit on its channel within the same TXOP. This achieves spatial reuse without interference between the two APs.
- **Co-SR (Option A)**: coordinator and coordinated APs transmit simultaneously at pre-configured power levels. The power levels are set conservatively so that cross-BSS interference stays below the decoding threshold.
- **Co-BF**: coordinator and coordinated APs transmit simultaneously using ULA beamforming (see [Section 2](#2-per-txop-ula-beamforming)). The coordinator steers a null toward the coordinated AP's STA; the coordinated AP steers a null toward the coordinator's STA. This suppresses cross-BSS interference geometrically, allowing full concurrent transmission without power back-off.

The packet exchange sequence for Co-TDMA is:

```
ICF → ICR(s) → DATA/ACK (coordinator) → MU-RTS/TXS → DATA/ACK (coordinated AP)
```

For Co-SR and Co-BF:

```
ICF → ICR(s) → TF → simultaneous DATA/ACK (coordinator + coordinated AP)
```

After simultaneous DATA both STAs ACK on separate sub-channels (OFDMA-like rank assignment) so their ACKs do not collide.

### Configuration

MAPC requires two CSV files: the standard node CSV and a separate MAPC configuration CSV passed via `--mapc`.

#### Node CSV

No new columns are required. Nodes participate in MAPC solely based on their WLAN code and the MAPC config file. Use the standard format.

#### MAPC Config CSV (`--mapc <file>`)

Each row defines one coordination group. Fields are semicolon-delimited:

```
GroupID;Method;CoordinatedBSSIds;ExtraParams
```

| Field | Description |
|-------|-------------|
| `GroupID` | Integer group identifier (1-indexed) |
| `Method` | `CO_TDMA`, `CO_SR`, or `CO_BF` |
| `CoordinatedBSSIds` | Comma-separated WLAN codes of **all** the members of the group (e.g., `A,B` or `1,2`). Codes match the `wlan_code` field in the node CSV. Only the listed WLANs join the group. Any member can act as the coordinator: the AP that wins channel access initiates the TXOP. |
| `ExtraParams` | Optional comma-separated `key=value` pairs. Each method reads only the keys it understands; values without a key (e.g., a bare `20.0`) are ignored. Leave empty to use the defaults. |

Supported `ExtraParams` keys:

| Method | Key | Values | Default |
|--------|-----|--------|---------|
| `CO_SR` | `donor_power` | TX power cap P_max [dBm] | `DEFAULT_COSR_TX_POWER_DBM` (20 dBm) |
| `CO_SR` | `power_mechanism` | `static` (fixed cap, no feasibility check), `selfish` (the coordinator uses P_max and caps the peer to the maximum interference it tolerates), `continuous` (joint proportional-fair allocation), `discrete` (discretized closed form) | `static` |
| `CO_TDMA` | `txop_split` | `equal`, `remainder` (see the v4.2 notes) | `equal` |
| `CO_TDMA` | `max_rank_gap` | Maximum AC-priority gap of an eligible lower-priority peer (only with `remainder`) | `COTDMA_PROPORTIONAL_MAX_RANK_GAP` |

With the `selfish`, `continuous`, and `discrete` policies, a Co-SR round where no feasible power allocation exists falls back to time sharing (a Co-TDMA round). The `static` policy never falls back.

**Example — Co-TDMA between WLANs A and B:**

```
1;CO_TDMA;A,B;
```

**Example — Co-SR with a 20 dBm power cap (static policy):**

```
1;CO_SR;A,B;donor_power=20
```

**Example — Co-SR with the selfish power policy:**

```
1;CO_SR;A,B;donor_power=20,power_mechanism=selfish
```

**Example — Co-BF (APs without `bf_*` columns in the node CSV get a default 8-element ULA):**

```
1;CO_BF;A,B;
```

**Multi-group example (WLAN B belongs to both groups):**

```
1;CO_TDMA;A,B;
2;CO_TDMA;B,C;
```

Up to `MAX_MAPC_GROUPS_PER_WLAN = 8` groups per WLAN are supported.

### Running a Co-TDMA Scenario

```bash
cd Code/main
./komondor_main \
  --nodes ../input/examples/mapc_example/input_nodes_mapc_example.csv \
  --mapc  ../input/examples/mapc_example/mapc_cotdma_example.csv \
  --time 10 --seed 1 --logs-sys 1 --save-node 1
```

### TXOP Splitting

The coordinator divides the TXOP budget equally among all active coordinated APs. The number of aggregated packets for each AP's DATA burst is capped so that DATA duration does not exceed the per-AP share. The cap loop runs in `PrepareNewTransmission` just before transmission.

### Traffic Model for Testing (model 99)

For MAPC testing, traffic model 99 (full buffer) pre-fills the coordinator's buffer at ICF time and the coordinated AP's buffer at DATA time. This avoids artificial queueing delays in exchange timing.

### Key Implementation Notes

- ICF and TF are **broadcast** frames (`destination_id = NODE_ID_MAPC_BROADCAST = -2`). Receivers filter by `mapc_group_id`.
- Third-party APs that overhear an ICF receive a valid NAV covering the full MAPC exchange and back off for the duration.
- WLAN codes in the MAPC config are matched as strings; both alphabetic (`A`, `B`) and numeric (`1`, `2`) codes work.

---

## 2. Per-TXOP ULA Beamforming

### Overview

Adds per-TXOP transmit beamforming using a horizontal Uniform Linear Array (ULA). On each new TXOP the transmitter computes a beam weight vector that steers the main lobe toward the intended receiver while placing nulls toward interfering nodes. In a MAPC scenario the coordinator steers nulls toward all peer APs' associated STAs; the coordinated AP steers a null toward the coordinator's STA.

Beamforming is applied only to **DATA frames**. All control frames (ICF, TF, RTS, CTS, ACK) remain omnidirectional to avoid coordination deadlock.

Two beam-weight algorithms are used depending on the mode:

- **Standalone BF** (non-MAPC): Gram-Schmidt projection null-steerer (`ComputeBeamWeights`). Steers the main lobe toward the intended receiver and places nulls toward specified interferers using successive projection.
- **Co-BF** (MAPC): Zero-Forcing (ZF) precoding (`ComputeZFBeamWeights`). Computes `w = H(HᴴH)⁻¹ e₁` via Gaussian elimination with partial pivoting, guaranteeing exact simultaneous nulls toward all peer STAs so both APs can transmit concurrently without cross-BSS interference. Falls back to projection if the number of null constraints exceeds the antenna count or the maximum supported size of 5.

### CSV Configuration

Four optional columns (32–35) are appended to the node CSV. Existing CSVs without these columns default to beamforming disabled.

| Column index | Field | Default | Description |
|---|---|---|---|
| 32 | `bf_enabled` | `0` | `1` to enable beamforming for this node |
| 33 | `bf_N` | — | Number of antenna elements (1–32) |
| 34 | `bf_d` | — | Element spacing in wavelengths (typically 0.5) |
| 35 | `bf_az_deg` | — | Main beam azimuth in degrees (0° = broadside) |

**Example node CSV row (AP with 8-element array, broadside beam):**

```
...<existing fields>...;1;8;0.5;90
```

If `bf_enabled = 0` or `bf_N <= 1`, the gain function returns 1.0 and throughput is identical to the no-BF case.

### Null Steering in MAPC

When beamforming is enabled on a MAPC coordinator, nulls are automatically steered toward the STAs associated with each peer AP in the active coordination group — no extra configuration is required. Null directions are computed from the node position arrays populated at simulation start.

---

## 3. Preamble Puncturing (802.11ax)

### Overview

Preamble puncturing (PP) allows an AP to claim its widest log2-aligned channel block while silencing individual busy 20 MHz secondary sub-channels in the PPDU preamble, rather than falling back to a narrower total bandwidth. The primary channel must be sensed idle. Busy secondary sub-channels are punctured (silenced) up to a maximum of `PP_MAX_PUNCTURED = 2`; if more secondaries are busy than this limit allows, the block is halved and the check repeats.

This is an IEEE 802.11ax feature that removes the primary-channel constraint entirely and uses a different signalling mechanism.

### Configuration

Preamble puncturing is exposed as **channel bonding model 6** (`CB_PP_MAX_LOG2`). No new CSV columns are required; set `channel_bonding_model = 6` in the node CSV for the AP that should use puncturing.

**Example node CSV entry (AP, 80 MHz block, primary channel 0):**

```
...<existing fields>...;6;...
```

where the field position corresponds to `channel_bonding_model`.

### Running a Preamble Puncturing Scenario

```bash
cd Code/main
./komondor_main \
  --nodes ../input/examples/preamble_puncturing_example/input_nodes_pp.csv \
  --time 10 --seed 1 --logs-sys 1 --save-node 1
```

The included scenario has BSS A using model 6 (80 MHz block, primary ch 0) and BSS B using model 4 on channels 2–3, creating secondary-channel interference for A to puncture. Look for `pp_punctured_bitmap` entries in the node logs to confirm which sub-channels were silenced.

---

## 4. Per-STA Bandwidth Adaptation

### Overview

The AP now respects each STA's declared channel range when selecting TX channels. When transmitting to a specific STA, the AP caps its channel selection to the **intersection** of its own range and that STA's declared `min_channel_allowed` / `max_channel_allowed`. All DCB models (CB_ALWAYS_MAX_LOG2, CB_11AX, PP, DSO, etc.) continue to apply, but over the narrower effective range.

This feature is also a prerequisite for DSO and NPCA, both of which require the AP to know each STA's operating bandwidth.

### Configuration

No new CSV columns are required. STAs already declare `min_channel_allowed` and `max_channel_allowed` in the standard node CSV; the AP now reads and uses those values at TX time.

**Example — AP at 160 MHz, STAs at different widths:**

| Node | Primary | Range | Effective TX width from AP |
|------|---------|-------|---------------------------|
| AP_A | 0 | 0–7 (160 MHz) | — |
| STA_A1 | 0 | 0–1 (40 MHz) | 40 MHz |
| STA_A2 | 0 | 0–3 (80 MHz) | 80 MHz |
| STA_A3 | 0 | 0–7 (160 MHz) | 160 MHz |

Existing scenarios where the AP and all STAs have identical ranges produce bit-identical output.

### Verifying Adaptation in Logs

Enable node logs (`--logs-node 1 --save-node 1`) and grep for the effective-range log line:

```bash
grep "Effective TX range" output/logs_nodes/N0*.txt
```

The output shows the per-destination channel range selected before each TXOP.

### Running a Bandwidth Adaptation Scenario

```bash
cd Code/main
./komondor_main \
  --nodes ../input/examples/bandwidth_adaptation_example/input_nodes_bw_adapt.csv \
  --time 10 --seed 1 --logs-node 1 --save-node 1
```

---

## 5. EDCA

### Overview

Completes the EDCA implementation. Per-AC differentiation is now fully active:

- **AIFSN**: VO=2, VI=3, BE=5, BK=7 (IFS = SIFS + AIFSN × slot time)
- **CW bounds**: VO=[8,16], VI=[16,32], BE/BK=[32,1024]
- **Binary Exponential Backoff (BEB)**: CW doubles on collision up to CW_max[AC]; resets to CW_min[AC] on success
- **TXOP limits**: VO=1.504 ms, VI=3.008 ms, BE/BK=0 (single PPDU per TXOP transmission)

### Configuration

Set the access category for each node using optional CSV column 36 (`traffic_type`). If absent, nodes default to AC_BE.

| Value | Access Category |
|-------|----------------|
| `0` | AC_BE (Best Effort) |
| `1` | AC_BK (Background) |
| `2` | AC_VI (Video) |
| `3` | AC_VO (Voice) |

**Example node CSV entry for an AC_VO node:**

```
...<existing fields>...;3
```

### Running an EDCA Differentiation Scenario

```bash
cd Code/main
./komondor_main \
  --nodes ../input/examples/edca_example/input_nodes_edca_2_ac_differentiation.csv \
  --time 10 --seed 1
```

This scenario places four overlapping BSSs in the same area, each using a different AC. Expected ordering in a saturated network: backoff slot count VO < VI < BK < BE; access delay VO < VI < BE ≈ BK.

### Included Test Scenarios

| File | Description |
|------|-------------|
| `input_nodes_edca_1_single_bss.csv` | Single BSS, AC_BE baseline |
| `input_nodes_edca_2_ac_differentiation.csv` | 4 overlapping BSSs, one per AC |
| `input_nodes_edca_3_edca_vs_dcf.csv` | EDCA VO vs. DCF head-to-head |

---

## 6. Dynamic Subband Operation (DSO)

Implements DSO (IEEE 802.11bn). It lets an AP serve STAs that are narrower than the BSS on a DSO subband outside their primary subband, for one TXOP. The AP first tries a multi-user (OFDMA) DSO exchange that serves several STAs at once, each on its own RU. If that is not possible, it falls back to single-user DSO.

### How it works

- **Subbands.** A DSO STA operates on its primary subband, which contains the BSS primary channel. Its DSO subband depends on its bandwidth: S20 (20 MHz STA), S80 (80 MHz STA in a 160/320 MHz BSS) or S160 (160 MHz STA in a 320 MHz BSS). 40 MHz STAs cannot use DSO.
- **Multi-user scheduling.** After its backoff, the AP builds a DL OFDMA allocation:
  - Candidates: DSO STAs (`dso_enabled = 1`), in round robin, that are not still switching back from a previous exchange.
  - First, 80/160 MHz STAs take their whole DSO subband (S80/S160) if it is idle.
  - Then the remaining STAs, narrowest first, take the widest idle aligned block of their primary subband, preferring the block that contains P20. A 20 MHz STA whose P20 is already taken uses S20 instead.
  - Without full-buffer traffic, the AP schedules at most as many users as it has queued packets.
  - The exchange needs at least 2 users, and at least one of them on its DSO subband. Otherwise, the AP uses single-user DSO.
  - The PPDU spans the smallest aligned block that contains P20 and all the RUs. Busy channels are punctured (at most `PP_MAX_PUNCTURED`).
- **Single-user scheduling.** The AP serves its STAs in round robin. A DSO STA is served on its DSO subband when that subband is idle and wider than what the STA's primary subband offers at that moment (e.g., part of the primary 80 MHz is busy). Otherwise, the STA is served on its primary subband. Since P20 is always idle at the end of the backoff, a 20 MHz STA never uses DSO in single-user mode.
- **PPDUs.** Single-user DSO PPDUs span from P20 to the DSO subband. In both modes, busy channels in between are punctured (at most `PP_MAX_PUNCTURED`), so P20 stays occupied.
- **MCS.** The AP spreads its power over the whole PPDU. Each user's MCS is therefore the one for the PPDU width, not for its RU or subband width.
- **Exchange.**

  ```
  DSO ICF (non-HT dup on the span, with padding) -> SIFS -> ICR (DSO subband) -> SIFS -> DATA (span) -> SIFS -> ACK (DSO subband)
  ```

  - The STA decodes the ICF on P20 and switches to the DSO subband within the ICF padding.
  - Before answering, the STA runs carrier sense on the subband (energy detection at -62 dBm). If the subband is busy, it sends no ICR.
  - The AP checks the SINR of the ICR. If no decodable ICR starts SIFS after the ICF, the attempt fails like a CTS timeout: retry accounting and CW doubling.
  - The DATA carries the STA's data at the MCS for the PPDU width.
  - **Multi-user:** the ICF lists one RU per user, and each user answers with its ICR on its RU. Users that send no ICR are dropped from the DATA. If no ICR arrives, the attempt fails like a CTS timeout. Each user's A-MPDU has at most the size of the PPDU; the longest one sets the DATA duration, and shorter ones are padded. The users send their BAs simultaneously on their RUs. Each user's packets are acked or failed (retried or lost) separately.
  - **Multi-user, STAs on their primary subband:** a STA whose RU is inside its primary subband but does not contain P20 (e.g., a 20 MHz RU on channel 1) moves to the RU for the exchange and returns at its end.
  - The ICF NAV covers the whole exchange.
- **Switch back.** After the exchange, the STA returns to its primary subband after SIFS + slot + 20 us + its switching-back delay. The AP does not start a TXOP to that STA before then.

### Configuration

- AP: `channel_bonding_model = 7` and `dso_enabled = 1` (column 37).
- DSO STAs: `dso_enabled = 1`. Each STA's `min_channel_allowed`/`max_channel_allowed` is its operating bandwidth: an aligned block containing the BSS primary. Its `primary_channel` is the BSS primary. Only STAs with `dso_enabled = 1` take part in multi-user DSO.
- Spatial reuse (OBSS-PD) is disabled on a DSO AP, even with a BSS color (`bss_color` > 0). A DSO exchange started in an SR TXOP would use the SR power limit with an MCS chosen for full power, and this combination is not modeled.
- DSO is not used in a BSS that belongs to a MAPC group.

Examples (10 s, seed 1):

- `input_nodes_dso_1_bss.csv`: AP_A on channels 0-7 (primary 0) with an 80 MHz, a 40 MHz and a 20 MHz STA. Each multi-user exchange serves all three: the 80 MHz STA on S80 (4-7), the 40 MHz STA on channel 1 and the 20 MHz STA on channel 0. Result: 209.1 Mbps (single-user DSO only: 142.2 Mbps), no ICR or ACK timeouts.
- `input_nodes_dso_2_bss.csv`: three 80 MHz STAs on 0-3, and an OBSS (BSS C) on channels 2-3. Each exchange serves one STA on S80 (4-7) and another on 0-1 (0-3 when BSS C is idle), with channels 2-3 punctured. Results: 252.7 Mbps (BSS A), 189.6 Mbps (BSS C).

```bash
cd Code/main
./komondor_main --nodes ../input/examples/dso_npca_example/input_nodes_dso_1_bss.csv --time 10 --seed 1
```

### Constants (`list_of_macros.h`)

| Constant | Default | Description |
|----------|---------|-------------|
| `DSO_ICF_DURATION_US` | 52 us | DSO ICF without padding |
| `DSO_SWITCH_TIME_US` | 8 us | ICF padding, during which the STA switches |
| `DSO_ICR_DURATION_US` | 28 us | ICR |
| `DSO_SWITCH_BACK_DELAY_US` | 8 us | STA switching-back delay |
| `DSO_RX_PHY_START_DELAY_US` | 20 us | RX PHY start delay, part of the end-of-exchange timeout |
| `DSO_UL_MU_CS_ED_DBM` | -62 dBm | Energy-detection threshold of the STA's carrier sense before the ICR |
| `MAX_DSO_MU_USERS` | 8 | Maximum users per multi-user DSO exchange |

### Caveats

- **Allocation policy.** The multi-user scheduler is greedy and first-fit. It follows the round-robin order and the rules above, and does not consider queue sizes, MCSs or fairness. Idle channels in the PPDU span that no user gets are still transmitted, but carry no data. For example, in `input_nodes_dso_1_bss.csv`, the 20 MHz STA takes channel 0 and the 40 MHz STA gets only channel 1, so channels 2-3 carry no data.
- **RU granularity.** RUs are whole 20 MHz channels: there are no 26- to 242-tone RUs. Each DSO subband holds at most one STA, and the whole subband must be idle. A narrower RU inside a partly busy DSO subband is not used. In that case, the STA can only be served on its primary subband, with a narrower RU there if needed.
- **Packets have no destination.** The AP has a single FIFO, and a packet's destination is decided when the TXOP is planned. The queue is shared among the users in their order, which rotates with the round robin. A packet that fails for one user and is kept for a retry is therefore usually sent to another STA in the next exchange. The rest of the simulator also works this way.
- **PPDU length.** The longest A-MPDU sets the DATA duration, and the shorter ones are padded. Narrow users therefore stretch the PPDU, and wide users waste airtime. For example, an 80 MHz user sends 64 MPDUs in about 2.3 ms of a 5.2 ms PPDU. The A-MPDU size is capped by `num_pkts_agg`.
- **Power and MCS.** The AP's power is spread uniformly over the PPDU span, without per-RU power boosting. The MCS of every user is the one it supports at the span width (`mcs_per_node`).
- **Protection failures.** If the ICF gets no ICR, the planned packets fail as after an RTS failure: they are retried, or lost with full-buffer traffic. These packets were never logged as `PKT TX`.
- **Single-user mode.** Since P20 is always idle at the end of the backoff, 20 MHz STAs use DSO only in multi-user exchanges.
- **Scope.** DSO is downlink only. It is disabled together with SR (see Configuration) and with MAPC.
- **Logs.** The AP's per-packet trace (`PKT TX`) of a multi-user DATA names only the first user. The `DSO MU DATA` line lists the A-MPDU of each user.

### Future work

- Keep failed packets for the same STA: tag them with the user that failed, or use per-STA queues. Per-STA queues would change the results of all modes.
- Allow narrower RUs, or several STAs, inside a DSO subband, and puncturing within the subband.
- Use a better scheduler: give leftover channels to the users, and take queues, MCSs and proportional fairness into account.
- Model RUs smaller than 20 MHz and per-RU power.
- Balance the users' A-MPDU durations to reduce padding.
- Model DSO together with spatial reuse and with MAPC.
- Add uplink (TB PPDU) DSO.

---

## 7. Non-Primary Channel Access (NPCA)

Implements NPCA (IEEE 802.11bn). While an OBSS TXOP occupies the BSS primary channel, the AP and its STAs switch to the NPCA primary channel and use the channels there that the OBSS PPDU leaves free.

### How it works

- **Trigger.** An inter-BSS DATA PPDU on the BSS primary channel triggers the switch, and the trigger is evaluated at the start of that PPDU. RTS, CTS, ICF, ICR and ACK frames do not trigger it: in a TXOP started with an RTS/ICF, the trigger is the DATA that follows (the "third PPDU"). The DATA must not occupy the NPCA primary channel. The remaining time minus the switching and switch-back delays must exceed the minimum duration threshold.
- **NAV.** An inter-BSS NAV, such as the one set by the RTS/CTS of that TXOP, does not prevent the switch; an intra-BSS NAV does. The remaining time is the longest of the DATA, its NAV, and the NAV set by the RTS/CTS of the same TXOP. A node only switches once the PPDU has been detected, so an RTS/ICF that is never followed by DATA does not move it.
- **On the NPCA channel.** After the switching delay, the node stores its backoff counter and CW and starts NPCA_TIMER, which expires a switch-back delay before the end of the OBSS TXOP. The AP draws a new backoff with CW seeded from `npca_init_qsrc`, then runs the exchange below on the idle channels containing the NPCA primary, outside the OBSS PPDU:

  ```
  NPCA ICF -> SIFS -> ICR -> SIFS -> DATA -> SIFS -> ACK
  ```

  - The STA answers the ICF with a real ICR, and the AP checks the ICR's SINR. If no ICR arrives, the AP draws a new NPCA backoff.
  - The DATA is sized so that the exchange, ACK included, ends before NPCA_TIMER expires. When the exchange ends, the node stays on the NPCA channel: the AP draws a new NPCA backoff (initial CW after a success, doubled after a failure) and starts another TXOP if one still fits; a STA waits for another ICF.
- **Switch back.** When NPCA_TIMER expires, or the OBSS NAV ends, the node returns to the BSS primary, restores its backoff counter and CW, and resumes contention (in NAV until the OBSS NAV ends). An exchange in progress is completed first.

### Configuration

The BSS must be at least 80 MHz wide; otherwise NPCA is disabled. Columns 38-43 are optional:

| Column | Field | Default | Description |
|--------|-------|---------|-------------|
| 38 | `npca_enabled` | 0 | `1` to enable (AP and STAs). Disables spatial reuse in the BSS; `bss_color` is then only used to classify inter-BSS PPDUs |
| 39 | `npca_primary_channel` | auto | NPCA primary channel (-1 = `(min_ch + max_ch + 1) / 2`) |
| 40 | `npca_min_dur_threshold` | 100 us | Minimum duration threshold |
| 41 | `npca_switching_delay` | 16 us | Switching delay |
| 42 | `npca_switch_back_delay` | 16 us | Switch-back delay |
| 43 | `npca_init_qsrc` | 0 | Initial QSRC for the NPCA backoff |

The three beamforming columns (32-34) must be present, even if empty; otherwise the NPCA columns shift.

```bash
cd Code/main
./komondor_main --nodes ../input/examples/dso_npca_example/input_nodes_npca.csv --time 10 --seed 1
```

This example has two overlapping 80 MHz BSSs, each with the NPCA primary on channel 2. Results (10 s, seed 1): 96.8 / 94.4 Mbps, 1705 NPCA exchanges, no ICR or ACK timeouts. `input_nodes_dso_npca.csv` combines DSO (BSS A), NPCA (BSS B) and a 40 MHz OBSS (BSS C).

### Constants (`list_of_macros.h`)

| Constant | Default | Description |
|----------|---------|-------------|
| `NPCA_ICF_DURATION_US` | 52 us | NPCA ICF |
| `NPCA_ICR_DURATION_US` | 28 us | ICR |

---

## 8. Adaptive ACK Suppression

### Overview

The transmitter maintains a per-destination **Exponential Weighted Moving Average (EWMA)** of ACK success rate. Once the estimate converges above a configurable threshold after a minimum number of observed exchanges, it signals the receiver (via a flag in the DATA frame's `TxInfo`) that no ACK is needed. The receiver skips ACK generation; the transmitter skips `STATE_WAIT_ACK` and records the frame as a success, eliminating one SIFS + ACK overhead per TXOP.

If a subsequent ACK timeout occurs (after ACKs are re-enabled via a probing exchange or when the EWMA drops below threshold), the EWMA is driven downward and ACK suppression remains disabled until reliability recovers.

The feature is **disabled by default** to preserve all regression baselines. Enable it by setting `ACK_SUPPRESS_ENABLED = 1` in `Code/list_of_macros.h`.

### Tunable Constants

All constants are in `Code/list_of_macros.h`:

| Macro | Default | Meaning |
|-------|---------|---------|
| `ACK_SUPPRESS_ENABLED` | `0` | Master switch: `0` = disabled, `1` = enabled |
| `ACK_SUPPRESS_THRESHOLD` | `0.95` | Minimum EWMA success rate required to suppress ACK |
| `ACK_SUPPRESS_EWMA_ALPHA` | `0.1` | EWMA forgetting factor (weight of the newest sample) |
| `ACK_SUPPRESS_MIN_SAMPLES` | `5` | Minimum completed ACK exchanges before suppression may start |

### How to Enable and Test

1. Open `Code/list_of_macros.h` and set:
   ```c
   #define ACK_SUPPRESS_ENABLED  1
   ```

2. Rebuild:
   ```bash
   cd Code/main && make
   ```

3. Run a basic scenario:
   ```bash
   ./komondor_main \
     --nodes ../input/validation/basic_scenarios/input_nodes_scenario_1a_aggregation.csv \
     --out /tmp/out_suppress.txt --code suppress_test \
     --logs-sys 1 --logs-node 1 --save-node 1 \
     --time 10.0 --seed 1
   ```

4. Confirm suppression is active in the logs:
   ```bash
   # Transmitter — frames counted as delivered without waiting for ACK:
   grep "ACK suppressed, assuming" output/logs_nodes/N0*.txt | head

   # Receiver — frames accepted without sending ACK:
   grep "ACK suppressed by TX"     output/logs_nodes/N1*.txt | head
   ```

Expected behaviour: the first 5 DATA exchanges use the normal ACK path (EWMA warm-up). From exchange 6 onward (EWMA ≥ 0.95), ACK overhead is eliminated and throughput rises above the 88.25 Mbps baseline.

### EWMA Adaptation Test

To verify that ACK suppression deactivates when the channel degrades:

1. Enable suppression and run a multi-BSS scenario where collisions are likely.
2. After an ACK timeout, `AckTimeout()` drives the EWMA downward.
3. Once EWMA falls below `ACK_SUPPRESS_THRESHOLD`, the transmitter reverts to requiring ACKs.
4. Search the transmitter log for `Waiting for ACK` resuming after a period of suppression.

### Scope Guards

The prediction function always returns 1 (ACK required) in these cases:

- `ACK_SUPPRESS_ENABLED = 0` (master switch off)
- Broadcast or MAPC-broadcast destinations (`dest_id < 0`)
- MAPC-enabled nodes (MAPC uses custom ACK sequences)
- DSO or NPCA DATA paths (`STATE_TX_DATA_DSO` / `STATE_TX_DATA_NPCA`)
- Fewer than `ACK_SUPPRESS_MIN_SAMPLES` completed exchanges with this destination

---

## 9. External ML Model Integration

### Overview

Komondor can offload agent decisions to an external Python process via a POSIX Unix-domain socket. This allows any Python ML framework (PyTorch, TensorFlow, scikit-learn) to be used without modifying the C++98 simulator binary. The C++ client (`Code/learning_modules/external_model_client.h`) sends a feature vector as binary float32 values and blocks for one float32 result. Simulation time is virtual, so wall-clock inference latency has no effect on correctness.

Set `learning_mechanism = 7` (`LEARNING_MECHANISM_EXTERNAL`) in the agent CSV to enable this path.

### Running the External Model Example

Start the server first (in a separate terminal), then launch the simulation:

```bash
# Terminal 1 — start the server
python3 Code/learning_modules/python_servers/ml_server_passthrough.py /tmp/komondor_ml.sock

# Terminal 2 — run the simulation
cd Code/main
./komondor_main \
    --nodes  ../input/examples/external_model_example/input_nodes.csv \
    --agents ../input/examples/external_model_example/agents_external.csv \
    --time 10.0 --seed 1
```

### Python Servers

Three reference implementations are provided in `Code/learning_modules/python_servers/`:

| File | Purpose |
|------|---------|
| `ml_server_passthrough.py` | Smoke-test: echoes the arm index unchanged. Use to verify socket connectivity. |
| `ml_server_pytorch.py` | PyTorch inference server. Load a pre-trained model and run forward passes at each agent step. |
| `ml_server_random.py` | Random action baseline. Samples a random arm each time, independent of the reward signal. |

### Wire Protocol

| Direction | Format |
|-----------|--------|
| C++ → Python | `uint32_t n_feat` header, then `n_feat x float32` feature vector |
| Python → C++ | 1 x `float32` — the selected arm index |

The default feature vector is `[arm_ix, reward, num_arms]` (3 floats). Custom feature vectors can be built by extending `ExternalModelClient::Query()` in `external_model_client.h`.

The server handles multiple simultaneous connections via `select()`, so a single server process can serve all agents in a multi-WLAN simulation.

For full ML architecture documentation (reward functions, action space, adding new algorithms), see [AIML.md](AIML.md).

---

## 10. Bug Fixes

The following bugs were found and corrected. They affect simulation output regardless of whether the new features are used.

| File | Bug | Effect | Fix |
|------|-----|--------|-----|
| `channel_bonding_methods.h` | `case 8` (160 MHz) lacked `break` — fell through to `case 4` and overwrote channel assignments | 160 MHz CB model silently used 80 MHz selection | Added `break` |
| `channel_bonding_methods.h` | `CB_PROB_UNIFORM_LOG2` had a duplicate `break` | Dead code | Removed extra `break` |
| `output_generation_methods.h` | `ComputeSimulationStatistics` was never called — aggregated stats always 0 for output cases 1, 3, 4, 9 | Simulation summary statistics were always zero | Stats now computed inside `GenerateScriptOutput` |
| `nack_methods.h` | `PACKET_LOST_OUTSIDE_CH_RANGE` case assigned the wrong loss reason (`PACKET_LOST_LOW_SIGNAL_AND_RX`) | Packet loss reason was misreported in logs and output | Correct reason now assigned |
| `node.h` | `power_condition` gate used `ConvertPower(PW_TO_DBM, …)` (pW/dBm mismatch) — `DetectSRTXOPInNavState` was never reached | Spatial reuse TXOP detection during NAV state was always disabled | Removed spurious conversion |
| `node_spatial_reuse_methods.h` | `DetectSRTXOPInNavState`: dBm vs. pW mismatch and unreliable `IsPacketLost` used for the SR check | Spatial reuse opportunity detection was unreliable | Replaced with `IdentifySpatialReuseOpportunity` + pW comparison |
| `input_loader.h` | STA channel bounds were read after `node_params` was populated (~50 lines later in the same loop) — bounds were always 0 | AP always capped TX to a single channel regardless of STA range | Read `IX_MIN_CH_ALLOWED` / `IX_MAX_CH_ALLOWED` directly into early variables before the link-logic block |
| `edca_methods.h` | AIFSN macros had a spurious `=` character; TXOP limit for BE/BK incorrectly treated as unlimited | EDCA AC differentiation broken; BE/BK could aggregate beyond a single PPDU | Renamed macros; TXOP=0 now correctly means single PPDU per TXOP transmission |
| `node_packet_methods.h` | `InitiateBurstPackets` added ~40 packets before TXOP-cap reduction — stale old-timestamped packets accumulated each TXOP for VO/VI | Artificial 2+ second delays for VO/VI traffic in full-buffer scenarios | Flush the entire buffer at TXOP start for `TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION` |
| `node_fsm_methods.h` | In `HandleStartTX_StateRxData` "NOT THE DESTINATION" path, `ComputeMaxInterference` used `channel_power` (raw path-loss, no BF gain) — AP_A's beamforming null toward STA_B1 was invisible to the SINR gate | In Co-BF scenarios where STA_B1 is geometrically closer to AP_A, the full un-nulled AP_A power caused a spurious "Collision by interferences!" and restarted STA_B1, preventing any ACK and collapsing BSS B throughput to 0 | When `notification.tx_info.beamforming_active`, interference is now summed from `power_received_per_node` (BF-corrected) instead of `channel_power`; same fix applied in `HandleStartTX_StateNav` |
| `node_fsm_methods.h` | Co-BF DATA from the peer AP could be treated as a collision at the STA in edge-case geometries | BSS throughput collapsed although the coordination handshake had deliberately set the STA's NAV | **Superseded in v4.2:** the temporary bypass that forced `loss_reason = PACKET_NOT_LOST` for same-group Co-BF DATA was removed. The STA now always runs a real SINR check, with the interference shaped by the peer's zero-forcing beam (`power_received_per_node`). With the v4.2 ZF fix, a well-placed null yields a high SINR, while a poor one (too few antennas, close or mirrored directions) causes a genuine loss |
| `node_spatial_reuse_methods.h` | DSO and NPCA DATA states were not excluded from the SR TXOP-detection gate — an AP in `STATE_TX_DATA_DSO`/`_NPCA` could misidentify a peer's secondary-subband DATA as an SR opportunity | In mixed DSO+NPCA scenarios the SR module attempted a concurrent transmission, breaking NPCA ACK reception and triggering cascading timeouts | `STATE_TX_DATA_DSO` and `STATE_TX_DATA_NPCA` added to the guard list that bypasses SR opportunity detection |
| `node_packet_methods.h` | In a 2-BSS CB_ALWAYS_MAX_LOG2 scenario with RTS/CTS, simultaneous backoff expiry allowed both APs to independently complete their own RTS/CTS exchange and arrive at `SendResponsePacket STATE_TX_DATA` in the same FIFO tick; the FIFO-loser's DATA overlapped the winner's exchange | Winner's STA received a DATA+DATA collision (SINR < 10 dB) → no ACK → ~10% AckTimeout at the winner AP | Added a full CCA re-check across `[current_left_channel, current_right_channel]` before calling `outportSelfStartTX`; the FIFO-loser aborts and calls `RestartNode` if any channel is busy; guard skips MAPC-coordinated APs where concurrent DATA is intentional |

---

## 11. Internal Refactoring Summary

The following structural changes were made to improve codebase maintainability. Observable simulation behaviour is unchanged for all existing scenarios.

### Methods and Structures Reorganization

- `Code/methods/` reorganized into subfolders: `agent/`, `channel/`, `mac/`, `mapc/`, `node/`, `utils/`
- `channel_bonding_methods.h` extracted from `power_channel_methods.h`
- `SimulationStats` struct replaces 19 module-scope globals in `output_generation_methods.h`
- Logging helpers consolidated in `methods/utils/logging_methods.h` with a canonical signature order
- `sprintf`/`strcat` replaced with `std::ostringstream` throughout output generation

### Node FSM Decomposition

`node.h` was reduced from approximately 5,400 lines to approximately 1,000 lines by extracting per-state handlers and data structures into dedicated files:

| Extracted unit | File |
|----------------|------|
| FSM state handlers | `Code/methods/node/node_fsm_methods.h` |
| Packet and TX logic | `Code/methods/node/node_packet_methods.h` |
| Backoff logic | `Code/methods/node/node_backoff_methods.h` |
| Spatial reuse decisions | `Code/methods/node/node_spatial_reuse_methods.h` |
| Statistics print/write | `Code/methods/node/node_statistics_methods.h` |
| Agent and configuration | `Code/methods/node/node_config_methods.h` |
| Node parameters struct | `Code/structures/node_parameters.h` |
| Statistics struct | `Code/structures/node_statistics.h` |
| Channel access state | `Code/structures/channel_access_state.h` |
| Spatial reuse state | `Code/structures/spatial_reuse_state.h` |
| Packet exchange sequence | `Code/structures/packet_exchange_sequence.h` |

A `ChannelAccessPolicy` function-pointer struct in `channel_access_methods.h` allows pluggable channel-selection strategies (CSMA/CA, Preamble Puncturing, DSO, NPCA) without modifying the main backoff loop.

### Bug Fixes in node.h

| Item | Fix |
|------|-----|
| Uninitialized `nav_collision` / `inter_bss_nav_collision` in `STATE_TX_DATA` | Initialized to `0` at declaration |
| `abs()` called on a `double` timestamp difference | Changed to `fabs()` |
| Buffer overflow: `own_file_path[32]` | Expanded to `[256]`; `sprintf` → `snprintf` |
| Self-assignment `node_logger.file = node_logger.file` | Changed to `= NULL` |
| ~310 lines of commented-out dead code | Removed |
| Typo `channel_max_intereference` | Renamed to `channel_max_interference` across 4 files |

---

## 12. Previous Release Notes

### Breaking Changes

* We have changed the way input information is passed to the simulator:
  * The `input_system` file has been deleted.
  * Additional information has been added to the `input_nodes` file.
  * A new file (`/Komondor/Code/config_models`) has been added, which defines which general models are used to describe the global environment (e.g., path-loss, adjacent channel interference, etc.). These models are typically not modified, but Komondor provides flexibility for testing different environmental cases.

* We have provided a first stable implementation of agents, based on the architectural elements defined in Wilhelmi, Francesc, et al. "A Flexible Machine Learning-Aware Architecture for Future WLANs." [arXiv preprint arXiv:1910.03510](https://arxiv.org/pdf/1910.03510.pdf) (2019).

### New Features

- First version of the RTOT algorithm for SR improvement in 802.11ax WLANs. Refer to Ropitault, Tanguy. "Evaluation of RTOT algorithm: A first implementation of OBSS_PD-based SR method for IEEE 802.11 ax." [2018 15th IEEE Annual Consumer Communications & Networking Conference (CCNC). IEEE](https://ieeexplore.ieee.org/stamp/stamp.jsp?arnumber=8319274), 2018.

### Improvements

- Extended the regression script with DCB use cases.
- Improved the way methods are separated.

### Bug Fixes

- Solved a crash related to agents' output log files.
- Fixed an error whereby transmit power was not being updated when bonding more than one channel for transmitting.

---
