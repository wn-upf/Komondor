/* Kom8ndor IEEE 802.11bn Simulator
 *
 * Copyright (c) 2026, Universitat Pompeu Fabra.
 * GNU GENERAL PUBLIC LICENSE
 * Version 3, 29 June 2007
 */

/**
 * node_backoff_methods.h: Backoff management, node restart, and channel-sensing
 *   helper method implementations.
 *
 * NOTE: This file is an implementation fragment. It must be included from node.h
 *   after the Node class definition, not included directly.
 *
 * Functions defined here:
 *   - Node::AbortInitialTransmission
 *   - Node::ScheduleBackoffAfterDIFS
 *   - Node::UpdateSINRFromNotification
 *   - Node::PauseBackoff
 *   - Node::ResumeBackoff
 *   - Node::CallRestartSta
 *   - Node::RestartNode
 *   - Node::StartSavingLogs
 *   - Node::HandleSlottedBackoffCollision
 *   - Node::RecoverFromCtsTimeout
 *   - Node::CallSensing
 */

#ifndef NODE_BACKOFF_METHODS_H
#define NODE_BACKOFF_METHODS_H

/**
 * Used when a node ends its backoff but cannot transmit
 */
void Node :: AbortInitialTransmission(){

	if(node_params.backoff_type == BACKOFF_DETERMINISTIC_QUALCOMM){
	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s ca_state.deterministic_bo_active = %d, ca_state.num_bo_interruptions = %d.\n",
		SimTime(), node_params.node_id, node_state, LOG_Z00, LOG_LVL4,
		ca_state.deterministic_bo_active, ca_state.num_bo_interruptions);
	}

	node_stats.num_tx_init_not_possible ++;
	// Compute a new backoff and trigger a new DIFS
	ca_state.remaining_backoff = ComputeBackoff(ca_state.current_cw_min, ca_state.current_cw_max, node_params.backoff_type,
			current_traffic_type, ca_state.deterministic_bo_active, ca_state.num_bo_interruptions, ca_state.base_backoff_deterministic,
			ca_state.previous_backoff);

	ca_state.previous_backoff = ca_state.remaining_backoff;	// Update the last used backoff

	node_stats.expected_backoff += ca_state.remaining_backoff;
	node_stats.num_new_backoff_computations++;
	node_state = STATE_SENSING;

	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s Transmission is NOT possible\n",
		SimTime(), node_params.node_id, node_state, LOG_F03, LOG_LVL3);

	// Re-schedule the backoff countdown after the appropriate inter-frame space (DIFS or AIFS),
	// if the primary channel is idle (same check as RestartNode). Otherwise the countdown
	// resumes when the medium becomes idle again, as for any frozen backoff.
	if (HandleBackoff(RESUME_TIMER, &channel_power, node_params.current_primary_channel,
			current_pd, buffer.QueueSize())) {
		ScheduleBackoffAfterDIFS();
	}

}

/**
 * Schedule a new backoff countdown after the appropriate inter-frame space.
 * - BACKOFF_EDCA: uses AIFS[AC] = SIFS + AIFSN[AC]*SLOT_TIME (per-AC differentiation)
 * - All other backoff types: uses DIFS = SIFS + 2*SLOT_TIME
 */
void Node :: ScheduleBackoffAfterDIFS() {
	double ifs = (node_params.backoff_type == BACKOFF_EDCA)
	             ? ComputeAIFS(current_traffic_type, node_params.edca_param_set)
	             : DIFS;
	double time_to_trigger = SimTime() + ifs;
	trigger_start_backoff.Set(FixTimeOffset(time_to_trigger, 13, 12));
}

/**
 * Compute SINR for an incoming notification.
 * Sets member variables power_rx_interest, max_pw_interference, and current_sinr.
 * Steps 1-3 of the standard "can the packet be decoded?" sequence.
 * Step 4 (IsPacketLost) is left to the caller so intermediate LOGS remain visible.
 */
void Node :: UpdateSINRFromNotification(const Notification &notification) {
	power_rx_interest = power_received_per_node[notification.source_id];
	ComputeMaxInterference(&max_pw_interference, &channel_max_interference,
		notification, node_state, power_received_per_node, &channel_power);
	current_sinr = UpdateSINR(power_rx_interest, max_pw_interference);
}

/**
 * Pause the backoff
 */
void Node :: PauseBackoff(){

	if(trigger_start_backoff.Active()){
		LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s Cancelling DIFS. BO still frozen at %.9f (%.2f slots)\n",
			SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL3,
			ca_state.remaining_backoff * pow(10,6), ca_state.remaining_backoff / SLOT_TIME);

		trigger_start_backoff.Cancel();
	} else {

		if(trigger_end_backoff.Active()){	// If backoff trigger is active, freeze it

			ca_state.remaining_backoff = ComputeRemainingBackoff(node_params.backoff_type, trigger_end_backoff.GetTime() - SimTime());

			++ca_state.num_bo_interruptions;

			LOGS(node_params.save_node_logs,node_logger.file,
				"%.15f;N%d;S%d;%s;%s BO is active. Freezing it from %.9f (%.2f slots) to %.9f (%.2f slots) -> BO interruptions = %d\n",
				SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL3,
				(trigger_end_backoff.GetTime() - SimTime()) * pow(10,6),
				(trigger_end_backoff.GetTime() - SimTime())/SLOT_TIME,
				ca_state.remaining_backoff * pow(10,6), ca_state.remaining_backoff/SLOT_TIME, ca_state.num_bo_interruptions);

//			LOGS(node_params.save_node_logs,node_logger.file,
//								"%.15f;N%d;S%d;%s;%s Original remaining BO: %.9f us\n",
//								SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL3,
//								(trigger_end_backoff.GetTime() - SimTime())*pow(10,6));

//			LOGS(node_params.save_node_logs,node_logger.file,
//					"%.15f;N%d;S%d;%s;%s Backoff is active --> freeze it at %.9f us (%.2f slots)\n",
//					SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL3,
//					ca_state.remaining_backoff * pow(10,6), ca_state.remaining_backoff/SLOT_TIME);

			trigger_end_backoff.Cancel();

		} else {	// If backoff trigger is frozen

			LOGS(node_params.save_node_logs,node_logger.file,
				"%.15f;N%d;S%d;%s;%s Backoff is NOT active - it is already frozen at %.9f us (%.2f slots)\n",
				SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL3,
				ca_state.remaining_backoff * pow(10,6), ca_state.remaining_backoff / SLOT_TIME);

			trigger_end_backoff.Cancel(); // Redundant (for safety)

		}

	}

	// If EndBackoff already fired and scheduled the preoccupancy trigger before
	// this pause arrived, cancel it.  Without this, StartTransmission would fire
	// on a channel that just became busy (same-tick race between EndBackoff and
	// an incoming TX_START notification).
	trigger_preoccupancy.Cancel();
}

/**
 * Resume the backoff (triggered after DIFS is completed)
 */
void Node :: ResumeBackoff(trigger_t &){

//	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s DIFS finished\n",
//					SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL2);

	time_to_trigger = SimTime() + ca_state.remaining_backoff;

	trigger_end_backoff.Set(FixTimeOffset(time_to_trigger,13,12));

	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s Resuming backoff in %.9f us (%.2f slots)\n",
		SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL3,
		(ca_state.remaining_backoff * pow(10,6)), (ca_state.remaining_backoff / (double) SLOT_TIME));

//	LOGS(node_params.save_node_logs,node_logger.file,
//				"%.15f;N%d;S%d;%s;%s DIFS: active = %d, t_DIFS = %f - backoff: active = %d - t_back = %f\n",
//				SimTime(), node_params.node_id, node_state, LOG_D02, LOG_LVL3,
//				trigger_start_backoff.Active(), trigger_start_backoff.GetTime() - SimTime(),
//				trigger_end_backoff.Active(), trigger_end_backoff.GetTime() - SimTime());

}

/**
 * Calls RestartNode() when called by the trigger. It is useful to handle transmission
 * ocurring at the same time
 * STAs should wait MAX_DIFFERENCE_SAME_TIME in order to avoid entering in NAV when it is not required.
 * E.g. STA A is sensing and is able to decode a packet from AP A. At the same time AP B transmits and
 * harms AP A - STA A transmission. STA A is restarted. Again, at the same time AP C transmits. Then,
 * in order to avoid entering in NAV when in fact a slotted BO collision did happen, STA A should not
 * listen to AP C packet. After MAX_DIFFERENCE_SAME_TIME, no same time events are ensured and STA A can
 * start sensing again.
 */
void Node :: CallRestartSta(trigger_t &){

	RestartNode(FALSE);

}

/**
 * Re-initializes the nodes. Puts it in the initial state (sensing and decreasing BO)
 * @param "called_by_time_out" [type int]: indicated whether this method was called after a timeout or not
 */
void Node :: RestartNode(int called_by_time_out){

	LOGS(node_params.save_node_logs, node_logger.file, "\n **********************************************************************\n");
	LOGS(node_params.save_node_logs, node_logger.file, "%.15f;N%d;S%d;%s;%s Node Restarted (%d)\n",
		SimTime(), node_params.node_id, node_state, LOG_Z00, LOG_LVL1,
		called_by_time_out);

	// Update TX time statistics

	int ix_num_ch = (int)log2(current_right_channel - current_left_channel + 1);

	node_stats.total_time_transmitting_in_num_channels[ix_num_ch] += current_tx_duration;
	performance_report.total_time_transmitting_in_num_channels[(int)log2(current_right_channel - current_left_channel + 1)] += current_tx_duration;

	for(int c = current_left_channel; c <= current_right_channel; ++c){
		node_stats.total_time_transmitting_per_channel[c] += current_tx_duration;
		performance_report.total_time_transmitting_per_channel[c] += current_tx_duration;
		// Measurements in the last part of the simulation
		if (SimTime() > (node_params.simulation_time_komondor - node_stats.last_measurements_window)) {
			node_stats.last_total_time_transmitting_per_channel[c] += current_tx_duration;
		}
	}

	// Apply new configuration (if it is the case)
	if (flag_apply_new_configuration) {
		ApplyNewConfiguration(new_configuration);
	}
	flag_apply_new_configuration = FALSE; // Turn flag off
	//PrintNodeInfo(INFO_DETAIL_LEVEL_2);

	// An attempt that ends here without having been resolved (no ACK, no ACK/CTS timeout:
	// e.g., aborted by a collision or a NAV) keeps its packets at the head of the queue;
	// they are simply sent again in the next attempt.
	if (num_packets_in_flight > 0) {
		LogPacketIds("KEPT", num_packets_in_flight, "(attempt abandoned before ACK/timeout; packets stay queued)");
		num_packets_in_flight = 0;
	}

	// Reinitialize parameters
	node_state = STATE_SENSING;
	current_tx_duration = 0;
	power_rx_interest = 0;
	max_pw_interference = 0;
	mapc_time_sharing_round = FALSE;	// a Co-SR time-sharing fallback only lasts one TXOP
	mapc_sifs_start = FALSE;

	receiving_from_node_id = NODE_ID_NONE;
	receiving_packet_id = NO_PACKET_ID;
	// Co-SR: TX power reverts to this node's default once the TXOP ends
	if (sr_state.mapc_cosr_active && sr_state.current_tx_power_sr != current_tx_power) {
		sr_state.flag_change_in_tx_power = TRUE;
		// Restart the MCS used by the STAs
		for (int n = 0; n < wlan.num_stas; ++n) change_modulation_flag[n] = TRUE;
	}
	sr_state.current_tx_power_sr = current_tx_power;
	sr_state.mapc_cosr_active = 0;
	mapc_pending_ack_valid = 0;	///> Restart MAPC ACK state too, so a stale/late ACK TF for this TXOP is never answered after rejoining SENSING
	pp_punctured_bitmap = 0;
	// DSO AP: end of the DSO exchange. Back to the BSS primary; the STA is back on its
	// primary subband only after SIFS + slot + RX PHY start delay + its switching back delay,
	// and no TXOP is initiated to it before
	if (dso_ap_on_subband) {
		SetPrimaryChannel(dso_ap_stored_primary);
		dso_ap_on_subband = 0;
	}
	if (dso_tx_flag && node_params.node_type == NODE_TYPE_AP && dso_mu_active) {
		// Multi-user DSO: every user on its DSO subband switches back
		for (int _k = 0; _k < dso_mu_num_users; ++_k) {
			if (dso_mu_on_dso_subband[_k]) dso_sta_available_at[dso_mu_sta[_k]] = SimTime() + SIFS + SLOT_TIME
				+ (double)(DSO_RX_PHY_START_DELAY_US + DSO_SWITCH_BACK_DELAY_US) * MICRO_VALUE;
		}
	} else if (dso_tx_flag && node_params.node_type == NODE_TYPE_AP && current_destination_id >= 0) {
		dso_sta_available_at[current_destination_id] = SimTime() + SIFS + SLOT_TIME
			+ (double)(DSO_RX_PHY_START_DELAY_US + DSO_SWITCH_BACK_DELAY_US) * MICRO_VALUE;
	}
	dso_tx_flag = 0;
	dso_mu_active = 0;
	dso_mu_num_users = 0;
	// Multi-user DSO STA served on an RU of its primary subband without P20: back to P20
	// now (no subband switch, so no switching back delay)
	if (dso_sta_ru_moved) {
		SetPrimaryChannel(dso_sta_stored_primary);
		dso_sta_ru_moved = 0;
	}
	icr_rx_decodable = 0;
	// DSO STA: end of the DSO exchange (ACK sent, DATA timeout, ...): switch back to the
	// primary subband no later than the switching back delay after the end-of-exchange
	// timeout (SIFS + slot + RX PHY start delay)
	if (dso_sta_on_subband && !trigger_dso_switch_back.Active()) {
		trigger_dso_switch_back.Set(FixTimeOffset(SimTime() + SIFS + SLOT_TIME
			+ (double)(DSO_RX_PHY_START_DELAY_US + DSO_SWITCH_BACK_DELAY_US) * MICRO_VALUE, 13, 12));
	}
	// Cancel triggers for safety (before the NPCA handling below, which may schedule a backoff)
	trigger_end_backoff.Cancel();
	trigger_recover_cts_timeout.Cancel();
	trigger_start_backoff.Cancel();

	// NPCA: the end of an exchange on the NPCA channel does not end the NPCA operation. The
	// node stays there until NPCA_TIMER expires, keeping the OBSS NAV; then it
	// restores the stored backoff instead of drawing a new one
	int npca_handled = 0;
	if (npca_on_npca_channel) {
		npca_handled = 1;
		NpcaExchangeEnded();
	} else {
		trigger_npca_switch.Cancel();
		trigger_npca_timer.Cancel();
		trigger_npca_icr_timeout.Cancel();
		trigger_npca_backoff.Cancel();
		if (npca_sta_on_npca_channel) SetPrimaryChannel(npca_stored_primary_channel);
		npca_sta_on_npca_channel = 0;
		npca_txop_active = 0;
	}


	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s node_is_transmitter = %d "
			"/ buffer.QueueSize() = %d\n",
		SimTime(), node_params.node_id, node_state, LOG_Z00, LOG_LVL3,
		node_is_transmitter, buffer.QueueSize());

	// Generate new BO in case of being a TX node
	if (npca_handled) {
		// NPCA: next packet ID; the backoff is the NPCA one or the stored primary one
		if (node_is_transmitter && buffer.QueueSize() > 0) ++packet_id;
	} else if(node_is_transmitter && buffer.QueueSize() > 0){

		// Set the ID of the next packet
		++packet_id;

		// In case of being an AP
		ca_state.remaining_backoff = ComputeBackoff(ca_state.current_cw_min, ca_state.current_cw_max,
				node_params.backoff_type, current_traffic_type, ca_state.deterministic_bo_active, ca_state.num_bo_interruptions, ca_state.base_backoff_deterministic, ca_state.previous_backoff);
		ca_state.previous_backoff = ca_state.remaining_backoff;
		node_stats.expected_backoff = node_stats.expected_backoff + ca_state.remaining_backoff;
		++node_stats.num_new_backoff_computations;

		// Sergio on June 26 th
		// - compute average waiting time to access the channel
		node_stats.timestamp_new_trial_started = SimTime();

		if(node_params.backoff_type == BACKOFF_DETERMINISTIC_QUALCOMM){
		LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s ca_state.deterministic_bo_active = %d, ca_state.num_bo_interruptions = %d.\n",
			SimTime(), node_params.node_id, node_state, LOG_Z00, LOG_LVL4,
			ca_state.deterministic_bo_active, ca_state.num_bo_interruptions);
		}

		// Restart the counter for the deterministic backoff
		ca_state.num_bo_interruptions = 0;

		LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s New backoff computed: %f (%.0f slots).\n",
			SimTime(), node_params.node_id, node_state, LOG_Z00, LOG_LVL3,
			ca_state.remaining_backoff, ca_state.remaining_backoff/SLOT_TIME);

		// Add extra slot since node has transmitted
		ca_state.remaining_backoff = ca_state.remaining_backoff + SLOT_TIME;

		LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s Extra slot added --> remaining BO %f slots\n",
			SimTime(), node_params.node_id, node_state, LOG_Z00, LOG_LVL4,
			ca_state.remaining_backoff / SLOT_TIME);

		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s Checking if BO can be resumed. Pow(primary #%d) =  %.2f dBm\n",
			SimTime(), node_params.node_id, node_state, LOG_Z00, LOG_LVL4,
			node_params.current_primary_channel, ConvertPower(PW_TO_DBM, channel_power[node_params.current_primary_channel]));

		// Freeze backoff immediately if primary channel is occupied
		int resume;
		if (sr_state.spatial_reuse_enabled && sr_state.txop_sr_identified) {
			resume = HandleBackoff(RESUME_TIMER, &channel_power, node_params.current_primary_channel,
				sr_state.current_obss_pd_threshold, buffer.QueueSize());
		} else {
			resume = HandleBackoff(RESUME_TIMER, &channel_power, node_params.current_primary_channel,
				current_pd, buffer.QueueSize());
		}

		// Check if node has to freeze the BO (if it is not already frozen)
		if (resume) {
			LOGS(node_params.save_node_logs,node_logger.file,
				"%.15f;N%d;S%d;%s;%s BO can be resumed! Starting DIFS...\n",
				SimTime(), node_params.node_id, node_state, LOG_Z00, LOG_LVL5);
			// Use AIFS[AC] for EDCA; DIFS for all other backoff types.
			ScheduleBackoffAfterDIFS();
		} else {
			LOGS(node_params.save_node_logs,node_logger.file,
				"%.15f;N%d;S%d;%s;%s BO cannot be resumed!\n",
				SimTime(), node_params.node_id, node_state, LOG_Z00, LOG_LVL5);
		}
	}

	// Clean the logical NACK to avoid errors
	CleanNack(&logical_nack);

	// Cancel timeout triggers for safety
	trigger_ACK_timeout.Cancel();			// Trigger when ACK hasn't arrived in time
	trigger_CTS_timeout.Cancel();			// Trigger when CTS hasn't arrived in time
	trigger_DATA_timeout.Cancel();			// Trigger when DATA TX could not start due to RTS/CTS failure
	if (!npca_handled) trigger_NAV_timeout.Cancel();	// Trigger for the NAV (NPCA: the OBSS NAV still holds)

}

/**
 * Start saving logs from a given initial value
 */
void Node:: StartSavingLogs(trigger_t &){
	node_params.save_node_logs = TRUE;
}

/**
 * Handle collisions by slotted backoff:
 * STAs should wait MAX_DIFFERENCE_SAME_TIME in order to avoid entering in NAV when it is not required.
 * E.g. STA A is sensing and is able to decode a packet from AP A. At the same time AP B transmits and
 * harms AP A - STA A transmission. STA A is restarted. Again, at the same time AP C transmits. Then,
 * in order to avoid entering in NAV when in fact a slotted BO collision did happen, STA A should not
 * listen to AP C packet. After MAX_DIFFERENCE_SAME_TIME, no same time events are ensured and STA A can
 * start sensing again.
 */
void Node:: HandleSlottedBackoffCollision() {
	// Slotted BO collision (case where STA is receiving)
	loss_reason = PACKET_LOST_BO_COLLISION;
	if(!node_is_transmitter) {
		node_state = STATE_SLEEP; // avoid listening to notifications until restart
		time_to_trigger = SimTime() + MAX_DIFFERENCE_SAME_TIME;
		trigger_restart_sta.Set(FixTimeOffset(time_to_trigger,13,12));
	} else {
		// In case STAs can send to AP
		RestartNode(FALSE);
	}
}

/**
 * Recover from a CTS timeout
 */
void Node:: RecoverFromCtsTimeout(trigger_t &) {
	// Sergio on 25 Oct 2017
	// - Just restart the node to start the DIFS
	LOGS(node_params.save_node_logs, node_logger.file, "%.15f;N%d;S%d;%s;%s RecoverFromCtsTimeout\n",
		SimTime(), node_params.node_id, node_state, LOG_Z00, LOG_LVL3);
	// Cancel trigger for safety
	trigger_recover_cts_timeout.Cancel();
	RestartNode(TRUE);
}

/**
 * Used to return to Sensing state in case several conditions hold
 */
void Node:: CallSensing(trigger_t &){

	LOGS(node_params.save_node_logs, node_logger.file, "%.15f;N%d;S%d;%s;%s State changed to sensing due to NAV collision\n",
		SimTime(), node_params.node_id, node_state, LOG_Z00, LOG_LVL3);

	node_state = STATE_SENSING;

	int resume (HandleBackoff(RESUME_TIMER, &channel_power,
		node_params.current_primary_channel, current_pd, buffer.QueueSize()));

	// Check if node has to freeze the BO (if it is not already frozen)
	if (resume) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s BO can be resumed! Starting DIFS...\n",
			SimTime(), node_params.node_id, node_state, LOG_Z00, LOG_LVL5);
		// time_to_trigger = SimTime() + DIFS - TIME_OUT_EXTRA_TIME;
		ScheduleBackoffAfterDIFS();
	} else {
		// Spatial Reuse: check for SR TXOP when BO cannot be resumed
		CheckSRTXOPAtCallSensing();
	}

}

/**
 * MAPC control frame (ICR, MU-RTS/TXS, its CTS, TF) starting while this node waits for it:
 * returns TRUE if it cannot be received (SINR / sensitivity check, as for any frame), in
 * which case the node keeps waiting and the pending timeout applies. Otherwise it records
 * the end of the frame (see HandleMapcReceptionLost) and returns FALSE.
 */
int Node :: MapcControlFrameLost(const Notification &notification) {
	UpdateSINRFromNotification(notification);
	loss_reason = IsPacketLost(node_params.current_primary_channel, notification, notification,
		current_sinr, node_params.capture_effect, current_pd,
		power_rx_interest, node_params.constant_per, node_params.node_id, node_params.capture_effect_model);
	if (loss_reason != PACKET_NOT_LOST && loss_reason != PACKET_LOST_OUTSIDE_CH_RANGE) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s Frame (type %d) from N%d cannot be received (reason %d (%s), SINR = %.2f dB): "
			"still waiting (timeout at %.12f)\n",
			SimTime(), node_params.node_id, node_state, LOG_D15, LOG_LVL3, notification.packet_type,
			notification.source_id, loss_reason, LossReasonName(loss_reason), ConvertPower(LINEAR_TO_DB, current_sinr),
			(node_state == STATE_WAIT_MU_RTS) ? trigger_NAV_timeout.GetTime()
				: (node_state == STATE_WAIT_TF) ? trigger_DATA_timeout.GetTime() : trigger_CTS_timeout.GetTime());
		return TRUE;
	}
	mapc_rx_end_time = SimTime() + ((notification.tx_duration > 0) ? notification.tx_duration : 0);
	return FALSE;
}

/**
 * A MAPC control frame being received (ICR, MU-RTS/TXS, its CTS, TF) was lost to
 * interference. Instead of restarting, the node goes back to waiting and the frame's
 * timeout fires when the frame would have ended, so the usual rules apply (e.g. the
 * coordinator proceeds solo after a missing ICR). Returns FALSE for other states.
 */
int Node :: HandleMapcReceptionLost() {
	double t = (mapc_rx_end_time > SimTime()) ? mapc_rx_end_time : SimTime();
	t = FixTimeOffset(t, 13, 12);
	switch (node_state) {
		case STATE_RX_ICR:      node_state = STATE_WAIT_ICR;      trigger_CTS_timeout.Set(t);  break;
		case STATE_RX_CTS_MAPC: node_state = STATE_WAIT_CTS_MAPC; trigger_CTS_timeout.Set(t);  break;
		case STATE_RX_MU_RTS:   node_state = STATE_WAIT_MU_RTS;   trigger_NAV_timeout.Set(t);  break;
		case STATE_RX_TF:       node_state = STATE_WAIT_TF;       trigger_DATA_timeout.Set(t); break;
		default: return FALSE;
	}
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s MAPC control frame from N%d lost: back to waiting; timeout at %.12f\n",
		SimTime(), node_params.node_id, node_state, LOG_D19, LOG_LVL3, incoming_notification.source_id, t);
	return TRUE;
}

/**
 * Handle InportSomeNodeStartTX for STATE_WAIT_ICR (coordinator waiting for ICR)
 */
void Node :: HandleStartTX_StateWaitIcr(const Notification &notification) {
	// Only the invited peer's ICR is accepted (another AP may answer a different
	// coordinator's ICF that overlapped ours, addressing its ICR to us)
	if (notification.packet_type == PACKET_TYPE_ICR
			&& notification.destination_id == node_params.node_id
			&& notification.source_id == mapc_selected_peer_id
			&& notification.mapc_group_id == wlan.mapc_group_ids[mapc_active_group_idx]) {
		// Also sets power_rx_interest, so that SINR is correct if an interferer
		// arrives during ICR reception (HandleStartTX_StateRxData uses it).
		if (MapcControlFrameLost(notification)) return;
		trigger_CTS_timeout.Cancel();
		incoming_notification = notification;
		node_state = STATE_RX_ICR;
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s Received ICR from N%d -> STATE_RX_ICR\n",
			SimTime(), node_params.node_id, STATE_RX_ICR, LOG_D07, LOG_LVL2,
			notification.source_id);
	}
}

/**
 * Handle InportSomeNodeStartTX for STATE_WAIT_MU_RTS (coordinated AP waiting for MU-RTS/TXS)
 */
void Node :: HandleStartTX_StateWaitMuRts(const Notification &notification) {
	if (notification.packet_type == PACKET_TYPE_MU_RTS_TXS
			&& notification.destination_id == node_params.node_id) {
		// Also sets power_rx_interest, so that SINR is correct if an interferer
		// arrives during MU-RTS reception (HandleStartTX_StateRxData uses it).
		if (MapcControlFrameLost(notification)) return;
		trigger_NAV_timeout.Cancel();
		incoming_notification = notification;
		node_state = STATE_RX_MU_RTS;
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s Received MU-RTS/TXS from N%d -> STATE_RX_MU_RTS\n",
			SimTime(), node_params.node_id, STATE_RX_MU_RTS, LOG_D07, LOG_LVL2,
			notification.source_id);
	}
}

/**
 * Handle InportSomeNodeStartTX for STATE_WAIT_CTS_MAPC (coordinator waiting for the CTS
 * that answers its MU-RTS/TXS)
 */
void Node :: HandleStartTX_StateWaitCtsMapc(const Notification &notification) {
	if (notification.packet_type == PACKET_TYPE_CTS_MAPC
			&& notification.destination_id == node_params.node_id
			&& notification.source_id == mapc_selected_peer_id) {
		// Also sets power_rx_interest, so that SINR is correct if an interferer
		// arrives during the CTS reception (HandleStartTX_StateRxData uses it).
		if (MapcControlFrameLost(notification)) return;
		trigger_CTS_timeout.Cancel();
		incoming_notification = notification;
		receiving_from_node_id = notification.source_id;
		node_state = STATE_RX_CTS_MAPC;
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s Receiving CTS (answer to MU-RTS/TXS) from N%d -> STATE_RX_CTS_MAPC\n",
			SimTime(), node_params.node_id, STATE_RX_CTS_MAPC, LOG_D07, LOG_LVL2,
			notification.source_id);
	}
}

/**
 * Handle InportSomeNodeStartTX for STATE_WAIT_TF (coordinated AP waiting for TF)
 */
void Node :: HandleStartTX_StateWaitTf(const Notification &notification) {
	// Co-SR fallback: the coordinator found simultaneous TX infeasible and sends its own
	// DATA instead of the TF (ProceedAfterIcr). Switch to the time-sharing sequence and
	// wait for the MU-RTS/TXS granting our slot after its DATA/ACK, as in Co-TDMA.
	if (notification.packet_type == PACKET_TYPE_DATA
			&& notification.source_id == coordinator_ap_id
			&& notification.tx_info.mapc_time_sharing
			&& notification.mapc_group_id == wlan.mapc_group_ids[mapc_active_group_idx]) {
		trigger_DATA_timeout.Cancel();
		mapc_time_sharing_round = TRUE;
		node_state = STATE_WAIT_MU_RTS;
		time_to_trigger = SimTime() + notification.tx_duration + SIFS + notification.tx_info.ack_duration
			+ SIFS + TIME_OUT_EXTRA_TIME;
		trigger_NAV_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s Co-SR fallback: DATA from coordinator N%d instead of TF -> waiting for MU-RTS/TXS\n",
			SimTime(), node_params.node_id, STATE_WAIT_MU_RTS, LOG_D07, LOG_LVL2,
			notification.source_id);
		return;
	}
	if (notification.packet_type == PACKET_TYPE_TF
			&& notification.destination_id == NODE_ID_MAPC_BROADCAST
			&& notification.mapc_group_id == wlan.mapc_group_ids[mapc_active_group_idx]) {
		// Also sets power_rx_interest, so that SINR is correct if an interferer
		// arrives during TF reception (HandleStartTX_StateRxData uses it).
		if (MapcControlFrameLost(notification)) return;
		trigger_DATA_timeout.Cancel();
		incoming_notification = notification;
		node_state = STATE_RX_TF;
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s Received TF from N%d -> STATE_RX_TF\n",
			SimTime(), node_params.node_id, STATE_RX_TF, LOG_D07, LOG_LVL2,
			notification.source_id);
	}
}

#endif /* NODE_BACKOFF_METHODS_H */
