/* Kom8ndor IEEE 802.11bn Simulator
 *
 * Copyright (c) 2026, Universitat Pompeu Fabra.
 * GNU GENERAL PUBLIC LICENSE
 * Version 3, 29 June 2007
 */

/**
 * node_timeout_methods.h: ACK, CTS, DATA, and NAV timeout handler implementations.
 *
 * NOTE: This file is an implementation fragment. It must be included from node.h
 *   after the Node class definition, not included directly.
 *
 * Functions defined here:
 *   - Node::AckTimeout
 *   - Node::CtsTimeout
 *   - Node::DataTimeout
 *   - Node::NavTimeout
 */

#ifndef NODE_TIMEOUT_METHODS_H
#define NODE_TIMEOUT_METHODS_H

/**
 * Handle the ACK timeout. It is called when ACK timeout is triggered.
 */
void Node :: AckTimeout(trigger_t &){

	current_tx_duration += SIFS + TIME_OUT_EXTRA_TIME;		// Add ACK timeout to tx_duration

	for(int c = current_left_channel; c <= current_right_channel; ++c){
		node_stats.total_time_transmitting_per_channel[c] += SIFS + TIME_OUT_EXTRA_TIME;
		// Measurements in the last part of the simulation
		if (SimTime() > (node_params.simulation_time_komondor - node_stats.last_measurements_window)) {
			node_stats.last_total_time_lost_per_channel[c] += SIFS + TIME_OUT_EXTRA_TIME;
		}
	}

	// Retransmissions (node_params.max_retries, IX_MAX_RETRIES), counted per packet:
	// packets that still have retries left stay queued for another attempt, the others
	// are dropped (FailPacketsInFlight). The attempt counts as a permanent loss
	// (data_packets_lost) if at least one of its packets was dropped. The CW is increased
	// on every failed attempt, including the one that drops a packet.
	int _num_retained = 0;
	int _num_dropped = FailPacketsInFlight(&_num_retained);
	int _count_as_lost = (_num_dropped > 0 || _num_retained == 0);

	HandlePacketLoss(PACKET_TYPE_DATA, node_stats.total_time_lost_in_num_channels, node_stats.total_time_lost_per_channel,
		node_stats.data_packets_lost, node_stats.rts_cts_lost, &node_stats.data_packets_lost_per_sta, &node_stats.rts_cts_lost_per_sta, current_right_channel,
		current_left_channel,current_tx_duration, node_params.node_id, current_destination_id, _count_as_lost);

	// Update EWMA: ACK timed out — link quality drop for this destination
	if (current_destination_id >= 0
			&& current_destination_id < node_params.total_nodes_number) {
		ack_success_ewma[current_destination_id] =
			(1.0 - ACK_SUPPRESS_EWMA_ALPHA) * ack_success_ewma[current_destination_id]
			+ ACK_SUPPRESS_EWMA_ALPHA * 0.0;
		++ack_exchange_count[current_destination_id];
	}

	// Update performance_report measurements (performance_report is not passed to HandlePacketLoss)
	performance_report.total_time_lost_in_num_channels[(int)log2(current_right_channel - current_left_channel + 1)] += current_tx_duration;
	for(int c = current_left_channel; c <= current_right_channel; ++c){
		performance_report.total_time_lost_per_channel[c] += current_tx_duration;
	}
	if (_count_as_lost) performance_report.data_packets_lost++;

	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s  ACK TIMEOUT! Data packet %d: %d packet(s) kept for a retry, %d dropped (max_retries = %d)\n",
		SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL4,
		packet_id, _num_retained, _num_dropped, node_params.max_retries);

	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s Handling contention window\n",
		SimTime(), node_params.node_id, node_state, LOG_D08, LOG_LVL4);
	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s From CW = [%d-%d], b = %d, m = %d\n",
		SimTime(), node_params.node_id, node_state, LOG_D08, LOG_LVL5,
		ca_state.current_cw_min, ca_state.current_cw_max, ca_state.cw_stage_current, node_params.cw_stage_max);
	// The CW only must be changed when ACK received or loss detected.
	HandleContentionWindow(
		node_params.cw_adaptation, INCREASE_CW, &ca_state.deterministic_bo_active, &ca_state.current_cw_min, &ca_state.current_cw_max, &ca_state.cw_stage_current,
		node_params.cw_min_default, node_params.cw_max_default, node_params.cw_stage_max, distance_to_token, node_params.backoff_type, current_traffic_type, node_params.edca_param_set);

	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s To CW = [%d-%d], b = %d, m = %d\n",
		SimTime(), node_params.node_id, node_state, LOG_D08, LOG_LVL5,
		ca_state.current_cw_min, ca_state.current_cw_max, ca_state.cw_stage_current, node_params.cw_stage_max);

	RestartNode(TRUE);
}

/**
 * Handle the CTS timeout. It is called when CTS timeout is triggered (after sending RTS).
 */
void Node :: CtsTimeout(trigger_t &){

	// MAPC Co-TDMA: no CTS answered the MU-RTS/TXS. The coordinator's own DATA was
	// already acknowledged, so no packet is affected and the CW is unchanged: the
	// sharing attempt simply failed.
	if (node_state == STATE_WAIT_CTS_MAPC) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s CTS TIMEOUT after MU-RTS/TXS (N%d did not answer). Restarting.\n",
			SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL2, mapc_selected_peer_id);
		++node_stats.num_cts_mapc_timeouts;
		++mapc_current_peer_idx;
		RestartNode(FALSE);
		return;
	}

	// MAPC Co-TDMA: ICR timeout — coordinated AP did not reply to ICF.
	// The TXOP was grabbed fairly; continue with solo DATA instead of wasting it.
	if (node_state == STATE_WAIT_ICR
			&& wlan.mapc_enabled
			&& wlan.mapc_method_ids[mapc_active_group_idx] == CO_TDMA) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s ICR timeout (N%d did not reply to ICF). Continuing TXOP solo.\n",
			SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL2, mapc_selected_peer_id);
		mapc_peer_has_data = FALSE;
		mapc_peer_icr_timed_out = TRUE; // lost ICR, not a genuine empty-queue report -- see mapc_peer_icr_timed_out in node.h
		++node_stats.num_mapc_slots_denied_icr_timeout;
		ProceedAfterIcr();
		return;
	}

	if (node_state == STATE_RX_DSO_ICR) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s DSO: ICR TIMEOUT (N%d did not answer the DSO ICF)\n",
			SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL2, current_destination_id);
	}

	// Retransmissions: see the matching comment in AckTimeout. An RTS/CTS (or ICF/ICR)
	// failure also counts as a failed attempt for the packets it was protecting.
	int _num_retained = 0;
	int _num_dropped = FailPacketsInFlight(&_num_retained);
	int _count_as_lost = (_num_dropped > 0 || _num_retained == 0);

	HandlePacketLoss(PACKET_TYPE_CTS, node_stats.total_time_lost_in_num_channels, node_stats.total_time_lost_per_channel,
		node_stats.data_packets_lost, node_stats.rts_cts_lost, &node_stats.data_packets_lost_per_sta, &node_stats.rts_cts_lost_per_sta, current_right_channel,
		current_left_channel,current_tx_duration, node_params.node_id, current_destination_id, _count_as_lost);
	if (_count_as_lost) performance_report.rts_cts_lost++;

	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s ---------------------------------------------\n",
		SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL1);
	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s CTS TIMEOUT! %d packet(s) kept for a retry, %d dropped (max_retries = %d)\n",
		SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL2,
		_num_retained, _num_dropped, node_params.max_retries);

	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s Handling contention window\n",
		SimTime(), node_params.node_id, node_state, LOG_D08, LOG_LVL4);
	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s From CW = [%d-%d], b = %d, m = %d\n",
		SimTime(), node_params.node_id, node_state, LOG_D08, LOG_LVL5,
		ca_state.current_cw_min, ca_state.current_cw_max, ca_state.cw_stage_current, node_params.cw_stage_max);
	// The CW only must be changed when ACK received or loss detected.
	HandleContentionWindow(
		node_params.cw_adaptation, INCREASE_CW, &ca_state.deterministic_bo_active, &ca_state.current_cw_min, &ca_state.current_cw_max, &ca_state.cw_stage_current,
		node_params.cw_min_default, node_params.cw_max_default, node_params.cw_stage_max, distance_to_token, node_params.backoff_type, current_traffic_type, node_params.edca_param_set);

	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s To CW = [%d-%d], b = %d, m = %d\n",
		SimTime(), node_params.node_id, node_state, LOG_D08, LOG_LVL5,
		ca_state.current_cw_min, ca_state.current_cw_max, ca_state.cw_stage_current, node_params.cw_stage_max);

	// Update TX time statistics (loss only; transmitting counters are handled by RestartNode)
	node_stats.total_time_lost_in_num_channels[(int)log2(current_right_channel - current_left_channel + 1)] += current_tx_duration;
	performance_report.total_time_lost_in_num_channels[(int)log2(current_right_channel - current_left_channel + 1)] += current_tx_duration;

	for(int c = current_left_channel; c <= current_right_channel; ++c){
		node_stats.total_time_lost_per_channel[c] += current_tx_duration;
		performance_report.total_time_lost_per_channel[c] += current_tx_duration;
		// Measurements in the last part of the simulation
		if (SimTime() > (node_params.simulation_time_komondor - node_stats.last_measurements_window)) {
			node_stats.last_total_time_lost_per_channel[c] += current_tx_duration;
		}
	}

	RestartNode(TRUE);
}

/**
 * Handle the Data timeout. It is called when data timeout (after sending CTS) is triggered.
 */
void Node :: DataTimeout(trigger_t &){

	// In MAPC STATE_WAIT_TF the timeout means the TF frame from the coordinator did not arrive;
	// this is not a DATA/RTS-CTS loss for this node, so skip packet-loss accounting.
	if (node_state != STATE_WAIT_TF && node_state != STATE_WAIT_ACK_TF) {
		HandlePacketLoss(PACKET_TYPE_CTS, node_stats.total_time_lost_in_num_channels, node_stats.total_time_lost_per_channel,
			node_stats.data_packets_lost, node_stats.rts_cts_lost, &node_stats.data_packets_lost_per_sta, &node_stats.rts_cts_lost_per_sta, current_right_channel,
			current_left_channel,current_tx_duration, node_params.node_id, current_destination_id);
	}

	node_stats.total_time_lost_in_num_channels[(int)log2(current_right_channel - current_left_channel + 1)] += current_tx_duration;
	performance_report.total_time_lost_in_num_channels[(int)log2(current_right_channel - current_left_channel + 1)] += current_tx_duration;


	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s DATA TIMEOUT! (state=%d)\n",
		SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL4, node_state);

	// Sergio on 20/09/2017. CW only must be changed when ACK received or loss detected.

	RestartNode(TRUE);
}

/**
 * NAV reset after an unanswered ICF or MU-RTS/TXS: a node whose NAV was last set by such a
 * frame may reset it if no frame starts within 2*SIFS + response (ICR / CTS) + RX PHY start
 * delay + 2*slot after its end, i.e., the exchange it announced did not take place. Armed in InportSomeNodeFinishTX,
 * cancelled in InportSomeNodeStartTX when a frame is detected.
 */
void Node :: NavReset(trigger_t &){
	if (node_state != STATE_NAV
			|| nav_notification.source_id != nav_reset_ref_source
			|| nav_notification.packet_id != nav_reset_ref_packet_id
			|| nav_notification.packet_type != nav_reset_ref_type) return;
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s NAV RESET: no frame followed the %s from N%d\n",
		SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL2,
		(nav_reset_ref_type == PACKET_TYPE_ICF) ? "ICF" : "MU-RTS/TXS", nav_reset_ref_source);
	// End the NAV now, through the usual NAV timeout path
	trigger_inter_bss_NAV_timeout.Cancel();
	trigger_NAV_timeout.Cancel();
	trigger_NAV_timeout.Set(SimTime());
}

/**
 * Handle the NAV timeout. It is called when NAV timeout is triggered.
 */
void Node :: NavTimeout(trigger_t &){

	LOGS(node_params.save_node_logs,node_logger.file, "\n **********************************************************************\n");

	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s NAV TIMEOUT!\n",
		SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL1);

	node_stats.time_in_nav = node_stats.time_in_nav + (SimTime() - node_stats.last_time_not_in_nav);

	// NPCA: the NAV set by the OBSS PPDU on the BSS primary does not interrupt an ongoing
	// NPCA exchange (ICF/ICR/DATA/ACK), which ends with RestartNode (back to the BSS primary).
	// The NPCA time is over, though: expire NPCA_TIMER now, so that NpcaSwitchBack runs as
	// soon as the exchange is no longer active (e.g. after an AP's ICR timeout).
	if (npca_txop_active) {
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s NAV timeout during an NPCA exchange: ignored\n",
			SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL3);
		if (npca_on_npca_channel) trigger_npca_timer.Set(FixTimeOffset(SimTime(), 13, 12));
		return;
	}
	// Otherwise, the end of that NAV (the OBSS TXOP) ends the stay on the NPCA channel:
	// switch back to the BSS primary now (NpcaSwitchBack resumes the stored backoff)
	if (npca_on_npca_channel) {
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s NAV timeout on the NPCA channel: returning to the BSS primary\n",
			SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL3);
		trigger_npca_timer.Set(FixTimeOffset(SimTime(), 13, 12));
		return;
	}

	// A node actively transmitting its own frame right now (e.g. an ACK/DATA/RTS/CTS/ICF/...)
	// already has a reliably-armed trigger_toFinishTX that will correctly advance node_state
	// once that frame's airtime elapses. A NAV timeout armed BEFORE this transmission began
	// (from an earlier overheard RTS/CTS/ICF elsewhere in a dense topology) can still be
	// sitting in the event queue and fire DURING this transmission.
	if (node_state == STATE_TX_DATA || node_state == STATE_TX_ACK || node_state == STATE_TX_RTS
			|| node_state == STATE_TX_CTS || node_state == STATE_TX_ICF || node_state == STATE_TX_ICR
			|| node_state == STATE_TX_TF || node_state == STATE_TX_ACK_TF
			|| node_state == STATE_TX_DSO_ICF || node_state == STATE_TX_DATA_DSO
			|| node_state == STATE_TX_NPCA_ICF || node_state == STATE_TX_DATA_NPCA
			|| node_state == STATE_TX_NPCA_ICR || node_state == STATE_TX_CTS_MAPC) return;

	if(node_is_transmitter){

		// Apply new configuration (if it is the case)
		if (flag_apply_new_configuration) {
			ApplyNewConfiguration(new_configuration);
		}
		flag_apply_new_configuration = FALSE; // Turn flag off

		node_state = STATE_SENSING;

		int resume (HandleBackoff(RESUME_TIMER, &channel_power, node_params.current_primary_channel,
			current_pd, buffer.QueueSize()));

		// Update BO value according to TO extra time
		if (resume) {

			// EDCA: AIFS[AC] instead of DIFS (see EndReception)
			time_to_trigger = SimTime() + ((node_params.backoff_type == BACKOFF_EDCA)
				? ComputeAIFS(current_traffic_type, node_params.edca_param_set) : DIFS) - TIME_OUT_EXTRA_TIME;

			trigger_start_backoff.Set(FixTimeOffset(time_to_trigger,13,12));

			LOGS(node_params.save_node_logs,node_logger.file,
				"%.15f;N%d;S%d;%s;%s Starting new DIFS to finsih in %.12f\n",
				SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL3,
				trigger_start_backoff.GetTime());

		} else {
			LOGS(node_params.save_node_logs,node_logger.file,
				"%.15f;N%d;S%d;%s;%s New DIFS cannot be started\n",
				SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL3);
		}

	} else {

		RestartNode(TRUE);

	}

}

#endif /* NODE_TIMEOUT_METHODS_H */
