/* Kom8ndor IEEE 802.11bn Simulator
 *
 * Copyright (c) 2026, Universitat Pompeu Fabra.
 * GNU GENERAL PUBLIC LICENSE
 * Version 3, 29 June 2007

 * Copyright (C) 2007 Free Software Foundation, Inc. <http://fsf.org/>
 * Everyone is permitted to copy and distribute verbatim copies
 * of this license document, but changing it is not allowed.
 * 
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the Institute nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE INSTITUTE AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE INSTITUTE OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 *
 * -----------------------------------------------------------------
 *
 * Author  : Sergio Barrachina-Muñoz and Francesc Wilhelmi
 * Created : 2016-12-05
 * Updated : $Date: 2017/03/20 10:32:36 $
 *           $Revision: 1.0 $
 *
 * -----------------------------------------------------------------
 * File description: this is the main Komondor file
 *
 * - This file contains all the macros used by the rest of the code
 */

/*
 * TERMINOLOGY CONVENTION (packet vs frame):
 *
 *   "packet" = A-MPDU: the aggregated data unit sent in a single transmission.
 *              Counted by data_packets_sent, data_packets_acked, data_packets_lost.
 *
 *   "frame"  = MPDU: an individual sub-frame within an A-MPDU.
 *              Counted by data_frames_acked.
 *              Aggregation level = data_frames_acked / data_packets_acked.
 *
 *   PACKET_TYPE_* constants name MAC frame types (DATA, ACK, RTS, CTS, etc.)
 *              despite the "PACKET_" prefix — this is a legacy naming convention.
 *
 *   "frame_length" in NodeParameters is the MPDU payload size in bits.
 *
 *   "num_packets_aggregated" in TxInfo counts MPDUs per A-MPDU (not A-MPDUs
 *              per transmission), i.e. it is really "num_frames_aggregated".
 */

// C++ macros
#define MIN_VALUE_C_LANGUAGE		0.000001				///> Minimum float value printable for default by C++ language
#define MIN_DOUBLE_VALUE_KOMONDOR	0.000000000000001		///> Minimum value accepted by Komondor
#define MILLI_VALUE					0.001					///> Milli value (10^-3)
#define MICRO_VALUE					0.000001				///> Micro value (10^-6)
#define NANO_VALUE					0.000000001				///> Nano value (10^-9)
#define PICO_VALUE					0.000000000001			///> Pico value (10^-12)
#define FEMTO_VALUE					0.000000000000001		///> Femto value (10^-15)
#define ATTO_VALUE					0.000000000000000001	///> Atto value (10^-18)

// Code parameters
#define FALSE 				0			///> Boolean: false
#define TRUE 				1			///> Boolean: true
#define INTEGER_SIZE		8			///> Size of an integer
#define CHAR_BUFFER_SIZE	1024		///> Size of system buffer

// Log hierarchy level to make output log file more readable
#define LOG_LVL1	""
#define LOG_LVL2	"  -"
#define LOG_LVL3	"    ·"
#define LOG_LVL4	"       +"
#define LOG_LVL5	"          *"

// Node states
#define STATE_UNKNOWN	-1	///> Unknown state (e.g. at the beginning of the simulation)
#define STATE_SENSING	0	///> Sensing the channel and decreasing backoff counter when possible according PD requirements
#define STATE_TX_DATA	1	///> Transmitting. Transmission are finished after the transmission duration established.
#define STATE_RX_DATA	2	///> Receiving a packet from other node.
#define STATE_WAIT_ACK	3	///> Waiting ACK
#define STATE_TX_ACK	4	///> Transmitting ACK
#define STATE_RX_ACK	5	///> Receiving ACK
#define STATE_TX_RTS	6	///> Transmitting RTS
#define STATE_TX_CTS	7	///> Transmitting CTS
#define STATE_RX_RTS	8	///> Receiving RTS
#define STATE_RX_CTS	9	///> Receiving CTS
#define STATE_WAIT_CTS	10	///> Waiting CTS packet
#define STATE_WAIT_DATA	11	///> Waiting Data after CTS
#define STATE_NAV		12	///> Virtual Carrier Sense (process only RTS and CTS)
#define STATE_SLEEP		13	///> Virtual Carrier Sense (process only RTS and CTS)
// MAPC coordination states
#define STATE_TX_ICF		14	///> Transmitting ICF (MAPC Initial Control Frame)
#define STATE_WAIT_ICR		15	///> Waiting ICR response after ICF
#define STATE_TX_TF			16	///> Transmitting Trigger Frame (TF)
#define STATE_RX_ICF		17	///> Receiving ICF (coordinated AP)
#define STATE_RX_ICR		18	///> Receiving ICR (coordinator AP)
#define STATE_TX_ICR		19	///> Transmitting ICR (coordinated AP)
#define STATE_WAIT_MU_RTS	20	///> Waiting MU-RTS/TXS from coordinator (Co-TDMA)
#define STATE_RX_MU_RTS		21	///> Receiving MU-RTS/TXS
#define STATE_WAIT_TF		22	///> Waiting TF from coordinator (Co-BF/Co-SR)
#define STATE_RX_TF			23	///> Receiving TF
#define STATE_TX_ACK_TF		24	///> Transmitting ACK TF (coordinator, Co-BF/Co-SR)
#define STATE_WAIT_ACK_TF	25	///> Waiting for ACK TF (coordinated AP and STAs, Co-BF/Co-SR)
// DSO (Dynamic Subband Operation) states
#define STATE_TX_DSO_ICF	26	///> AP transmitting the DSO ICF
#define STATE_RX_DSO_ICR	27	///> AP waiting for / receiving the ICR(s) of a DSO exchange
#define STATE_TX_DATA_DSO	28	///> AP transmitting the DATA of a DSO exchange
#define STATE_WAIT_ACK_DSO	29	///> AP waiting for the ACK(s)/BA(s) of a DSO exchange

// NPCA (Non-Primary Channel Access) states
#define STATE_TX_NPCA_ICF	30	///> AP transmitting the ICF that starts an NPCA exchange
#define STATE_RX_NPCA_ICR	31	///> AP waiting for ICR response on NPCA secondary channels
#define STATE_TX_DATA_NPCA	32	///> Transmitting DATA on NPCA channels
#define STATE_WAIT_ACK_NPCA	33	///> Waiting ACK after NPCA DATA
#define STATE_TX_NPCA_ICR	34	///> STA transmitting ICR response on NPCA secondary channels

// MAPC Co-TDMA TXOP sharing: CTS answering the MU-RTS/TXS (see PACKET_TYPE_CTS_MAPC)
#define STATE_TX_CTS_MAPC	35	///> Coordinated AP transmitting the CTS that answers the MU-RTS/TXS
#define STATE_WAIT_CTS_MAPC	36	///> Coordinator waiting for the CTS that answers its MU-RTS/TXS
#define STATE_RX_CTS_MAPC	37	///> Coordinator receiving the CTS that answers its MU-RTS/TXS

// Node types
#define NODE_TYPE_UNKWNOW	-1	///> Unknown (none) node type
#define NODE_TYPE_AP		0	///> Access Point
#define NODE_TYPE_STA		1	///> Station
#define NODE_TYPE_OTHER		2	///> Other kind of devices

// Logs
#define PRINT_LOG				0	///> Print logs per console
#define WRITE_LOG				1	///> Write log in file
#define SAVE_LOG_NONE			0	///> Don't save logs
#define SAVE_LOG				1	///> Save logs
#define LOG_HEADER_NODE_SIZE	30	///> Node log header size

// Information detail level to be displayed in logs
#define INFO_DETAIL_LEVEL_0		0
#define INFO_DETAIL_LEVEL_1		1
#define INFO_DETAIL_LEVEL_2		2
#define INFO_DETAIL_LEVEL_3		3

// Transmission initiated or finished
#define TX_INITIATED		0	///> Transmission is initiated ('inportSomeNodeStartTX()')
#define TX_FINISHED			1	///> Transmission is finished ('inportSomeNodeFinishTX()')
#define TX_NOT_POSSIBLE 	-1	///> Transmission is not possible
#define TX_DURATION_NONE	0 	///> No transmission duration for logical notifications

// Logical Nack reasons
#define PACKET_NOT_LOST					-1	///> Packet is not lost
#define PACKET_LOST_DESTINATION_TX		0	///> Destination was already transmitting when the transmission was attempted
#define PACKET_LOST_LOW_SIGNAL			1	///> Signal strength is not enough (< PD) to be decoded
#define PACKET_LOST_INTERFERENCE		2	///> There are interference signals greater than PD (collision)
#define PACKET_LOST_PURE_COLLISION		3	///> Two nodes transmitting to same destination with signal strengths enough to be decoded
#define PACKET_LOST_LOW_SIGNAL_AND_RX	4	///> Destination already receiving and new signal strength was not enough to be decoded
#define PACKET_LOST_SINR_PROB			5	///> Packet lost due to SINR probability (no longer assigned: a constant-PER drop is PACKET_LOST_CONSTANT_PER)
#define PACKET_ACK_LOST					6	///> ACK lost
#define PACKET_LOST_RX_IN_NAV			7	///> Received a packet when being in NAV state
#define PACKET_LOST_BO_COLLISION		8	///> Collision by simultaneous backoff
#define PACKET_LOST_OUTSIDE_CH_RANGE	9	///> Packet was transmitted outside the primary channel of the receiver
#define PACKET_LOST_CAPTURE_EFFECT		10	///> A new transmission made that the CE was not longer accomplished
#define PACKET_IGNORED_SPATIAL_REUSE	11	///> The transmission was ignored due to the spatial reuse operation
#define PACKET_LOST_CONSTANT_PER		12	///> Signal good enough to be decoded (SINR >= capture-effect threshold, power >= PD), but the DATA frame was dropped by the random draw against the node's constant PER (node CSV column "constant PER")

#define NUM_PACKET_LOST_REASONS			13	///> Number of reasons whereby a packet can be lost

// Destination and source node IDs
#define NODE_ID_NONE			-1
#define NODE_ID_MAPC_BROADCAST	-2	///> Group-addressed MAPC frames (ICF, TF, MU-RTS/TXS)
#define NODE_ID_DSO_MU			-3	///> Multi-user DSO frames (DSO ICF and DL MU PPDU): the users are listed in TxInfo
#define WLAN_ID_NONE			-1

// Packets
#define NO_PACKET_ID				-1		///> Packet without ID
#define MAX_PACKET_ID				645210	///> Maybe some day it is needed :D
#define PACKET_TYPE_DATA			0		///> Data packet type
#define PACKET_TYPE_ACK				1		///> ACK packet type
#define PACKET_TYPE_MCS_REQUEST		2		///> MCS request type
#define PACKET_TYPE_MCS_RESPONSE 	3 		///> MCS response type
#define PACKET_TYPE_RTS				4		///> RTS type
#define PACKET_TYPE_CTS				5		///> CTS type
// MAPC packets
#define PACKET_TYPE_ICF             6		///> MAPC trigger frame type
#define PACKET_TYPE_ICR             7		///> MAPC response frame type
#define PACKET_TYPE_TF              8       ///> MAPC trigger frame type
// TXOP sharing
#define PACKET_TYPE_MU_RTS_TXS		9		///> MU-RTS TXS type (grants coordinated AP TX slot)
#define PACKET_TYPE_ACK_TF			10		///> MAPC ACK Trigger Frame (coordinator triggers simultaneous ACKs, Co-BF/Co-SR)
// DSO packet types (distinct from MAPC ICF/ICR)
#define PACKET_TYPE_DSO_ICF		11		///> DSO ICF: starts a DSO exchange (multi-user: users and RUs in TxInfo)
#define PACKET_TYPE_DSO_ICR		12		///> DSO Initial Control Response: DSO subband only
#define PACKET_TYPE_NPCA_ICF	13		///> NPCA ICF: starts an NPCA exchange on the NPCA channels
#define PACKET_TYPE_NPCA_ICR	14		///> NPCA Initial Control Response
#define PACKET_TYPE_CTS_MAPC	15		///> CTS sent by the coordinated AP in response to the MU-RTS/TXS (Co-TDMA); kept apart from PACKET_TYPE_CTS so that it never enters the RTS/CTS logic
#define TRANSMISSION_MODE_NPCA	5		///> PacketExchangeSequence mode discriminator for NPCA
#define TRANSMISSION_MODE_DSO		4		///> PacketExchangeSequence mode discriminator for DSO

// Adaptive ACK suppression (prediction-based)
#define ACK_SUPPRESS_ENABLED		0		///> 1 = adaptive ACK suppression active; 0 = standard (always ACK)
#define ACK_SUPPRESS_THRESHOLD		0.95	///> EWMA success rate above which ACK is suppressed
#define ACK_SUPPRESS_EWMA_ALPHA		0.1		///> EWMA forgetting factor for new observations (weight of newest sample)
#define ACK_SUPPRESS_MIN_SAMPLES	5		///> Minimum ACK exchanges before suppression may activate

// Packet detect
#define PD_NOT_EXCEEDED	0	///> PD is not exceeded (primary channel is free)
#define PD_EXCEEDED		1	///> PD is exceeded

// Power units conversion
#define PW_TO_DBM		0	///> Convert pW to dBm
#define DBM_TO_PW		1	///> Convert dBm to pW
#define MW_TO_DBM		2	///> Convert mW to dBm
#define DBM_TO_MW		3	///> Convert dBm to mW
#define W_TO_DBW		4	///> Convert W to dBW
#define DBW_TO_W		5	///> Convert dBW to W
#define LINEAR_TO_DB	6	///> Convert Linear to dB
#define DB_TO_LINEAR	7	///> Convert dB to Linear

// Boundary channels
#define FIRST_TRUE_IN_ARRAY 		0	///> Search first element '1' in an array
#define LAST_TRUE_IN_ARRAY			1	///> Search last element '1' in an array
#define NUM_OPTIONS_CHANNEL_LENGTH	5	///> Number of options of channel lengths (1, 2, 4, 8, 16)

// Channel free - occupied
#define CHANNEL_OCCUPIED	0
#define CHANNEL_FREE		1

// Progress bar
#define PROGRESS_BAR_DELTA		5	///> Amount of percentage between two progress bar indicators
#define PROGRESS_BAR_DISPLAY 	1	///> Activate progress bar

// Timers
#define PAUSE_TIMER					0					///> Try to pause a timer (e.g. backoff)
#define RESUME_TIMER				1					///> Try to resume timer
#define MAX_NUM_RAND_TIME			1000				///> Max. number of time rand values
#define MAX_DIFFERENCE_SAME_TIME	MAX_NUM_RAND_TIME * PICO_VALUE	///> Max. difference for considering that two events occur at the same time
#define TIME_OUT_EXTRA_TIME			PICO_VALUE	///> TO is triggered when exceeded TIME_OUT_EXTRA_TIME

/* **********
 * * Models *
 * **********
 */

// Path-loss models
#define PATH_LOSS_LFS 				0		///> Free space - Calculator: https://www.pasternack.com/t-calculator-fspl.aspx
#define PATH_LOSS_OKUMURA_HATA 		1		///> Okumura-Hata model - Urban areas
#define PATH_LOSS_INDOOR 			2   	///> Indoor model (could suite an apartments building scenario)
#define PATH_LOSS_INDOOR_2 			3		///> Indoor model without variability
#define PATH_LOSS_SCENARIO_1_TGax	4		///> IEEE 802.11ax Scenario 1 (residential)
#define PATH_LOSS_SCENARIO_2_TGax	5		///> IEEE 802.11ax Scenario 2 (enterprise)
#define PATH_LOSS_SCENARIO_3_TGax	6		///> IEEE 802.11ax Scenario 3 (indoor BSS)
#define PATH_LOSS_SCENARIO_4_TGax	7		///> IEEE 802.11ax Scenario 4 (outdoor BSS)
#define PATH_LOSS_SCENARIO_4a_TGax	8		///> IEEE 802.11ax Scenario 4a (outdoor BSS + residential)
#define PATHLOSS_5GHZ_OFFICE_BUILDING	9	///> Office building indoor pathloss for 5 GHz
#define PATHLOSS_INROOM_LOSS_5250KHZ	10	///> In-room LoS for 5.25 GHz
#define PATHLOSS_ROOM_CORRIDOR_5250KHZ	11	///> Room-corridor for 5.25 GHz
#define PATHLOSS_TMB	12					///> 11ax for 5 GHz

#define PATH_LOSS_DISTANCE_BREAKPOINT_CHANNEL_B	5	///> Breakpoint distance for channel model B [m]

// Channel bonding model
#define CB_ONLY_PRIMARY				0	///> Only Primary Channel used if FREE
#define CB_SCB						1	///> SCB: if all channels are FREE, transmit. If not, generate a new backoff.
#define CB_SCB_LOG2					2	///> Log2 SCB:  if all channels accepted by the log2 mapping are FREE, transmit. If not, generate a new backoff.
#define CB_ALWAYS_MAX				3	///> Always-max (DCB): TX in all the free channels contiguous to the primary channel
#define CB_ALWAYS_MAX_LOG2			4	///> Log2 Always-max (DCB): TX in the larger channel range allowed by the log2 mapping
#define CB_PROB_UNIFORM_LOG2		5	///> Log2 probabilistic uniform: pick with same probabilty any available channel range
#define CB_PP_MAX_LOG2				6	///> Preamble Puncturing (802.11ax): log2 always-max with busy secondary channels punctured
#define CB_DSO_MAX_LOG2				7	///> DSO: post-backoff secondary subband scheduling

#define PP_MAX_PUNCTURED			2	///> Maximum number of secondary 20-MHz sub-channels that may be punctured in a PP PPDU

#define CHANNEL_AGGREGATION_CCA_SAME 0	///> Same CCA (e.g., -82 dBm) is applied to every 20-MHz channel
#define CHANNEL_AGGREGATION_CCA_11AX 1	///> Different CCA (i.e., -82, 79, -72...) is applied depending on primary and secondary

#define CCA_PRIMARY_20MHZ	    -82			///> CCA for primary channel of width 20 MHz (in 40 MHz)
#define CCA_SECONDARY_20MHZ	    -72			///> CCA for secondary channel of width 20 MHz (in 40 MHz)
#define CCA_PRIMARY_40MHZ	    -79			///> CCA for primary channel of width 40 MHz (in 80 MHz)
#define CCA_SECONDARY_40MHZ	    -69			///> CCA for primary channel of width 40 MHz (in 80 MHz)
#define CCA_PRIMARY_80MHZ	    -76			///> CCA for primary channel of width 80 MHz (in 160 MHz)
#define CCA_SECONDARY_80MHZ	    -66			///> CCA for primary channel of width 80 MHz (in 160 MHz)
#define CCA_PRIMARY_160MHZ	    -73			///> CCA for primary channel of width 160 MHz (in 320 MHz)
#define CCA_SECONDARY_160MHZ    -63			///> CCA for primary channel of width 160 MHz (in 320 MHz)

// Adjacent channel interference model
#define ADJACENT_CHANNEL_NONE		0	///> No adjacent channel interference
#define ADJACENT_CHANNEL_BOUNDARY	1	///> (RECOMMENDED) Boundary adjacent channel interference: only boundary channels (left and right) used in the TX affect the rest of channels
#define ADJACENT_CHANNEL_EXTREME	2	///> Extreme adjacent channel interference: ALL channels used in the TX affect the rest of channels

// Traffic model
#define TRAFFIC_FULL_BUFFER						0	///> Transmitters always have packets to transmit
#define TRAFFIC_POISSON							1	///> Traffic is generated randomly according to a Poisson distribution
#define TRAFFIC_DETERMINISTIC					2	///> Traffic is generated at fixed intervals
#define TRAFFIC_POISSON_BURST					3	///> Traffic is generated in bursts following a Poisson distribution
#define TRAFFIC_LLM_TOKENS						4	///> LLM token-generation traffic: inter-arrival bounded-uniform in [LLM_TRAFFIC_IAT_MIN_S, LLM_TRAFFIC_IAT_MAX_S] (see traffic_generator.h); frame size set via the standard packet_length column
#define TRAFFIC_LLM_TOKENS_BURSTY_REALISTIC	    5	///> LLM token-generation traffic: burst duration kept at its real length (10-60s, NOT divided by N), grounded in real LLM streaming-session figures; only per-token IAT and idle gap divided by N (see traffic_generator.h)
#define TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION	99	///> Transmitters always have the same packet pending to be transmitted

// Traffic types for QoS
#define AC_VO		0		///> Traffic type (Access Category) = Voice (VO)
#define AC_VI		1		///> Traffic type (Access Category) = Video (VI)
#define AC_BE		2		///> Traffic type (Access Category) = Best effort (BE)
#define AC_BK		3		///> Traffic type (Access Category) = Background (BK)
// New AC_AI added (not an 802.11 standard AC)
#define AC_AI		4		///> Traffic type (Access Category) = AI/LLM traffic (SIMULATION-ONLY, see above)
#define EDCA_NUM_ACS	5		///> Number of AC ids (VO, VI, BE, BK, AI)

// EDCA parameter sets (runtime table in edca_methods.h, profile via --edca <file>)
#define EDCA_SET_STA	0		///> Non-AP STA parameters (EDCA Parameter Set advertised by the AP)
#define EDCA_SET_AP		1		///> AP's own EDCA parameters
#define EDCA_NUM_SETS	2

// Channel access
// - https://howiwifi.com/2020/06/30/wireless-contention-mechanisms/
#define CW_MIN_AC_VO  4		///> Minimum CW for AC = VO (voice)
#define CW_MAX_AC_VO  16		///> Maximum CW for AC = VO (voice)
#define CW_MIN_AC_VI  16		///> Minimum CW for AC = VI (video)
#define CW_MAX_AC_VI  32		///> Maximum CW for AC = VI (video)
#define CW_MIN_AC_BE  32		///> Minimum CW for AC = BE (best-effort)
#define CW_MAX_AC_BE  1024		///> Maximum CW for AC = BE (best-effort)
#define CW_MIN_AC_BK  32		///> Minimum CW for AC = BK (background)
#define CW_MAX_AC_BK  1024		///> Maximum CW for AC = BK (background)
#define CW_MIN_AC_AI  8		    ///> Minimum CW for AC = AI (LLM traffic)
#define CW_MAX_AC_AI  64		///> Maximum CW for AC = AI (LLM traffic)

// AIFSN[AC]: number of slots added to SIFS to form AIFS[AC] = SIFS + AIFSN[AC]*SLOT_TIME
#define AIFSN_VO 2		///> AIFSN for AC = VO (voice)
#define AIFSN_VI 2		///> AIFSN for AC = VI (video)
#define AIFSN_BE 5		///> AIFSN for AC = BE (best-effort)
#define AIFSN_BK 7		///> AIFSN for AC = BK (background)
#define AIFSN_AI 4		///> AIFSN for AC = AI (SIMULATION-ONLY; between VI's 3 and BE's 5)

// EDCA TXOP limits per AC (IEEE 802.11-2020 Table 9-155, 5 GHz infrastructure BSS).
// A value of 0 means the AC is restricted to a SINGLE PPDU (or A-MPDU) per channel
// access — it does NOT mean unlimited channel time.  A value > 0 allows the station
// to chain multiple PPDUs within the TXOP window up to the stated duration.
// In Komondor's current single-PPDU-per-access model, TXOP=0 ACs are bounded only
// by IEEE_AX_MAX_PPDU_DURATION; TXOP>0 ACs additionally cap the A-MPDU data duration.
#define TXOP_LIMIT_AC_VO  (1504 * MICRO_VALUE)  ///> TXOP limit for VO: 1.504 ms
#define TXOP_LIMIT_AC_VI  (3008 * MICRO_VALUE)  ///> TXOP limit for VI: 3.008 ms
#define TXOP_LIMIT_AC_BE  0                      ///> TXOP limit for BE: single PPDU per access
#define TXOP_LIMIT_AC_BK  0                      ///> TXOP limit for BK: single PPDU per access
#define TXOP_LIMIT_AC_AI  0                      ///> TXOP limit for AI (SIMULATION-ONLY): single PPDU per access -- AI frames are small and light-load, no need for extended TXOPs

// Default access category when not specified in the input CSV
#define DEFAULT_TRAFFIC_TYPE  AC_BE

// Co-TDMA cross-AC slot sharing eligibility (Phase 2c, see
// input/ai_traffic_study/). A peer whose AC ranks the same or better than the
// coordinator's (rank_diff<=0 via GetAcPriorityRank, edca_methods.h) is
// always eligible. A lower-priority peer is eligible only if
// rank_diff <= the group's max rank gap; beyond that it's denied outright,
// zero overhead paid (Phase 0 behavior). This cutoff exists because sharing
// ANY nonzero amount costs a FIXED exchange overhead (extra ICR+MU-RTS+ACK+
// SIFS round trip) regardless of grant size, so a peer too far down the
// priority order isn't worth paying that for.
//
// This macro is only the DEFAULT: it's runtime-overridable per Co-TDMA group
// via the mapc config CSV's ExtraParams "max_rank_gap=<N>" key (see
// GenerateMapcConfiByReadingInputFile, input_loader.h, and
// Wlan::mapc_max_rank_gap, structures/wlan.h) -- "easily change with whom a
// node shares its TXOP" without recompiling. It remains the fallback used
// when a CO_TDMA group's ExtraParams doesn't set max_rank_gap explicitly.
//
// How MUCH an eligible peer gets is decided in ProceedAfterIcr
// (node_packet_methods.h): the coordinator's own need is protected in full
// first, then the peer gets the ENTIRE remainder under the ceiling (not a
// fraction of it -- Phase 2b's fixed/decaying-fraction formula was tried and
// measured to make things WORSE, not better: capping a busy peer's share to
// a small slice of the coordinator's own (often light) need still paid the
// full fixed overhead per grant for a tiny (~13us measured) payoff. See
// output/ai_traffic_study/rank_gap_ab/ for that A/B result.
//
// Gap=0 disables sharing entirely for lower-priority peers (same-or-better
// priority only, like Phase 0, but without Phase 0's wasted-allocation-on-
// denial bug). Gap=2 enables VO->AI sharing (rank_diff=2) and, as a side
// effect, VO->VI sharing too (rank_diff=1 -- the cutoff is a distance
// threshold, not an AC-pair rule, so it can't open one without the other).
// Sharing at all is only a plausible win for a coordinator with genuine idle
// capacity per TXOP (e.g. moderate-load Poisson traffic like VO here, not
// full-buffer): against a full-buffer legacy topology, gap>0 measured worse
// (AP_A's Co-TDMA throughput dropped 14.12->5.37 Mbps when sharing was made
// unconditional) because a chronically-saturated coordinator has no idle
// time to give away for free, so keep this at 0 for any full-buffer scenario.
#define COTDMA_PROPORTIONAL_MAX_RANK_GAP 2

// Protocols
#define INCREASE_CW 	1		///> Command to increase contention window
#define RESET_CW 		2		///> Command to reset the contention window

// CE Model
#define CE_DEFAULT			0	///>
#define CE_IEEE_802_11		1	///>

// Probability distribution types
#define PDF_UNIFORM			0	///> Uniform pdf
#define PDF_EXPONENTIAL		1	///> Exponential pdf
#define PDF_DETERMINISTIC	2	///> Deterministic (same value as mean)

// IEEE protocol
#define IEEE_NOT_SPECIFIED		0
#define IEEE_802_11_AX			1
#define IEEE_802_11_BE			2
#define IEEE_802_11_BN			3

// Backoff types
#define BACKOFF_DCF					    0
#define BACKOFF_EDCA					1
#define BACKOFF_TOKENIZED				2
#define BACKOFF_DETERMINISTIC_QUALCOMM	3
#define BACKOFF_REPEAT_BO 				4
#define BACKOFF_ECA						5
#define BACKOFF_SYNCHRONIZED 			6

// Token-based channel access
#define ADD_DEVICE_TO_LIST				1
#define REMOVE_DEVICE_FROM_LIST			2
#define TAKE_TOKEN						1
#define RELEASE_TOKEN					2
#define DEVICE_INACTIVE_FOR_TOKEN		0
#define DEVICE_ACTIVE_FOR_TOKEN			1

// Transmission mode
#define TRANSMISSION_MODE_NO_RTS_CTS    0
#define TRANSMISSION_MODE_RTS_CTS       1
#define TRANSMISSION_MODE_COTDMA        2
#define TRANSMISSION_MODE_COBF_COSR     3

/* *********************
 * * System parameters *
 * *********************
 */

// Physical parameters
#define SPEED_LIGHT			3*pow(10,8)	///> Speed of light [m/s]
#define NUM_CHANNELS_KOMONDOR	16   ///> Total number of frequency channels
#define CHANNEL_BW_MHZ			20	///> Bandwidth of a basic channel [MHz]
#define NOISE_LEVEL_DBM			-95	///> Noise level [dBm]
#define ANTENNA_RX_GAIN_DB 		0	///> Antenna receiption gain [dB]
#define ANTENNA_TX_GAIN_DB 		0	///> Antenna transmission gain [dB]

// MODULATION TYPES: https://en.wikipedia.org/wiki/IEEE_802.11ax
#define MODULATION_FORBIDDEN	-1
#define MODULATION_NONE			0
// Simulator MCS indices, sorted by rate (Mcs_array in structures/modulations.h is indexed
// with value - 1). They are NOT the IEEE 802.11bn UHR-MCS numbers, given in brackets.
#define MODULATION_BPSK_1_2		1	///> [UHR-MCS 0]
#define MODULATION_QPSK_1_2		2	///> [UHR-MCS 1]
#define MODULATION_QPSK_2_3		3	///> [UHR-MCS 17]
#define MODULATION_QPSK_3_4		4	///> [UHR-MCS 2]
#define MODULATION_16QAM_1_2	5	///> [UHR-MCS 3]
#define MODULATION_16QAM_2_3	6	///> [UHR-MCS 19]
#define MODULATION_16QAM_3_4	7	///> [UHR-MCS 4]
#define MODULATION_16QAM_5_6	8	///> [UHR-MCS 20]
#define MODULATION_64QAM_2_3	9	///> [UHR-MCS 5]
#define MODULATION_64QAM_3_4	10	///> [UHR-MCS 6]
#define MODULATION_64QAM_5_6	11	///> [UHR-MCS 7]
#define MODULATION_256QAM_2_3	12	///> [UHR-MCS 23]
#define MODULATION_256QAM_3_4	13	///> [UHR-MCS 8]
#define MODULATION_256QAM_5_6	14	///> [UHR-MCS 9]
#define MODULATION_1024QAM_3_4	15	///> [UHR-MCS 10]
#define MODULATION_1024QAM_5_6	16	///> [UHR-MCS 11]
#define MODULATION_4096QAM_3_4	17	///> [UHR-MCS 12]
#define MODULATION_4096QAM_5_6	18	///> [UHR-MCS 13]

// Application parameters
#define PACKET_BUFFER_SIZE		100		///> Size of the packets buffer

/* *****************
 * * IEEE 802.11ax *
 * *****************
 */

// --- PHY parameters ---

#define CST_DBM		-68

#define IEEE_AX_OFDM_SYMBOL_LEGACY			(4 * MICRO_VALUE)	///> Duration of an OFDM symbol in legacy mode
#define IEEE_AX_OFDM_SYMBOL_GI32_DURATION	(16 * MICRO_VALUE)	///> Duration of OFDM symbol (for guard interval 3.2) [s]
#define IEEE_AX_PHY_LEGACY_DURATION 		(20 * MICRO_VALUE)	///> Duration of legacy PHY header [s]
#define IEEE_AX_PHY_HE_SU_DURATION	 		(100 * MICRO_VALUE)	///> HE single-user preamble [s]

// #define IEEE_AX_PHY_HE_SU_DURATION	 		(32 * MICRO_VALUE)	///> HE single-user preamble [s]

// --- MAC parameters ---

#define SLOT_TIME	0.000009					///> Slot time unit [s]
#define SIFS 		(16 * MICRO_VALUE)			///> SIFS value
#define DIFS		(SIFS + (2 * SLOT_TIME))	///> DIFS value
#define PIFS		(SIFS + SLOT_TIME)			///> PIFS value
#define RX_PHY_START_DELAY	(25 * MICRO_VALUE)	///> RX PHY start delay: used in the NAV reset after an unanswered ICF or MU-RTS/TXS

#define IEEE_AX_SF_LENGTH				16					///> Service field length [bits]
#define IEEE_AX_MD_LENGTH				32					///> MPDU delimiter if packet aggregation is used [bits]

#define IEEE_AX_MH_LENGTH				320					///> MAC header including FCS [bits]
#define IEEE_AX_TB_LENGTH				18					///> Tail length [bits]
#define IEEE_AX_RTS_LENGTH				160					///> RTS length [bits]
#define IEEE_AX_CTS_LENGTH				112					///> CTS length [bits]
#define IEEE_AX_ACK_LENGTH				112					///> ACK length [bits]
//#define IEEE_AX_DATA_LENGTH				12000				///> DATA length [bits]
//#define IEEE_AX_APP_DATA_LENGTH			11728				///> DATA length [bits]
#define IEEE_AX_BACK_LENGTH				432					///> Block-ACK length [bits]
#define IEEE_AX_SU_SPATIAL_STREAMS		1					///> Number of spatial streams
// DSO constants
#define DSO_ICF_DURATION_US		52		///> DSO ICF duration, without the padding
#define DSO_SWITCH_TIME_US		 8		///> Padding at the end of the DSO ICF, during which the STA switches to its DSO subband
#define DSO_ICR_DURATION_US		28		///> DSO ICR duration
#define DSO_SWITCH_BACK_DELAY_US	 8		///> Time a STA takes to switch back to its primary subband
#define DSO_RX_PHY_START_DELAY_US	20		///> RX PHY start delay: the STA's end-of-exchange timeout is SIFS + slot + this delay
#define DSO_UL_MU_CS_ED_DBM		-62		///> Energy threshold (per 20 MHz channel) of the STA's carrier sense on its RU before sending the ICR
#define MAX_DSO_MU_USERS			8		///> Maximum number of STAs served in one multi-user DSO exchange
#define DSO_MU_RX_NONE				0		///> Multi-user DSO, AP: no ICR/BA from the user (yet)
#define DSO_MU_RX_OK				1		///> Receiving a decodable ICR/BA
#define DSO_MU_RX_BAD				2		///> Receiving an ICR/BA that cannot be decoded
#define DSO_MU_RX_DONE_OK			3		///> ICR/BA received
#define DSO_MU_RX_DONE_BAD			4		///> ICR/BA finished, not received
// Total DSO overhead before DATA: ICF(+padding)+SIFS+ICR+SIFS = (52+8)+16+28+16 = 120 us

// NPCA constants
#define NPCA_ICF_DURATION_US		52		///> NPCA ICF duration
#define NPCA_ICR_DURATION_US		28		///> NPCA ICR response duration
#define NPCA_SWITCH_TIME_US		 8		///> NPCA radio re-tune time (us)
// NPCA parameter defaults
#define NPCA_INIT_QSRC_DEFAULT			0	///> Initial NPCA retry stage: the NPCA CW starts at 2^stage * (CWmin + 1) - 1 (0 = CWmin)
#define NPCA_MIN_DUR_THRESHOLD_DEFAULT_US	100	///> NPCA Minimum Duration Threshold (us)
#define NPCA_SWITCHING_DELAY_DEFAULT_US		16	///> NPCA switching delay (us)
#define NPCA_SWITCH_BACK_DELAY_DEFAULT_US	16	///> NPCA switch back delay (us)

// CSV column index for dso_enabled (IX_TRAFFIC_TYPE=36 is already taken)
#define IX_DSO_ENABLED			37		///> Optional node CSV column: dso_enabled (0/1)
// NPCA CSV column indices (38-43)
#define IX_NPCA_ENABLED			38		///> Optional node CSV column: npca_enabled (0/1)
#define IX_NPCA_PRIMARY_CH		39		///> Optional: npca_primary_channel (-1 = auto)
#define IX_NPCA_MIN_DUR_THRESHOLD	40		///> Optional: npca_min_dur_threshold_us
#define IX_NPCA_SWITCHING_DELAY		41		///> Optional: npca_switching_delay_us
#define IX_NPCA_SWITCH_BACK_DELAY	42		///> Optional: npca_switch_back_delay_us
#define IX_NPCA_INIT_QSRC		43		///> Optional: npca_init_qsrc
#define IX_EDCA_PARAM_SET		44		///> Optional node CSV column: EDCA parameter set (0 = STA, 1 = AP); absent = by node type (AP -> 1, STA -> 0)
#define IX_MAX_RETRIES			45		///> Optional node CSV column: max_retries (0 = no retransmissions, legacy/default behavior)
#define DEFAULT_MAX_RETRIES		0		///> Default when the column is absent: no retransmissions (a lost frame is dropped permanently on first failure, same as before this feature existed)

#define IEEE_AX_MAX_PPDU_DURATION		(5484 * MICRO_VALUE)///> Maximum PPDU duration (limits the A-MPDU operation)

// TO BE DONE
#define IEEE_BE_MAX_SU_SPATIAL_STREAMS		16					///> Number of spatial streams 802.11be

#define MAC_HEADER						320 				///> Size of the MAC header (for data packets)

#define IEEE_BITS_OFDM_SYM_LEGACY 		24					///> Number of bits per symbol in the legacy OFDM operation

/* *****************************************
 * * NODES CAPABILITIES *
 * *****************************************
 */
#define MIN_TX_POWER_DBM 		1
#define MAX_TX_POWER_DBM 		20
#define MIN_SENSITIVITY_DBM 	-82
#define MAX_SENSITIVITY_DBM 	-62

/* *****************************************
 * * SPATIAL REUSE OPERATION IEEE 802.11ax *
 * *****************************************
 */
#define INTRA_BSS_FRAME		0		///> Frame type = Intra-BSS or legacy
#define NON_SRG_FRAME		1		///> Frame type = Inter-BSS with different SRG
#define SRG_FRAME			2		///> Frame type = Inter-BSS with same SRG
#define OBSS_PD_MIN			-82 	///> Minimum OBSS_PD (dBm)
#define OBSS_PD_MAX			-62 	///> Maximum OBSS_PD (dBm)
#define MAX_TX_PWR_SR		20		///> Maximum transmit power to be used during the SR operation (dBm)
#define TX_PWR_REF			21		///> TX PWR REF (dBm)

/* *****************************************
 * * MULTI-ACCESS POINT COORDINATION       *
 * *****************************************
 */
#define CO_SR       1
#define CO_BF       2
#define CO_TDMA     3
#define CO_RTWT     4
#define CO_CONPA    5

/* MAPC multi-group limits */
#define MAX_MAPC_GROUPS_PER_WLAN  8   ///> Max MAPC groups a single WLAN may belong to

/* *****************************************
 * * COORDINATED SPATIAL REUSE (Co-SR) IEEE 802.11bn *
 * *****************************************
 */
#define DEFAULT_COSR_TX_POWER_DBM	20.0	///> Default Co-SR TX power limit [dBm] (Static policy)
// Co-SR power limit scope (Static policy only)
//  * 0 = limit applied to both coordinating and coordinated APs (symmetric)
//  * 1 = limit applied to coordinated AP only (coordinating AP uses default TX power)
#define COSR_POWER_LIMIT_PEER_ONLY	1
// Co-SR power control mechanism, selected PER GROUP at runtime from the "power_mechanism"
#define COSR_POLICY_STATIC		0 ///> TX power cap read from the MAPC config CSV, no feasibility check (legacy)
#define COSR_POLICY_SELFISH		1 ///> Coordinator uses Pmax and peer capped by the coordinator based on the max. supported interference
#define COSR_POLICY_CONTINUOUS	2 ///> Jointly-optimal PF power allocation via ternary search on both APs
#define COSR_POLICY_DISCRETE	3 ///> Discretized closed form (push the free AP's power to the top of its capture-effect-feasible range)

#define COSR_FEASIBILITY_MARGIN_DB	0.5 ///> Safety margin added to assess SINR feasibility 

/* *****************************************
 * * COORDINATED TDMA (Co-TDMA) IEEE 802.11bn *
 * *****************************************
 */
/* MAPC TXOP split methods -- set per Co-TDMA group via the mapc config CSV's
 * ExtraParams column (e.g. "txop_split=remainder"); see GenerateMapcConfi-
 * ByReadingInputFile in input_loader.h. Defaults to TXOP_SPLIT_EQUAL when
 * unspecified, for backward compatibility with existing scenario CSVs. */
#define TXOP_SPLIT_EQUAL      0   ///> Literal 50/50 split for a same-or-better-priority peer; any lower-priority peer denied outright, ignoring COTDMA_PROPORTIONAL_MAX_RANK_GAP (simplest policy, historical default)
#define TXOP_SPLIT_REMAINDER  1   ///> Rank-gap-gated eligibility (COTDMA_PROPORTIONAL_MAX_RANK_GAP) + protect-coordinator's-own-need-then-give-the-entire-remainder sizing (Phase 2c, see input/ai_traffic_study/)

/* *****************************************
 * * BEAMFORMING                           *
 * ***************************************** */
#define BEAMFORMING_DISABLED        0   ///> Omnidirectional operation (no beamforming)
#define BEAMFORMING_ENABLED         1   ///> ULA beamforming active
#define MAX_BEAM_NULLS              4   ///> Maximum simultaneous null directions per TX
#define DEFAULT_BEAM_N_ELEMENTS     1   ///> Default number of ULA elements (1 = omni fallback)
#define DEFAULT_BEAM_D_SPACING      0.5 ///> Default element spacing [wavelengths]
#define DEFAULT_COBF_N_ELEMENTS     8   ///> ULA elements given to a Co-BF AP whose nodes file has no bf_* columns

/* *****************************************
 * * AGENTS OPERATION AND MACHINE LERANING *
 * *****************************************
 */

#define ORIGIN_AGENT	0		///> To determine the source of a received command/configuration (agent)
#define ORIGIN_AP		1		///> To determine the source of a received command/configuration (AP)
#define ORIGIN_CC		2		///> To determine the source of a received command/configuration (AP)

#define NUM_FEATURES_ACTIONS			5	///> Number of features considered (primary, PD, P_tx, Max bandwidth, CW max)

// Types of rewards
#define REWARD_TYPE_PACKETS_SUCCESSFUL	1	///> Packets sent
#define REWARD_TYPE_AVERAGE_THROUGHPUT 	2	///> Throughput
#define REWARD_TYPE_MIN_RSSI			3	///> Minimum RSSI received
#define REWARD_TYPE_MAX_DELAY			4	///> Maximum experienced delay
#define REWARD_TYPE_MIN_DELAY			5	///> Minimum experienced delay
#define REWARD_TYPE_AVERAGE_DELAY		6	///> Average experienced delay
#define REWARD_TYPE_CHANNEL_OCCUPANCY 	7	///> Average channel occupancy ratio

// Agent modes
#define AGENT_MODE_DECENTRALIZED 	0	///> Agents are independent entities that follow their own learning procedure
#define AGENT_MODE_COOPERATIVE		1	///> Agents combine local and distributed/centralized learning approaches
#define AGENT_MODE_CENTRALIZED		2	///> The learning operation is fully managed by a central controller

// Learning mechanisms allowed
#define MONITORING_ONLY		 			0
#define MULTI_ARMED_BANDITS 			1
#define GRAPH_COLORING					2
#define ACTION_BANNING					3
#define RTOT_ALGORITHM					4
#define CENTRALIZED_ACTION_BANNING		5
#define LEARNING_MECHANISM_EXTERNAL		7	///> Delegate to external Python ML server via Unix socket

// Type of reward computation method used
#define AVERAGE_REWARD 					0
#define OPTIMISTIC_ESTIMATE_REWARD		1

// Types of banning threshold adaptation
#define BANNING_THRESHOLD_STATIC        0
#define BANNING_THRESHOLD_LINEAR        1
#define BANNING_THRESHOLD_LOGARITHMIC   2

#define INCREASE_THRESHOLD   0
#define DECREASE_THRESHOLD   1

// Action-selection strategies (MABs)
#define STRATEGY_EGREEDY				1
#define STRATEGY_THOMPSON_SAMPLING		2
#define STRATEGY_UCB					3
#define STRATEGY_SEQUENTIAL             4

#define MAX_TIME_INFORMATION_VALID		10 ///> Maximum amount of time (in seconds) the information of the network is considered to be valid

// Levels of applicability for configurations computed by agents / central controller
#define CONFIGURATION_SUGGESTED 		0
#define CONFIGURATION_RECOMMENDED 		1
#define CONFIGURATION_REQUIRED			2

// Modes of the Central Controller (CC)
#define CC_MODE_PASSIVE		0
#define CC_MODE_ACTIVE		1

// Types of commands that the CC can send to agents
#define REQUEST_CONFIGURATION_PERFORMANCE 	0
#define UPDATE_REWARD						1
#define UPDATE_CONFIGURATION				2
#define STOP_ACTING							3
#define RESUME_ACTIVITY						4
#define MODIFY_ITERATION_TIME				5
#define BAN_CONFIGURATION					6
#define UNBAN_CONFIGURATION					7
#define COMMUNICATION_UPON_TRIGGER			8
#define COMMUNICATION_AUTOMATIC				9

// Clustering approaches for grouping agents / BSSs
#define CLUSTER_ALL				0
#define CLUSTER_BY_CCA			1
#define CLUSTER_BY_DISTANCE		2

// Shared performance metrics
#define MAX_MIN_PERFORMANCE			1
#define PROP_FAIRNESS_PERFORMANCE	2
#define AVERAGE_PERFORMANCE			3
#define HYBRID_SELFISH_COOPERATIVE	4

/* ********************************************
 * * INPUT/OUTPUT FILES AND CONSOLE ARGUMENTS *
 * ********************************************
 */

// CONSOLE ARGUMENTS
#define NUM_FULL_ARGUMENTS_CONSOLE				12		///> Number of arguments entered per console corresponding to full config
#define NUM_FULL_ARGUMENTS_CONSOLE_NO_AGENTS	9		///> Number of arguments entered per console corresponding to full config (NO AGENTS)
#define NUM_FULL_ARGUMENTS_CONSOLE_MAPC_NO_AGENTS 10    ///> Number of arguments entered per console corresponding to full config with MAPC (NO AGENTS)
#define NUM_PARTIAL_ARGUMENTS_CONSOLE			4		///> Number of arguments entered per console corresponding to partial config
#define NUM_PARTIAL_ARGUMENTS_SCRIPT			5		///> Number of arguments entered per script corresponding to partial config

#define IX_SYSTEM_INPUT_FILE		1
#define IX_NODES_INPUT_FILE			2
#define IX_SCRIPT_OUTPUT_FILENAME	3
#define IX_SIMULATION_CODE			4
#define IX_WRITE_SYSTEM_LOGS		5
#define IX_WRITE_NODE_LOGS			6
#define IX_PRINT_SYSTEM_LOGS		7
#define IX_PRINT_NODE_LOGS			8
#define IX_SIMULATION_TIME			9
#define IX_RANDOM_SEED				10

#define IX_MAPC_GROUP_ID     1
#define IX_MAPC_METHOD       2
#define IX_MAPC_AP_IDS       3
#define IX_MAPC_EXTRA_PARAM  4	///> Generic "key=value,key2=value2" list, parsed per-scheme (see ParseMapcExtraParams in input_loader.h)

#define DEFAULT_SCRIPT_FILENAME		"./output/script_output.txt"
#define DEFAULT_SIMULATION_CODE		"DEFAULT_SIM"
#define DEFAULT_WRITE_SYSTEM_LOGS	0
#define DEFAULT_WRITE_NODE_LOGS		0
#define DEFAULT_PRINT_SYSTEM_LOGS	1
#define DEFAULT_PRINT_NODE_LOGS		1

// InitializeVariables defaults (node.h)
#define DEFAULT_BURST_RATE					10		///> Default burst rate [bursts/s]
#define DEFAULT_BASE_BACKOFF_DETERMINISTIC	5		///> Default base backoff for deterministic mode
#define DEFAULT_LAST_MEASUREMENTS_WINDOW	10.0	///> Default observation window for last-N-seconds stats [s]

// File types
#define FILE_TYPE_UNKNOWN		-1
#define FILE_TYPE_APS			0
#define FILE_TYPE_NODES			1
#define FILE_NAME_CODE_NODES	"nodes"

// Nodes file
#define IX_NODE_CODE				1
#define IX_NODE_TYPE				2
#define IX_WLAN_CODE				3
#define IX_POSITION_X				4
#define IX_POSITION_Y				5
#define IX_POSITION_Z				6
#define IX_CENTRAL_FREQ				7
#define IX_CHANNEL_BONDING_MODEL	8
#define IX_PRIMARY_CHANNEL			9
#define IX_MIN_CH_ALLOWED			10
#define IX_MAX_CH_ALLOWED			11
#define IX_TX_POWER_DEFAULT			12
#define IX_PD_DEFAULT				13
#define IX_TRAFFIC_MODEL			14
#define IX_TRAFFIC_LOAD				15
#define IX_PACKET_LENGTH			16
#define IX_NUM_PACKETS_AGG			17
#define IX_CAPTURE_EFFECT_MODEL		18
#define IX_CAPTURE_EFFECT_THR		19
#define IX_CONSTANT_PER				20
#define IX_PIFS_ACTIVATED			21
#define IX_BACKOFF_TYPE				22
#define IX_CW_ADAPTATION_FLAG		23
#define IX_CW_MIN_DEFAULT			24
#define IX_CW_MAX_DEFAULT			25
#define IX_CW_STAGE_MAX				26
#define IX_RTS_CTS_ENABLED			27	///> 1 = 4-way RTS/CTS/DATA/ACK, 0 = 2-way DATA/ACK only
#define IX_BSS_COLOR				28
#define IX_SRG						29
#define IX_NON_SRG_OBSS_PD			30
#define IX_SRG_OBSS_PD				31
#define IX_BF_ENABLED				32	///> Beamforming enabled flag (0=omni, 1=active)
#define IX_BF_N_ELEMENTS			33	///> Number of ULA antenna elements
#define IX_BF_D_SPACING				34	///> Element spacing [wavelengths]
#define IX_BF_AZ_MAIN_DEG			35	///> Main beam azimuth [deg] (initial/static value)
#define IX_TRAFFIC_TYPE				36	///> EDCA access category (0=VO,1=VI,2=BE,3=BK,4=AI); optional, defaults to AC_BE

// Agents file
#define IX_AGENT_WLAN_CODE				1
#define IX_COMMUNICATION_LEVEL			2
#define IX_AGENT_TIME_BW_REQUESTS		3
#define IX_AGENT_CHANNEL_VALUES			4
#define IX_AGENT_PD_VALUES				5
#define IX_AGENT_TX_POWER_VALUES		6
#define IX_AGENT_MAX_BANDWIDTH			7
#define IX_AGENT_CW_VALUES				8	///> List of CW max values [slots] (CW min is kept at 0 when set by an agent)
#define IX_AGENT_TYPE_OF_REWARD			9
#define IX_AGENT_LEARNING_MECHANISM		10
#define IX_AGENT_SELECTED_STRATEGY 		11
#define IX_AGENT_SOCKET_PATH			12	///> Unix socket path for LEARNING_MECHANISM_EXTERNAL (optional; default /tmp/komondor_ml.sock)

/* *********************
 * * LOG TYPE ENCODING *
 * *********************
 */

// TODO

// Setup() - A

// Start() - B
#define LOG_B00 "B00" 	///> other option: #define LOG_B00 "B00: Start() starts"
#define LOG_B01 "B01"	///> Start() ends
#define LOG_B02 "B02"
#define LOG_B03 "B03"
#define LOG_B04 "B04"
#define LOG_B05 "B05"
#define LOG_B06 "B06"
#define LOG_B07 "B07"
#define LOG_B08 "B08"
#define LOG_B09 "B09"
#define LOG_B10 "B10"
#define LOG_B11 "B11"
#define LOG_B12 "B12"
#define LOG_B13 "B13"
#define LOG_B14 "B14"
#define LOG_B15 "B15"
#define LOG_B16 "B16"

// Stop() - C
#define LOG_C00 "C00"	///> Stop() starts
#define LOG_C01 "C01"	///> Stop() ends
#define LOG_C02 "C02"	///> Statistics: Time...
#define LOG_C03 "C03"
#define LOG_C04 "C04"
#define LOG_C05 "C05"
#define LOG_C06 "C06"
#define LOG_C07 "C07"
#define LOG_C08 "C08"
#define LOG_C09 "C09"
#define LOG_C10 "C10"
#define LOG_C11 "C11"
#define LOG_C12 "C12"
#define LOG_C13 "C13"
#define LOG_C14 "C14"
#define LOG_C15 "C15"
#define LOG_C16 "C16"

// InportSomeNodeStartTX() - D
#define LOG_D00 "D00"
#define LOG_D01 "D01"
#define LOG_D02 "D02"
#define LOG_D03 "D03"
#define LOG_D04 "D04"
#define LOG_D05 "D05"
#define LOG_D06 "D06"
#define LOG_D07 "D07"
#define LOG_D08 "D08"
#define LOG_D09 "D09"
#define LOG_D10 "D10"
#define LOG_D11 "D11"
#define LOG_D12 "D12"
#define LOG_D13 "D13"
#define LOG_D14 "D14"
#define LOG_D15 "D15"
#define LOG_D16 "D16"
#define LOG_D17 "D17"
#define LOG_D18 "D18"
#define LOG_D19 "D19"
#define LOG_D20 "D20"
#define LOG_D21 "D21"
#define LOG_D22 "D22"

// InportSomeNodeFinishTX() - E
#define LOG_E00 "E00"
#define LOG_E01 "E01"
#define LOG_E02 "E02"
#define LOG_E03 "E03"
#define LOG_E04 "E04"
#define LOG_E05 "E05"
#define LOG_E06 "E06"
#define LOG_E07 "E07"
#define LOG_E08 "E08"
#define LOG_E09 "E09"
#define LOG_E10 "E10"
#define LOG_E11 "E11"
#define LOG_E12 "E12"
#define LOG_E13 "E13"
#define LOG_E14 "E14"
#define LOG_E15 "E15"
#define LOG_E16 "E16"
#define LOG_E17 "E17"
#define LOG_E18 "E18"
#define LOG_E19 "E19"
#define LOG_E20 "E20"
#define LOG_E21 "E21"
#define LOG_E22 "E22"
#define LOG_E23 "E23"

// endBackoff() - F
#define LOG_F00 "F00"
#define LOG_F01 "F01"
#define LOG_F02 "F02"
#define LOG_F03 "F03"
#define LOG_F04 "F04"
#define LOG_F05 "F05"
#define LOG_F06 "F06"
#define LOG_F07 "F07"
#define LOG_F08 "F08"
#define LOG_F09 "F09"
#define LOG_F10 "F10"
#define LOG_F11 "F11"
#define LOG_F12 "F12"
#define LOG_F13 "F13"
#define LOG_F14 "F14"
#define LOG_F15 "F15"
#define LOG_F16 "F16"

// myTXFinished() - G
#define LOG_G00 "G00"
#define LOG_G01 "G01"
#define LOG_G02 "G02"
#define LOG_G03 "G03"
#define LOG_G04 "G04"
#define LOG_G05 "G05"
#define LOG_G06 "G06"
#define LOG_G07 "G07"
#define LOG_G08 "G08"
#define LOG_G09 "G09"
#define LOG_G10 "G10"
#define LOG_G11 "G11"
#define LOG_G12 "G12"
#define LOG_G13 "G13"
#define LOG_G14 "G14"
#define LOG_G15 "G15"
#define LOG_G16 "G16"

// inportNackReceived() - H
#define LOG_H00 "H00"
#define LOG_H01 "H01"
#define LOG_H02 "H02"
#define LOG_H03 "H03"
#define LOG_H04 "H04"
#define LOG_H05 "H05"
#define LOG_H06 "H06"
#define LOG_H07 "H07"
#define LOG_H08 "H08"
#define LOG_H09 "H09"
#define LOG_H10 "H10"
#define LOG_H11 "H11"
#define LOG_H12 "H12"
#define LOG_H13 "H13"
#define LOG_H14 "H14"
#define LOG_H15 "H15"
#define LOG_H16 "H16"

#define LOG_I00 "I00"
#define LOG_I01 "I01"
#define LOG_I02 "I02"
#define LOG_I03 "I03"
#define LOG_I04 "I04"
#define LOG_I05 "I05"
#define LOG_I06 "I06"
#define LOG_I07 "I07"
#define LOG_I08 "I08"
#define LOG_I09 "I09"
#define LOG_I10 "I10"
#define LOG_I11 "I11"
#define LOG_I12 "I12"
#define LOG_I13 "I13"
#define LOG_I14 "I14"
#define LOG_I15 "I15"
#define LOG_I16 "I16"

// Informative logs - Z
#define LOG_Z00 "Z00"	// Node info
#define LOG_Z01 "Z01"
#define LOG_Z02 "Z02"
#define LOG_Z03 "Z03"
#define LOG_Z04 "Z04"
#define LOG_Z05 "Z05"
#define LOG_Z06 "Z06"
#define LOG_Z07 "Z07"
#define LOG_Z08 "Z08"
#define LOG_Z09 "Z09"
#define LOG_Z10 "Z10"
#define LOG_Z11 "Z11"
#define LOG_Z12 "Z12"
#define LOG_Z13 "Z13"
#define LOG_Z14 "Z14"
#define LOG_Z15 "Z15"
#define LOG_Z16 "Z16"
