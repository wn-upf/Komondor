/* Kom8ndor IEEE 802.11bn Simulator
 *
 * Copyright (c) 2026, Universitat Pompeu Fabra.
 * GNU GENERAL PUBLIC LICENSE
 * Version 3, 29 June 2007
 */

/**
 * node_packet_methods.h: Packet generation, notification dispatch, MCS selection,
 *   and frame exchange helper method implementations.
 *
 * NOTE: This file is an implementation fragment. It must be included from node.h
 *   after the Node class definition, not included directly.
 *
 * Functions defined here:
 *   - Node::StartTransmission
 *   - Node::RequestMCS
 *   - Node::SelectDestination
 *   - Node::GenerateNotification
 *   - Node::SendLogicalNack
 *   - Node::SendResponsePacket
 *   - Node::LogPacketIdList, Node::LogPacketIds, Node::AckPacketsInFlight, Node::FailPacketsInFlight
 *   - Node::InitiateBurstPackets
 *   - Node::ScheduleTransmission
 *   - Node::PrepareNewTransmission
 *   - Node::EndBackoff
 *   - Node::MyTxFinished
 */

#ifndef NODE_PACKET_METHODS_H
#define NODE_PACKET_METHODS_H

/**
 * Pre-occupancy calls this (triggered-based operation)
 */
void Node :: StartTransmission(trigger_t &){
	// Check STATE_TX_TF first: TF is sent mid-sequence (exchange_sequence[0] is still ICF)
	if (node_state == STATE_TX_TF) {
		tf_notification.timestamp = SimTime();
		outportSelfStartTX(tf_notification);
	} else if (exchange_sequence.frame_types[0] == PACKET_TYPE_RTS) {
		rts_notification.timestamp = SimTime();
		outportSelfStartTX(rts_notification);
	} else if (exchange_sequence.frame_types[0] == PACKET_TYPE_ICF) {
		icf_notification.timestamp = SimTime();
		outportSelfStartTX(icf_notification);
	} else if (node_state == STATE_TX_DSO_ICF || node_state == STATE_TX_NPCA_ICF) {
		icf_notification.timestamp = SimTime();
		outportSelfStartTX(icf_notification);
	} else {
		data_notification.timestamp = SimTime();
		outportSelfStartTX(data_notification);
	}
}

/**
 * Request an MCS response from the destination node
 */
void Node :: RequestMCS(){

//	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s RequestMCS() to N%d\n",
//				SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL1, current_destination_id);
	// Only one channel required (logically!)
	// Receiver is able to determine the power received when transmitter uses more than one channel by its own
	current_left_channel = node_params.current_primary_channel;
	current_right_channel = node_params.current_primary_channel;
	// Send request MCS notification
	Notification request_modulation = GenerateNotification(PACKET_TYPE_MCS_REQUEST, current_destination_id,
		-1, -1, -1, TX_DURATION_NONE);
	request_modulation.tx_info.flag_change_in_tx_power = TRUE;
	outportAskForTxModulation(request_modulation);
	int ix_aux (current_destination_id - wlan.list_sta_id[0]);	// Auxiliary variable for correcting the node id offset	
	change_modulation_flag[ix_aux] = FALSE; 	// MCS of receiver is not pending anymore
	// LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s RequestMCS() END\n", SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL1);
}

/**
 * Select the destination node before transmitting
 */
void Node :: SelectDestination(){
	current_destination_id = PickRandomElementFromArray(wlan.list_sta_id, wlan.num_stas);
}

/**
 * Returns 0 if ACK can be suppressed for this DATA destination, 1 if ACK is required.
 * Suppression activates only when the EWMA success rate has converged above the threshold.
 */
static int PredictAckNeeded(int dest_id, int mapc_enabled,
		const double *ewma, const int *count) {
	if (!ACK_SUPPRESS_ENABLED) return 1;
	if (dest_id < 0)           return 1;	// broadcast / no destination
	if (mapc_enabled)          return 1;	// MAPC paths use custom ACK sequences
	if (count[dest_id] < ACK_SUPPRESS_MIN_SAMPLES) return 1;
	return (ewma[dest_id] >= ACK_SUPPRESS_THRESHOLD) ? 0 : 1;
}

/**
 * Generate a Notification
 * @param "packet_type" [type int]: type of packet to be generated
 * @param "destination_id" [type int]: identifier of the destination node
 * @param "packet_id" [type int]: identifier of the generated packet
 * @param "num_packets_aggregated" [type int]: number of data frames to be aggregated
 * @param "timestamp_generated" [type double]: timestamp at which the notification is generated
 * @param "tx_duration" [type double]: duration of the transmission
 * @return "Notification" [type Notification]: generated notification
 */
Notification Node :: GenerateNotification(int packet_type, int destination_id, int packet_id,
	int num_packets_aggregated, double timestamp_generated, double tx_duration) {

	Notification notification;

	notification.packet_id = packet_id;				// ID of the first packet
	notification.packet_type = packet_type;
	notification.source_id = node_params.node_id;
	notification.destination_id = destination_id;
	notification.tx_duration = tx_duration;
	notification.tx_info.total_tx_power = current_tx_power;

	if(packet_type == PACKET_TYPE_MCS_REQUEST && first_time_requesting_mcs) {
		notification.left_channel = node_params.current_primary_channel;
		notification.right_channel = node_params.current_primary_channel;
		//first_time_requesting_mcs = FALSE;
	} else {
		notification.left_channel = current_left_channel;
		notification.right_channel = current_right_channel;
	}

	notification.frame_length = -1;
	notification.modulation_id = current_modulation;
	notification.timestamp = SimTime();
	notification.timestamp_generated = timestamp_generated;

	// P_tx issue #113
	num_channels_tx = current_right_channel - current_left_channel + 1;

	if (sr_state.mapc_cosr_active || (sr_state.spatial_reuse_enabled && sr_state.txop_sr_identified)) {
		notification.tx_info = GenerateTxInfo(num_packets_aggregated, data_duration,
			ack_duration, rts_duration, cts_duration, sr_state.current_tx_power_sr, num_channels_tx,
			bits_ofdm_sym, node_params.x, node_params.y, node_params.z,
		sr_state.flag_change_in_tx_power || (sr_state.mapc_cosr_active ? TRUE : FALSE));
	} else {
		notification.tx_info = GenerateTxInfo(num_packets_aggregated, data_duration,
			ack_duration, rts_duration, cts_duration, current_tx_power, num_channels_tx,
			bits_ofdm_sym, node_params.x, node_params.y, node_params.z, sr_state.flag_change_in_tx_power);
	}

	// Spatial Reuse parameters
	notification.tx_info.bss_color = node_params.bss_color;
	notification.tx_info.srg = node_params.srg;
	notification.tx_info.dso_mu_num_users = 0;	// not a multi-user DSO frame (DsoMuSetUserList)

	// Beamforming parameters (per-TXOP; updated in PrepareNewTransmission)
	if (node_params.beamforming_enabled) {
		notification.tx_info.beamforming_active = BEAMFORMING_ENABLED;
		notification.tx_info.beam_N_elements    = node_params.beam_N_elements;
		notification.tx_info.beam_d_spacing     = node_params.beam_d_spacing;
		notification.tx_info.beam_az_main_rad   = current_beam_az_main_rad;
		notification.tx_info.beam_num_nulls     = current_beam_num_nulls;
		notification.tx_info.beam_use_zf        = current_beam_use_zf;
		for (int _bk = 0; _bk < current_beam_num_nulls; ++_bk)
			notification.tx_info.beam_null_az_rad[_bk] = current_beam_null_az_rad[_bk];

		/* For Co-BF DATA: recompute null direction directly from current MAPC state.
		 * This guards against any stale current_beam_num_nulls value by recomputing
		 * the null at the exact point the notification is generated. */
		if (packet_type == PACKET_TYPE_DATA && wlan.mapc_enabled) {
			int _nulls = 0;
			int _zf = 0;
			double _null_az[MAX_BEAM_NULLS];
			int _bk;
			if (coordinator_ap_id == NODE_ID_NONE) {
				/* Coordinator: null toward each peer AP's associated STA */
				int _g = mapc_active_group_idx;
				for (int _p = 0; _p < wlan.mapc_num_peers[_g] && _nulls < MAX_BEAM_NULLS; ++_p) {
					int _ps = all_node_first_sta_id[wlan.mapc_peer_ap_ids[_g][_p]];
					if (_ps == NODE_ID_NONE) continue;
					double _dx = all_node_x[_ps] - node_params.x;
					double _dy = all_node_y[_ps] - node_params.y;
					_null_az[_nulls++] = atan2(_dy, _dx);
				}
				if (wlan.mapc_method_ids[_g] == CO_BF) _zf = 1;
			} else {
				/* Coordinated AP: null toward coordinator's associated STA */
				int _cs = all_node_first_sta_id[coordinator_ap_id];
				if (_cs != NODE_ID_NONE) {
					double _dx = all_node_x[_cs] - node_params.x;
					double _dy = all_node_y[_cs] - node_params.y;
					_null_az[0] = atan2(_dy, _dx);
					_nulls = 1;
				}
				if (wlan.mapc_method_ids[mapc_active_group_idx] == CO_BF) _zf = 1;
			}
			if (_nulls > 0) {
				notification.tx_info.beam_num_nulls = _nulls;
				notification.tx_info.beam_use_zf    = _zf;
				for (_bk = 0; _bk < _nulls; ++_bk)
					notification.tx_info.beam_null_az_rad[_bk] = _null_az[_bk];
				/* Keep current_beam_* in sync so other callers see the same state */
				current_beam_num_nulls = _nulls;
				current_beam_use_zf    = _zf;
				for (_bk = 0; _bk < _nulls; ++_bk)
					current_beam_null_az_rad[_bk] = _null_az[_bk];
			}
		}
	}

//	// Notify potential changes in the tx power
//	notification.tx_info.flag_change_in_tx_power = sr_state.flag_change_in_tx_power;

	switch(packet_type){

		case PACKET_TYPE_DATA:{
			notification.frame_length = node_params.frame_length;
			notification.tx_info.nav_time = current_nav_time;
			// Preamble puncturing: embed bitmap so receivers can zero out silent sub-channels.
			// Control frames (RTS/CTS/ACK/ICF/...) are never punctured — bitmap stays 0.
			notification.tx_info.pp_punctured_bitmap = pp_punctured_bitmap;
			// Adaptive ACK suppression: predict whether receiver needs to ACK this frame.
			// DSO and NPCA use custom ACK-wait states (STATE_WAIT_ACK_DSO/NPCA) that have
			// no suppressed path on the transmitter side — always require ACK there.
			if (node_state == STATE_TX_DATA_DSO || node_state == STATE_TX_DATA_NPCA) {
				notification.tx_info.ack_required = 1;
			} else {
				notification.tx_info.ack_required = PredictAckNeeded(
					destination_id, wlan.mapc_enabled,
					ack_success_ewma, ack_exchange_count);
			}
			break;
		}

		case PACKET_TYPE_ACK:{
			notification.frame_length = IEEE_AX_ACK_LENGTH;
			notification.tx_info.nav_time = current_nav_time;
			break;
		}

		case PACKET_TYPE_MCS_REQUEST:{
			// Do nothing
			break;
		}

		case PACKET_TYPE_MCS_RESPONSE:{
			for(int i = 0; i < NUM_OPTIONS_CHANNEL_LENGTH; ++i) {
				notification.tx_info.modulation_schemes[i] = mcs_response[i];
			}
			break;
		}

		case PACKET_TYPE_RTS:{
			notification.frame_length = IEEE_AX_RTS_LENGTH;
			notification.tx_info.nav_time = current_nav_time;
			break;
		}

		case PACKET_TYPE_CTS:{
			notification.frame_length = IEEE_AX_CTS_LENGTH;
			notification.tx_info.nav_time = current_nav_time;
			break;
		}

		case PACKET_TYPE_ICF:{
			// MAPC Initial Control Frame — similar size to RTS
			notification.frame_length = IEEE_AX_RTS_LENGTH;
			notification.tx_info.nav_time = current_nav_time;
			break;
		}

		case PACKET_TYPE_ICR:{
			// MAPC Initial Control Response — similar size to CTS
			notification.frame_length = IEEE_AX_CTS_LENGTH;
			notification.tx_info.nav_time = current_nav_time;
			break;
		}

		case PACKET_TYPE_TF:{
			// MAPC Trigger Frame — similar size to RTS
			notification.frame_length = IEEE_AX_RTS_LENGTH;
			notification.tx_info.nav_time = current_nav_time;
			break;
		}

		case PACKET_TYPE_MU_RTS_TXS:{
			// MAPC MU-RTS/TXS — grants coordinated AP TX slot; similar size to RTS
			notification.frame_length = IEEE_AX_RTS_LENGTH;
			notification.tx_info.nav_time = current_nav_time;
			break;
		}

		case PACKET_TYPE_CTS_MAPC:{
			// CTS answering the MU-RTS/TXS: same size as a CTS. Its NAV protects the
			// coordinated AP's slot around the coordinated AP (DATA + its ACK).
			notification.frame_length = IEEE_AX_CTS_LENGTH;
			notification.tx_info.nav_time = current_nav_time;
			break;
		}

		case PACKET_TYPE_ACK_TF:{
			// MAPC ACK Trigger Frame — similar size to RTS/CTS. NAV covers the ACK TF and
			// the BA it solicits (counted from the frame start, as in ComputeNavTime), so
			// that third parties (incl. the peer AP, which restarts contention after its
			// own ACK in the sequential ACK phase) defer until the BA is over.
			notification.frame_length = IEEE_AX_RTS_LENGTH;
			notification.tx_info.nav_time = FixTimeOffset(rts_duration + SIFS + ack_duration, 13, 12);
			break;
		}

		case PACKET_TYPE_NPCA_ICF:{
			notification.frame_length = IEEE_AX_RTS_LENGTH;
			notification.tx_info.nav_time = current_nav_time;
			break;
		}

		case PACKET_TYPE_NPCA_ICR:{
			notification.frame_length = IEEE_AX_CTS_LENGTH;
			notification.tx_info.nav_time = 0;
			break;
		}

		case PACKET_TYPE_DSO_ICF:{
			// DSO Initial Control Frame — similar size to RTS
			notification.frame_length = IEEE_AX_RTS_LENGTH;
			notification.tx_info.nav_time = current_nav_time;
			break;
		}

		case PACKET_TYPE_DSO_ICR:{
			// DSO Initial Control Response — similar size to CTS; timer-modelled, no real frame
			notification.frame_length = IEEE_AX_CTS_LENGTH;
			notification.tx_info.nav_time = 0;
			break;
		}

		default:{
			printf("ERROR: Packet type unknown\n");
			exit(EXIT_FAILURE);
			break;
		}
	}

	// Propagate MAPC group ID (0 for standard non-MAPC frames)
	notification.mapc_group_id = wlan.mapc_group_ids[mapc_active_group_idx];
	notification.tx_info.mapc_time_sharing = mapc_time_sharing_round;
	notification.mapc_target_ap_id = NODE_ID_NONE; // default: no specific target
	notification.mapc_has_data     = TRUE;          // default: assume peer has data
	notification.mapc_traffic_type = current_traffic_type; // sender's own AC

	return notification;

}

/**
 * Send a NACK notification
 * @param "logical_nack" [type LogicalNack]: logical NACK object to be sent
 */
void Node :: SendLogicalNack(LogicalNack logical_nack){

	outportSendLogicalNack(logical_nack);

	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s NACK of packet type %d sent to a:N%d (and b:N%d) with reason %d\n",
		SimTime(), node_params.node_id, node_state, LOG_I00, LOG_LVL4, logical_nack.packet_type,
		logical_nack.node_id_a, logical_nack.node_id_b, logical_nack.loss_reason);

}

/**
 * Sends the response according to the current state (trigger-based operation)
 */
void Node :: SendResponsePacket(trigger_t &){

	switch(node_state){

		case STATE_TX_ACK:{

			LOGS(node_params.save_node_logs,node_logger.file,
				"%.15f;N%d;S%d;%s;%s SIFS completed after receiving DATA, sending ACK...\n",
				SimTime(), node_params.node_id, node_state, LOG_I00, LOG_LVL3);

			outportSelfStartTX(ack_notification);

			// trigger_toFinishTX.Set(SimTime() + current_tx_duration);
			// time_to_trigger = TruncateDouble(SimTime() + FEMTO_VALUE,12) + current_tx_duration;
			time_to_trigger = SimTime() + current_tx_duration;
			trigger_toFinishTX.Set(FixTimeOffset(time_to_trigger,13,12));

			LOGS(node_params.save_node_logs,node_logger.file,
				"%.15f;N%d;S%d;%s;%s TruncateDouble = %.12f - current_tx_duration = %.12f - trigger_toFinishTX = %.12f\n",
				SimTime(), node_params.node_id, node_state, LOG_I00, LOG_LVL3,
				TruncateDouble(SimTime() + FEMTO_VALUE,12), current_tx_duration, trigger_toFinishTX.GetTime());

			break;
		}

		case STATE_TX_CTS:{
			LOGS(node_params.save_node_logs,node_logger.file,
				"%.15f;N%d;S%d;%s;%s SIFS completed after receiving RTS, sending CTS (duration = %f)\n",
				SimTime(), node_params.node_id, node_state, LOG_I00, LOG_LVL3, current_tx_duration);
			outportSelfStartTX(cts_notification);

			time_to_trigger = SimTime() + current_tx_duration;
			trigger_toFinishTX.Set(FixTimeOffset(time_to_trigger,13,12));
			break;
		}

		case STATE_TX_DATA:{
			LOGS(node_params.save_node_logs,node_logger.file,
				"%.15f;N%d;S%d;%s;%s SIFS completed after receiving CTS, sending DATA...\n",
				SimTime(), node_params.node_id, node_state, LOG_I00, LOG_LVL3);
			outportSelfStartTX(data_notification);
			LogPacketIds("TX", num_packets_in_flight, NULL);
			time_to_trigger = SimTime() + current_tx_duration;
			trigger_toFinishTX.Set(FixTimeOffset(time_to_trigger,13,12));
			++node_stats.data_packets_sent;
			++node_stats.data_packets_sent_per_sta[current_destination_id-node_params.node_id-1];

			// Update performance measurements
			++performance_report.data_packets_sent;
			LOGS(node_params.save_node_logs,node_logger.file,
				"%.15f;N%d;S%d;%s;%s Data TX will be finished at %.15f\n",
				SimTime(), node_params.node_id, node_state, LOG_I00, LOG_LVL3,
				trigger_toFinishTX.GetTime());
			break;
		}

		case STATE_TX_ICR:{
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s SIFS (+stagger) completed after receiving ICF, sending ICR...\n",
				SimTime(), node_params.node_id, node_state, LOG_I00, LOG_LVL3);
			outportSelfStartTX(icr_notification);
			time_to_trigger = SimTime() + current_tx_duration;
			trigger_toFinishTX.Set(FixTimeOffset(time_to_trigger, 13, 12));
			break;
		}

		case STATE_TX_NPCA_ICR:{
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s SIFS completed after ICF, sending %s ICR to N%d on [%d,%d]\n",
				SimTime(), node_params.node_id, node_state, LOG_I00, LOG_LVL3,
				(icr_notification.packet_type == PACKET_TYPE_DSO_ICR) ? "DSO" : "NPCA", current_destination_id,
				icr_notification.left_channel, icr_notification.right_channel);
			outportSelfStartTX(icr_notification);
			time_to_trigger = SimTime() + current_tx_duration;
			trigger_toFinishTX.Set(FixTimeOffset(time_to_trigger, 13, 12));
			break;
		}

		case STATE_TX_CTS_MAPC:{
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s SIFS completed after MU-RTS/TXS, sending CTS to N%d...\n",
				SimTime(), node_params.node_id, node_state, LOG_I00, LOG_LVL3, current_destination_id);
			outportSelfStartTX(cts_mapc_notification);
			time_to_trigger = SimTime() + current_tx_duration;
			trigger_toFinishTX.Set(FixTimeOffset(time_to_trigger, 13, 12));
			break;
		}

		case STATE_TX_ACK_TF:{
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s SIFS completed after DATA, sending ACK TF (broadcast)...\n",
				SimTime(), node_params.node_id, node_state, LOG_I00, LOG_LVL3);
			outportSelfStartTX(ack_tf_notification);
			time_to_trigger = SimTime() + current_tx_duration;
			trigger_toFinishTX.Set(FixTimeOffset(time_to_trigger, 13, 12));
			break;
		}

		case STATE_TX_RTS:{
			// MAPC Co-TDMA: sending MU-RTS/TXS after coordinator's own DATA/ACK
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s Sending MU-RTS/TXS to N%d after SIFS\n",
				SimTime(), node_params.node_id, node_state, LOG_I00, LOG_LVL3,
				current_destination_id);
			outportSelfStartTX(mu_rts_notification);
			time_to_trigger = SimTime() + current_tx_duration;
			trigger_toFinishTX.Set(FixTimeOffset(time_to_trigger, 13, 12));
			break;
		}
	}
}

/**
 * Helper for EndBackoff: injects burst packets into the buffer
 */
void Node :: InitiateBurstPackets(){

	// - Add another bunch of packets to the buffer if TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION
	//if(node_params.traffic_model == TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION && last_transmission_successful) {
	if(node_params.traffic_model == TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION) {

		// - Generate the aggregated frames to be sent in the next transmission
		for(int i = 0; i < limited_num_packets_aggregated; ++i){
			new_packet = null_notification;
			new_packet.timestamp_generated = SimTime();
			new_packet.packet_id = last_packet_generated_id;
			new_packet.num_retries = 0;
			buffer.PutPacket(new_packet);
			++last_packet_generated_id;
		}

		// Set "last_transmission_successful" to 0 for the upcoming transmission
		last_transmission_successful = 0;

	}
}

/**
 * Helper for EndBackoff: sets the preoccupancy and toFinishTX triggers.
 * @param "first_packet_type" [type int]: PACKET_TYPE_RTS (RTS/CTS enabled),
 *   PACKET_TYPE_DATA (RTS/CTS disabled)
 */
void Node :: ScheduleTransmission(int first_packet_type){
	// The first limited_num_packets_aggregated packets of the buffer now belong to this
	// attempt (final value, after every TXOP/PPDU cap of PrepareNewTransmission); they
	// leave the buffer only when the attempt is resolved (AckPacketsInFlight /
	// FailPacketsInFlight). The TF is sent in the middle of a MAPC TXOP and does not
	// start a new attempt: the coordinator's DATA is planned again after it.
	if (first_packet_type != PACKET_TYPE_TF) {
		num_packets_in_flight = limited_num_packets_aggregated;
	}

	// A new attempt starts with the first frame of a channel access: not with the DATA
	// of an NPCA/DSO exchange (its ICF started it) nor with a MAPC TF (mid-TXOP)
	if (first_packet_type != PACKET_TYPE_TF
			&& node_state != STATE_TX_DATA_NPCA && node_state != STATE_TX_DATA_DSO) {
		++current_tx_attempt;
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s -------------------------------------\n",
			SimTime(), node_params.node_id, node_state, LOG_D08, LOG_LVL2);
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s TRANSMISSION #%d STARTED\n",
			SimTime(), node_params.node_id, node_state, LOG_D08, LOG_LVL2,
			current_tx_attempt);
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s -------------------------------------\n",
			SimTime(), node_params.node_id, node_state, LOG_D08, LOG_LVL2);
	}

	if (first_packet_type == PACKET_TYPE_RTS) {
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s Transmission of RTS #%d started\n",
			SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL3, rts_notification.packet_id);
		++node_stats.rts_cts_sent;
		++node_stats.rts_cts_sent_per_sta[current_destination_id-node_params.node_id-1];
		++performance_report.rts_cts_sent;
	} else if (first_packet_type == PACKET_TYPE_ICF || first_packet_type == PACKET_TYPE_DSO_ICF
			|| first_packet_type == PACKET_TYPE_NPCA_ICF) {
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s Transmission of ICF #%d started\n",
			SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL3, icf_notification.packet_id);
		++node_stats.rts_cts_sent;
		++performance_report.rts_cts_sent;
		// ICF is broadcast — no per-STA breakdown (rts_cts_sent_per_sta not updated)
	} else if (first_packet_type == PACKET_TYPE_TF) {
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s Transmission of TF #%d started\n",
			SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL3, tf_notification.packet_id);
	} else if (first_packet_type == PACKET_TYPE_MU_RTS_TXS) {
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s Transmission of MU-RTS/TXS #%d started\n",
			SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL3, mu_rts_notification.packet_id);
	} else {
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s Transmission of DATA #%d started\n",
			SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL3, data_notification.packet_id);
		LogPacketIds("TX", num_packets_in_flight, NULL);
		// 2-way path (no RTS/CTS): count DATA TX here since SendResponsePacket is never called
		++node_stats.data_packets_sent;
		++node_stats.data_packets_sent_per_sta[current_destination_id - node_params.node_id - 1];
		++performance_report.data_packets_sent;
	}

	// ------------------------------------------------------------------------
	// Sergio on 07 Dec 2017: add transmission time to spectrum utilization
	for(int c = current_left_channel; c <= current_right_channel; ++c){
		node_stats.total_time_channel_busy_per_channel[c] += current_tx_duration;
	}
	// ------------------------------------------------------------------------

	// MAPC frame answering the end of another one (ICR, TF, MU-RTS/TXS): it starts
	// SIFS later, as any response frame, and without the random tie-breaking offset
	// (there is no backoff tie to break, and the peer's timers allow no slack).
	double sifs_offset = 0;
	if (mapc_sifs_start) {
		sifs_offset = SIFS;
		time_rand_value = 0;
		mapc_sifs_start = FALSE;
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s Frame starts after SIFS (at %.12f)\n",
			SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL3, SimTime() + SIFS);
	}

	// Send preoccupancy trigger and trigger to finish transmission
	time_to_trigger = SimTime() + sifs_offset + time_rand_value;
	trigger_preoccupancy.Set(FixTimeOffset(time_to_trigger,13,12));
	if (first_packet_type == PACKET_TYPE_RTS) {
		rts_notification.tx_info.preoccupancy_duration = time_rand_value;
	} else if (first_packet_type == PACKET_TYPE_ICF || first_packet_type == PACKET_TYPE_DSO_ICF
			|| first_packet_type == PACKET_TYPE_NPCA_ICF) {
		icf_notification.tx_info.preoccupancy_duration = time_rand_value;
	} else if (first_packet_type == PACKET_TYPE_TF) {
		tf_notification.tx_info.preoccupancy_duration = time_rand_value;
	} else if (first_packet_type == PACKET_TYPE_MU_RTS_TXS) {
		mu_rts_notification.tx_info.preoccupancy_duration = time_rand_value;
	} else {
		data_notification.tx_info.preoccupancy_duration = time_rand_value;
	}

	time_to_trigger = SimTime() + sifs_offset + current_tx_duration;

	trigger_toFinishTX.Set(FixTimeOffset(time_to_trigger,13,12));
	trigger_start_backoff.Cancel();	// Safety instruction
}

/**
 * Per-packet trace: log a list of packet IDs, compressed into ranges, e.g.
 * "PKT TX ids=[157-170] 14 packet(s) to N1 (attempt 1/4)". Events: TX (DATA transmission
 * started), ACKED, RETRY (attempt failed, packets kept for a retry), LOST (dropped at the
 * retry limit), KEPT (attempt abandoned before its ACK/timeout; packets stay queued).
 * Parsed by input/tests/buffer_accounting/check_buffer_accounting.py.
 * @param "event" [type const char*]: event name
 * @param "ids" [type std::vector<int>]: packet IDs
 * @param "suffix" [type const char*]: text appended to the line
 */
void Node :: LogPacketIdList(const char *event, const std::vector<int> &ids, const char *suffix) {
	if (!node_params.save_node_logs || ids.empty()) return;
	std::string txt;
	char tmp[48];
	size_t i = 0;
	while (i < ids.size()) {
		int first = ids[i];
		int last = first;
		while (i + 1 < ids.size() && ids[i + 1] == last + 1) {
			++i;
			++last;
		}
		if (first == last) sprintf(tmp, "%s%d", txt.empty() ? "" : ",", first);
		else sprintf(tmp, "%s%d-%d", txt.empty() ? "" : ",", first, last);
		txt.append(tmp);
		++i;
	}
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s PKT %s ids=[%s] %d packet(s) to N%d %s\n",
		SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3,
		event, txt.c_str(), (int) ids.size(), current_destination_id, suffix);
}

/**
 * Per-packet trace for the first num_packets packets of the buffer.
 * With suffix == NULL (used for TX), one line is written per attempt number, so that
 * retransmitted packets and new packets sharing an A-MPDU are told apart.
 * @param "event" [type const char*]: event name
 * @param "num_packets" [type int]: number of packets from the head of the buffer
 * @param "suffix" [type const char*]: text appended to the line, or NULL (attempt number)
 */
void Node :: LogPacketIds(const char *event, int num_packets, const char *suffix) {
	if (!node_params.save_node_logs) return;
	if (num_packets > buffer.QueueSize()) num_packets = buffer.QueueSize();
	if (num_packets <= 0) return;
	if (suffix != NULL) {
		std::vector<int> ids;
		for (int i = 0; i < num_packets; ++i) ids.push_back(buffer.m_queue[i].packet_id);
		LogPacketIdList(event, ids, suffix);
		return;
	}
	std::map<int, std::vector<int> > ids_per_retries;	// failed attempts so far -> IDs
	for (int i = 0; i < num_packets; ++i) {
		ids_per_retries[buffer.m_queue[i].num_retries].push_back(buffer.m_queue[i].packet_id);
	}
	char attempt[64];
	for (std::map<int, std::vector<int> >::reverse_iterator it = ids_per_retries.rbegin();
			it != ids_per_retries.rend(); ++it) {
		sprintf(attempt, "(attempt %d/%d)", it->first + 1, node_params.max_retries + 1);
		LogPacketIdList(event, it->second, attempt);
	}
}

/**
 * Number of packets of the current attempt, bounded by the buffer size (with a warning
 * if they disagree, which would mean the in-flight bookkeeping went wrong).
 */
int Node :: ClampPacketsInFlight() {
	if (num_packets_in_flight > buffer.QueueSize()) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s WARNING: %d packet(s) in flight but only %d queued\n",
			SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL2,
			num_packets_in_flight, buffer.QueueSize());
		num_packets_in_flight = buffer.QueueSize();
	}
	return num_packets_in_flight;
}

/**
 * The current attempt was ACKed: log its packets and remove them from the buffer.
 * The full-buffer model (TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION) keeps its own handling:
 * its synthetic buffer is flushed and refilled by PrepareNewTransmission before every TXOP.
 */
void Node :: AckPacketsInFlight() {
	int n = ClampPacketsInFlight();
	LogPacketIds("ACKED", n, "");
	if (node_params.traffic_model != TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION) {
		for (int i = 0; i < n; ++i) buffer.DelFirstPacket();
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s Data packet/s removed from buffer (queue: %d/%d).\n",
			SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3,
			buffer.QueueSize(), PACKET_BUFFER_SIZE);
	}
	num_packets_in_flight = 0;
}

/**
 * The current attempt failed (ACK or CTS/ICR timeout). Retries are counted per packet, as
 * in 802.11 with A-MPDU and Block Ack: every packet of the attempt adds one failed attempt
 * to its own counter; packets that exceed node_params.max_retries are dropped (logged LOST,
 * counted in data_frames_lost_retry and removed from the buffer), the others stay queued in
 * their order and are sent again (logged RETRY), possibly together with newer packets.
 * The full-buffer model has no retransmissions: all its packets are counted as lost.
 * @param "num_retained" [type int*]: output, packets kept for a retry
 * @return number of packets dropped at the retry limit
 */
int Node :: FailPacketsInFlight(int *num_retained) {
	int n = ClampPacketsInFlight();
	*num_retained = 0;
	num_packets_in_flight = 0;
	if (n == 0) return 0;
	char suffix[96];
	if (node_params.traffic_model == TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION) {
		LogPacketIds("LOST", n, "(full-buffer model: no retransmissions)");
		node_stats.data_frames_lost_retry += n;
		return n;
	}
	std::vector<int> lost_ids;
	std::map<int, std::vector<int> > retry_ids;	// new retry number -> IDs
	for (int i = 0; i < n; ++i) {
		Notification &packet = buffer.m_queue[i];
		++packet.num_retries;
		if (packet.num_retries > node_params.max_retries) lost_ids.push_back(packet.packet_id);
		else retry_ids[packet.num_retries].push_back(packet.packet_id);
	}
	for (std::map<int, std::vector<int> >::iterator it = retry_ids.begin(); it != retry_ids.end(); ++it) {
		sprintf(suffix, "(retry %d/%d follows)", it->first, node_params.max_retries);
		LogPacketIdList("RETRY", it->second, suffix);
		*num_retained += (int) it->second.size();
	}
	int num_dropped = 0;
	if (!lost_ids.empty()) {
		sprintf(suffix, "(dropped after %d attempt(s))", node_params.max_retries + 1);
		LogPacketIdList("LOST", lost_ids, suffix);
		for (int i = n - 1; i >= 0; --i) {
			if (buffer.m_queue[i].num_retries > node_params.max_retries) {
				buffer.DeletePacketIn(i);
				++num_dropped;
			}
		}
		node_stats.data_frames_lost_retry += num_dropped;
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s Data packet/s removed from buffer (queue: %d/%d).\n",
			SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3,
			buffer.QueueSize(), PACKET_BUFFER_SIZE);
	}
	if (*num_retained > 0) ++node_stats.data_packets_retried;
	return num_dropped;
}

/**
 * Helper for EndBackoff: selects destination, MCS, builds the first-frame notification
 */
void Node :: PrepareNewTransmission() {

	// Identify the channel range to TX in depending on the channel bonding scheme and free channels
	int ix_mcs_per_node (current_destination_id - wlan.list_sta_id[0]);

	// Get the transmission channels (with puncturing, the whole PP block, punctured edges included)
	GetTxRangeWithPuncturing(channels_for_tx, pp_punctured_bitmap,
		&current_left_channel, &current_right_channel);

	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s Transmission is possible in range: %d - %d\n",
		SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL3, current_left_channel, current_right_channel);

	int previous_num_channels = num_channels_tx;
	num_channels_tx = current_right_channel - current_left_channel + 1;
	++node_stats.num_trials_tx_per_num_channels[(int)log2(num_channels_tx)];
	int ix_num_channels_used (log2(num_channels_tx));

	// Preamble puncturing: count active (non-punctured) channels for throughput scaling.
	// For non-PP scenarios channels_for_tx[] has no gaps, so the count equals num_channels_tx.
	int num_active_channels_tx = 0;
	{
		int _c;
		for (_c = 0; _c < NUM_CHANNELS_KOMONDOR; ++_c)
			if (channels_for_tx[_c] == TRUE) ++num_active_channels_tx;
		if (num_active_channels_tx == 0) num_active_channels_tx = num_channels_tx;
	}

	if(previous_num_channels != num_channels_tx) sr_state.flag_change_in_tx_power = TRUE;

	// Get the current modulation according to the channels selected for transmission
	//int ix_mcs_per_node (current_destination_id - wlan.list_sta_id[0]);
	current_modulation = mcs_per_node[ix_mcs_per_node][ix_num_channels_used];
	// Fallback: MCS not yet exchanged (first NPCA/DSO attempt before EndBackoff fires)
	if (current_modulation <= 0) current_modulation = MODULATION_BPSK_1_2;

	// ********************************************************
	// Flexible packet aggregation

	// Coordinator ICF: clear stale per-AP budget from previous coordinated role
	if (wlan.mapc_enabled && coordinator_ap_id == NODE_ID_NONE
			&& exchange_sequence.frame_types[0] == PACKET_TYPE_ICF) {
		mapc_txop_per_ap_data_duration = 0.0;
		mapc_txop_peer_data_duration   = 0.0;
		mapc_icr_requested_duration    = 0.0;
	}

	//  - Delete / flush packets from the previous transmission
	// Exception too: the DATA of an NPCA/DSO exchange sends the packets planned at its ICF
	// (flushing them generated new packets and skipped the IDs of the planned ones).
	if (node_params.traffic_model == TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION
			&& node_state != STATE_TX_DATA_NPCA && node_state != STATE_TX_DATA_DSO
			&& !(wlan.mapc_enabled && coordinator_ap_id == NODE_ID_NONE
				 && exchange_sequence.frame_types[0] != PACKET_TYPE_ICF)) {
		// Full-buffer: flush ALL stale packets before each new TXOP so that packets
		// added by the previous InitiateBurstPackets call (which uses the pre-TXOP-cap
		// lnpa, e.g. ~40) do not accumulate when the TXOP cap allows fewer transmissions
		// (e.g. 4 for VO). Without this flush, VO/VI build a multi-second backlog because
		// ~40 packets are added per call but only 4 (VO) or 8 (VI) are deleted.
		// Exception: MAPC coordinator DATA path — buffer was pre-filled at ICF time;
		// preserve those packets so the DATA lnpa is computed correctly.
		while (buffer.QueueSize() > 0) {
			buffer.DelFirstPacket();
		}
	}
	// Other traffic models: nothing is deleted here. The packets of an attempt are
	// removed from the buffer when that attempt is resolved -- ACKed (STATE_RX_ACK,
	// or ACK suppressed; AckPacketsInFlight) or, on a failure, dropped once they exceed
	// the retry limit (AckTimeout/CtsTimeout; FailPacketsInFlight). Packets with retries left, or
	// of an attempt abandoned before its ACK/timeout, simply stay at the head of
	// the queue and are sent again.
	// (Deleting here instead, using the size of the previous A-MPDU, deleted the
	// packets of failed attempts as if ACKed and, on the MAPC Co-SR peer path, kept
	// already-ACKed packets queued so that they were sent and counted again.)
	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s Buffer before planning this attempt (queue: %d/%d).\n",
		SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3,
		buffer.QueueSize(), PACKET_BUFFER_SIZE);

	// - Number of packets to be aggregated: min(current buffer size, max num packets aggregated)
	if(buffer.QueueSize() > node_params.max_num_packets_aggregated || node_params.traffic_model == TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION){
		current_num_packets_aggregated = node_params.max_num_packets_aggregated;
	} else {
		current_num_packets_aggregated = buffer.QueueSize();
	}

	// data rate depending on CB and streams: Nsc * ym * yc * SUSS
	// Preamble puncturing: GetNumberSubcarriers uses the full range (for correct MCS bandwidth class),
	// then scaled down by the active-to-range ratio to reflect punctured sub-channels.
	bits_ofdm_sym =  GetNumberSubcarriers(num_channels_tx) *
		Mcs_array::modulation_bits[current_modulation-1] *
		Mcs_array::coding_rates[current_modulation-1] *
		IEEE_AX_SU_SPATIAL_STREAMS *
		((double)num_active_channels_tx / (double)num_channels_tx);

	// Update the number of packets to aggregate (just in case that the max PPDU is exceeded with the current MCS)
	limited_num_packets_aggregated = FindMaximumPacketsAggregated
		(current_num_packets_aggregated, node_params.frame_length, bits_ofdm_sym);

	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s Num. of packets to aggregate: %d/%d (last_transmission_successful=%d)\n",
		SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL4,
		limited_num_packets_aggregated, node_params.max_num_packets_aggregated, last_transmission_successful);

	// Guard: abort if the buffer is empty for non-full-buffer traffic (e.g., Poisson).
	// Transmitting 0 packets wastes the TXOP and produces invalid frame durations.
	if (limited_num_packets_aggregated == 0
			&& node_params.traffic_model != TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s Buffer empty; aborting TX and restarting (no CW increase).\n",
			SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3);
		RestartNode(FALSE);
		return;
	}

	// TODO: ADD TRANSMISSION DELAY

	// ********************************************************
	// Buffer fill timing:
	//   MAPC coordinator + full-buffer model (99): fill at ICF time (before TXOP announcement)
	//   All other cases: fill at DATA preparation time (non-ICF path)
	if (wlan.mapc_enabled && coordinator_ap_id == NODE_ID_NONE
			&& node_params.traffic_model == TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION) {
		if (exchange_sequence.frame_types[0] == PACKET_TYPE_ICF) {
			InitiateBurstPackets(); // Pre-fill before ICF so lnpa is known at TXOP start
		}
		// For MAPC coordinator DATA path: buffer was pre-filled at ICF time; skip
	} else {
		// Standard, coordinated AP, or non-full-buffer MAPC: fill before DATA
		// (NPCA/DSO DATA: the packets were generated at the ICF; see ResizeIcfPlannedPackets)
		if (exchange_sequence.frame_types[0] != PACKET_TYPE_ICF
				&& node_state != STATE_TX_DATA_NPCA && node_state != STATE_TX_DATA_DSO) {
			InitiateBurstPackets();
		}
	}
	// ********************************************************


	// Compute all packets durations (RTS, CTS, DATA and ACK) and NAV time
	ComputeFramesDuration(&rts_duration, &cts_duration, &data_duration, &ack_duration,
		num_channels_tx, current_modulation, limited_num_packets_aggregated, node_params.frame_length, bits_ofdm_sym);

	// TXOP split: save budget at ICF time; cap DATA duration to per-AP allocation
	if (wlan.mapc_enabled && coordinator_ap_id == NODE_ID_NONE
			&& exchange_sequence.frame_types[0] == PACKET_TYPE_ICF) {
		// Coordinator ICF path: record full data_duration as TXOP budget
		mapc_txop_data_budget = data_duration;
	} else if (wlan.mapc_enabled
			&& (wlan.mapc_txop_splits[mapc_active_group_idx] == TXOP_SPLIT_EQUAL
				|| wlan.mapc_txop_splits[mapc_active_group_idx] == TXOP_SPLIT_REMAINDER)
			&& mapc_txop_per_ap_data_duration > 0.0
			&& exchange_sequence.frame_types[0] != PACKET_TYPE_ICF) {
		// DATA path (coordinator or coordinated AP): reduce lnpa to fit within budget
		while (limited_num_packets_aggregated > 1 && data_duration > mapc_txop_per_ap_data_duration) {
			--limited_num_packets_aggregated;
			ComputeFramesDuration(&rts_duration, &cts_duration, &data_duration, &ack_duration,
				num_channels_tx, current_modulation, limited_num_packets_aggregated, node_params.frame_length, bits_ofdm_sym);
		}
		// Co-BF/Co-SR: if AP has fewer packets than the TXOP slot, pad data_duration
		// to the allocated value so both APs' DATA frames end at the same time.
		// Co-TDMA (and Co-SR time-sharing fallback) is excluded (sequential slots; each
		// AP uses its natural duration).
		if (!MapcTimeSharingTxop()
				&& data_duration < mapc_txop_per_ap_data_duration) {
			data_duration = mapc_txop_per_ap_data_duration;
		}
	}

	// EDCA TXOP limit: reduce aggregation to fit within the per-AC TXOP_Limit.
	// Only active for BACKOFF_EDCA and ACs with TXOP_Limit > 0 (VO, VI).
	// ACs with TXOP_Limit = 0 (BE, BK) send a single PPDU per channel access: their A-MPDU
	// size is already bounded by IEEE_AX_MAX_PPDU_DURATION (applied above).
	if (node_params.backoff_type == BACKOFF_EDCA) {
		double edca_txop_limit = ComputeTxopLimit(current_traffic_type, node_params.edca_param_set);
		if (edca_txop_limit > 0.0) {
			while (limited_num_packets_aggregated > 1 && data_duration > edca_txop_limit) {
				--limited_num_packets_aggregated;
				ComputeFramesDuration(&rts_duration, &cts_duration, &data_duration, &ack_duration,
					num_channels_tx, current_modulation, limited_num_packets_aggregated,
					node_params.frame_length, bits_ofdm_sym);
			}
		}
	}

	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s Transmitting (N_agg = %d) in %d channels using modulation %d (%.0f bits per OFDM symbol ---> %.2f Mbps) \n",
		SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL4, limited_num_packets_aggregated,
		(int) pow(2, ix_num_channels_used), current_modulation, bits_ofdm_sym,
		bits_ofdm_sym/IEEE_AX_OFDM_SYMBOL_GI32_DURATION * pow(10,-6));

	if(sr_state.mapc_cosr_active || (sr_state.spatial_reuse_enabled && sr_state.txop_sr_identified)) {
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s Using tx power = %f dBm \n",
			SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL4,
			ConvertPower(PW_TO_DBM, sr_state.current_tx_power_sr));
	} else {
		LOGS(node_params.save_node_logs,node_logger.file,
			"%.15f;N%d;S%d;%s;%s Using tx power = %f dBm \n",
			SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL4,
			ConvertPower(PW_TO_DBM, current_tx_power));
	}


	// --- Per-TXOP beamforming: update beam direction and null directions ---
	if (node_params.beamforming_enabled) {
		double _bf_dx, _bf_dy;
		// Main beam: steer toward current destination
		_bf_dx = all_node_x[current_destination_id] - node_params.x;
		_bf_dy = all_node_y[current_destination_id] - node_params.y;
		current_beam_az_main_rad = atan2(_bf_dy, _bf_dx);
		current_beam_num_nulls = 0;
		current_beam_use_zf = 0;	/* default: projection (standalone BF) */

		if (wlan.mapc_enabled && coordinator_ap_id == NODE_ID_NONE) {
			// MAPC coordinator: null toward each peer AP's associated STA
			int _g = mapc_active_group_idx;
			for (int _p = 0; _p < wlan.mapc_num_peers[_g]
					&& current_beam_num_nulls < MAX_BEAM_NULLS; ++_p) {
				int _peer_sta = all_node_first_sta_id[wlan.mapc_peer_ap_ids[_g][_p]];
				if (_peer_sta == NODE_ID_NONE) continue;
				_bf_dx = all_node_x[_peer_sta] - node_params.x;
				_bf_dy = all_node_y[_peer_sta] - node_params.y;
				current_beam_null_az_rad[current_beam_num_nulls++] = atan2(_bf_dy, _bf_dx);
			}
			// Co-BF: use ZF precoding for simultaneous transmissions
			if (wlan.mapc_method_ids[_g] == CO_BF)
				current_beam_use_zf = 1;
		} else if (wlan.mapc_enabled && coordinator_ap_id != NODE_ID_NONE) {
			// MAPC coordinated AP: null toward coordinator's associated STA
			int _coord_sta = all_node_first_sta_id[coordinator_ap_id];
			if (_coord_sta != NODE_ID_NONE) {
				_bf_dx = all_node_x[_coord_sta] - node_params.x;
				_bf_dy = all_node_y[_coord_sta] - node_params.y;
				current_beam_null_az_rad[0] = atan2(_bf_dy, _bf_dx);
				current_beam_num_nulls = 1;
			}
			// Co-BF: use ZF precoding for simultaneous transmissions
			if (wlan.mapc_method_ids[mapc_active_group_idx] == CO_BF)
				current_beam_use_zf = 1;
		}
	}

	// No DSO on the NPCA channel
	if (npca_on_npca_channel) dso_tx_flag = 0;

	// NPCA DATA phase
	if (node_state == STATE_TX_DATA_NPCA) {
		double _npca_pre = (double)(NPCA_ICF_DURATION_US + NPCA_SWITCH_TIME_US
			+ NPCA_ICR_DURATION_US) * MICRO_VALUE + 2.0 * SIFS;
		double _npca_cap = IEEE_AX_MAX_PPDU_DURATION - _npca_pre - SIFS - ack_duration;
		// The NPCA TXOP must end (ACK included) by the end of the OBSS TXOP; DATA
		// starts SIFS after the ICR, i.e., after now
		double _npca_dl_cap = NpcaDataDurationCap(SimTime() + SIFS, ack_duration);
		if (_npca_dl_cap < _npca_cap) _npca_cap = _npca_dl_cap;
		if (_npca_cap < 0.0) _npca_cap = 0.0;
		while (limited_num_packets_aggregated > 1 && data_duration > _npca_cap) {
			--limited_num_packets_aggregated;
			ComputeFramesDuration(&rts_duration, &cts_duration, &data_duration, &ack_duration,
				num_channels_tx, current_modulation, limited_num_packets_aggregated,
				node_params.frame_length, bits_ofdm_sym);
		}
		ResizeIcfPlannedPackets();
		current_tx_duration = data_duration;
		current_nav_time = ComputeNavTime(STATE_TX_DATA, rts_duration, cts_duration,
			data_duration, ack_duration, SIFS);
		current_nav_time = FixTimeOffset(current_nav_time, 13, 12);
		time_rand_value = 0;
		int _rand_npca (2 + rand() % (MAX_NUM_RAND_TIME-2));
		time_rand_value = (double)_rand_npca * MAX_DIFFERENCE_SAME_TIME/MAX_NUM_RAND_TIME;
		time_rand_value = FixTimeOffset(time_rand_value, 13, 12);
		current_nav_time = current_nav_time - time_rand_value;
		Notification _fp_npca = buffer.GetFirstPacket();
		data_notification = GenerateNotification(PACKET_TYPE_DATA, current_destination_id,
			_fp_npca.packet_id, limited_num_packets_aggregated,
			_fp_npca.timestamp_generated, current_tx_duration);
		sr_state.flag_change_in_tx_power = FALSE;
		ScheduleTransmission(PACKET_TYPE_DATA);
	} else

	// DSO DATA phase (after the ICR). The PPDU spans from P20 to the DSO subband, punctured as
	// the ICF (channels_for_tx/pp_punctured_bitmap restored at the ICR end), so that P20 is
	// occupied; the STA's data is on its DSO subband only, at the MCS for the PPDU width
	// (the AP's power is spread over the whole PPDU).
	if (node_state == STATE_TX_DATA_DSO && dso_mu_active) {

		DsoMuPrepareData();

	} else if (node_state == STATE_TX_DATA_DSO) {

		int _dso_nch = dso_channels_for_tx[1] - dso_channels_for_tx[0] + 1;
		int _dso_mcs = mcs_per_node[ix_mcs_per_node][(int)log2((double)(current_right_channel - current_left_channel + 1))];	// PPDU width: power spread over it
		if (_dso_mcs <= 0) _dso_mcs = MODULATION_BPSK_1_2;
		double _dso_bpsy = GetNumberSubcarriers(_dso_nch)
			* Mcs_array::modulation_bits[_dso_mcs - 1]
			* Mcs_array::coding_rates[_dso_mcs - 1]
			* IEEE_AX_SU_SPATIAL_STREAMS;
		current_modulation = _dso_mcs;
		bits_ofdm_sym = _dso_bpsy;
		limited_num_packets_aggregated = FindMaximumPacketsAggregated
			(current_num_packets_aggregated, node_params.frame_length, _dso_bpsy);
		ComputeFramesDuration(&rts_duration, &cts_duration, &data_duration, &ack_duration,
			_dso_nch, _dso_mcs, limited_num_packets_aggregated,
			node_params.frame_length, _dso_bpsy);
		// PPDU cap (same as planned at the ICF)
		double _dso_pre = (double)(DSO_ICF_DURATION_US + DSO_SWITCH_TIME_US
			+ DSO_ICR_DURATION_US) * MICRO_VALUE + 2.0 * SIFS;
		double _dso_cap = IEEE_AX_MAX_PPDU_DURATION - _dso_pre - SIFS - ack_duration;
		if (_dso_cap < 0.0) _dso_cap = 0.0;
		while (limited_num_packets_aggregated > 1 && data_duration > _dso_cap) {
			--limited_num_packets_aggregated;
			ComputeFramesDuration(&rts_duration, &cts_duration, &data_duration, &ack_duration,
				_dso_nch, _dso_mcs, limited_num_packets_aggregated,
				node_params.frame_length, _dso_bpsy);
		}
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s DSO DATA: N_agg = %d on the DSO subband [%d,%d] with modulation %d (%.0f bits per OFDM symbol); PPDU on [%d,%d]\n",
			SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL4, limited_num_packets_aggregated,
			dso_channels_for_tx[0], dso_channels_for_tx[1], _dso_mcs, _dso_bpsy,
			current_left_channel, current_right_channel);

		ResizeIcfPlannedPackets();
		current_tx_duration = data_duration;
		current_nav_time = ComputeNavTime(STATE_TX_DATA, rts_duration, cts_duration,
			data_duration, ack_duration, SIFS);
		current_nav_time = FixTimeOffset(current_nav_time, 13, 12);

		time_rand_value = 0;
		int _rand_dso (2 + rand() % (MAX_NUM_RAND_TIME-2));
		time_rand_value = (double)_rand_dso * MAX_DIFFERENCE_SAME_TIME/MAX_NUM_RAND_TIME;
		time_rand_value = FixTimeOffset(time_rand_value, 13, 12);
		current_nav_time = current_nav_time - time_rand_value;

		Notification _fp_dso = buffer.GetFirstPacket();
		data_notification = GenerateNotification(PACKET_TYPE_DATA, current_destination_id,
			_fp_dso.packet_id, limited_num_packets_aggregated,
			_fp_dso.timestamp_generated, current_tx_duration);
		data_notification.tx_info.dso_tx = 1;
		data_notification.tx_info.dso_subband_left  = dso_channels_for_tx[0];
		data_notification.tx_info.dso_subband_right = dso_channels_for_tx[1];
		sr_state.flag_change_in_tx_power = FALSE;
		ScheduleTransmission(PACKET_TYPE_DATA);

	} else if (exchange_sequence.frame_types[0] == PACKET_TYPE_NPCA_ICF) {

		// NPCA ICF phase: send ICF on NPCA subband
		node_state = STATE_TX_NPCA_ICF;
		current_tx_duration = (double)NPCA_ICF_DURATION_US * MICRO_VALUE;
		// Channel range already set by EndNpcaBackoff
		{
			int _nl = current_left_channel, _nr = current_right_channel;
			int _npca_nch = _nr - _nl + 1;
			int _npca_mcs = mcs_per_node[ix_mcs_per_node][(int)log2((double)_npca_nch)];
			if (_npca_mcs <= 0) _npca_mcs = MODULATION_BPSK_1_2;
			double _npca_bpsy = GetNumberSubcarriers(_npca_nch)
				* Mcs_array::modulation_bits[_npca_mcs - 1]
				* Mcs_array::coding_rates[_npca_mcs - 1]
				* IEEE_AX_SU_SPATIAL_STREAMS;
			ComputeFramesDuration(&rts_duration, &cts_duration, &data_duration, &ack_duration,
				_npca_nch, _npca_mcs, limited_num_packets_aggregated,
				node_params.frame_length, _npca_bpsy);
			// Announce the DATA that fits before the end of the OBSS TXOP and within the
			// PPDU cap (as in the DATA phase)
			double _icf_cap = NpcaDataDurationCap(SimTime() + current_tx_duration + SIFS
				+ (double)NPCA_ICR_DURATION_US * MICRO_VALUE + SIFS, ack_duration);
			double _icf_ppdu_cap = IEEE_AX_MAX_PPDU_DURATION - ((double)(NPCA_ICF_DURATION_US
				+ NPCA_SWITCH_TIME_US + NPCA_ICR_DURATION_US) * MICRO_VALUE + 2.0 * SIFS)
				- SIFS - ack_duration;
			if (_icf_ppdu_cap < _icf_cap) _icf_cap = _icf_ppdu_cap;
			while (limited_num_packets_aggregated > 1 && data_duration > _icf_cap) {
				--limited_num_packets_aggregated;
				ComputeFramesDuration(&rts_duration, &cts_duration, &data_duration, &ack_duration,
					_npca_nch, _npca_mcs, limited_num_packets_aggregated,
					node_params.frame_length, _npca_bpsy);
			}
		}
		// NAV, from the ICF start (as every NAV): ICF + SIFS + ICR + SIFS + DATA + SIFS + ACK
		// (the STA is already on the NPCA channel: no switch within the exchange)
		current_nav_time = current_tx_duration + SIFS + (double)NPCA_ICR_DURATION_US * MICRO_VALUE
			+ SIFS + data_duration + SIFS + ack_duration;
		current_nav_time = FixTimeOffset(current_nav_time, 13, 12);
		time_rand_value = 0;
		int _rand_npca_icf (2 + rand() % (MAX_NUM_RAND_TIME-2));
		time_rand_value = (double)_rand_npca_icf * MAX_DIFFERENCE_SAME_TIME/MAX_NUM_RAND_TIME;
		time_rand_value = FixTimeOffset(time_rand_value, 13, 12);
		current_nav_time = current_nav_time - time_rand_value;
		// ICF on the NPCA channels only (set by EndNpcaBackoff): the BSS primary is busy with
		// the OBSS PPDU that triggered NPCA, and the STAs listen on the NPCA primary.
		icf_notification = GenerateNotification(PACKET_TYPE_NPCA_ICF, current_destination_id,
			(buffer.QueueSize() > 0) ? buffer.GetFirstPacket().packet_id : last_packet_generated_id,
			limited_num_packets_aggregated,
			SimTime(), current_tx_duration);
		npca_txop_active = 1;
		sr_state.flag_change_in_tx_power = FALSE;
		ScheduleTransmission(PACKET_TYPE_NPCA_ICF);

	} else if (exchange_sequence.frame_types[0] == PACKET_TYPE_DSO_ICF && dso_mu_active) {

		DsoMuPrepareIcf();

	} else if (exchange_sequence.frame_types[0] == PACKET_TYPE_DSO_ICF) {

		// DSO ICF, sent over the channels won by the channel access, from P20 to the DSO
		// subband (busy channels in between punctured; range set at the top of this function). Its padding (DSO padding delay) lets the STA
		// switch to the DSO subband before the ICR, sent SIFS after the ICF end.
		node_state = STATE_TX_DSO_ICF;
		current_tx_duration = (double)(DSO_ICF_DURATION_US + DSO_SWITCH_TIME_US) * MICRO_VALUE;

		// Plan the DATA for the DSO subband (narrower than the range planned above, which is
		// the primary range): A-MPDU and caps as in the DATA phase, so that the ICF NAV covers
		// the DATA actually sent
		{
			int _dso_nch = dso_channels_for_tx[1] - dso_channels_for_tx[0] + 1;
			int _dso_mcs = mcs_per_node[ix_mcs_per_node][(int)log2((double)(current_right_channel - current_left_channel + 1))];	// PPDU width: power spread over it
			if (_dso_mcs <= 0) _dso_mcs = MODULATION_BPSK_1_2;
			double _dso_bpsy = GetNumberSubcarriers(_dso_nch)
				* Mcs_array::modulation_bits[_dso_mcs - 1]
				* Mcs_array::coding_rates[_dso_mcs - 1]
				* IEEE_AX_SU_SPATIAL_STREAMS;
			limited_num_packets_aggregated = FindMaximumPacketsAggregated
				(current_num_packets_aggregated, node_params.frame_length, _dso_bpsy);
			ComputeFramesDuration(&rts_duration, &cts_duration, &data_duration, &ack_duration,
				_dso_nch, _dso_mcs, limited_num_packets_aggregated,
				node_params.frame_length, _dso_bpsy);
			double _dso_pre = (double)(DSO_ICF_DURATION_US + DSO_SWITCH_TIME_US
				+ DSO_ICR_DURATION_US) * MICRO_VALUE + 2.0 * SIFS;
			double _dso_cap = IEEE_AX_MAX_PPDU_DURATION - _dso_pre - SIFS - ack_duration;
			if (_dso_cap < 0.0) _dso_cap = 0.0;
			while (limited_num_packets_aggregated > 1 && data_duration > _dso_cap) {
				--limited_num_packets_aggregated;
				ComputeFramesDuration(&rts_duration, &cts_duration, &data_duration, &ack_duration,
					_dso_nch, _dso_mcs, limited_num_packets_aggregated,
					node_params.frame_length, _dso_bpsy);
			}
		}

		// NAV, from the ICF start (as every NAV): ICF (padding included) + SIFS + ICR + SIFS + DATA + SIFS + ACK
		current_nav_time = current_tx_duration + SIFS + (double)DSO_ICR_DURATION_US * MICRO_VALUE
			+ SIFS + data_duration + SIFS + ack_duration;
		current_nav_time = FixTimeOffset(current_nav_time, 13, 12);

		time_rand_value = 0;
		int _rand_icf (2 + rand() % (MAX_NUM_RAND_TIME-2));
		time_rand_value = (double)_rand_icf * MAX_DIFFERENCE_SAME_TIME/MAX_NUM_RAND_TIME;
		time_rand_value = FixTimeOffset(time_rand_value, 13, 12);
		current_nav_time = current_nav_time - time_rand_value;

		icf_notification = GenerateNotification(PACKET_TYPE_DSO_ICF, current_destination_id,
			(buffer.QueueSize() > 0) ? buffer.GetFirstPacket().packet_id : last_packet_generated_id,
			limited_num_packets_aggregated,
			SimTime(), current_tx_duration);
		icf_notification.tx_info.pp_punctured_bitmap = pp_punctured_bitmap;
		icf_notification.tx_info.dso_tx           = 1;
		icf_notification.tx_info.dso_subband_left  = dso_channels_for_tx[0];
		icf_notification.tx_info.dso_subband_right = dso_channels_for_tx[1];
		sr_state.flag_change_in_tx_power = FALSE;
		ScheduleTransmission(PACKET_TYPE_DSO_ICF);

	} else if (exchange_sequence.frame_types[0] == PACKET_TYPE_RTS) {

		// 4-way handshake: start with RTS
		node_state = STATE_TX_RTS;
		current_tx_duration = rts_duration;
		// The RTS NAV protects a DATA of this duration; the DATA sent after the CTS must
		// not exceed it (e.g. if the CTS confirms a narrower bandwidth)
		rts_planned_data_duration = data_duration;

		// Compute the NAV time
		current_nav_time = ComputeNavTime(node_state, rts_duration, cts_duration, data_duration, ack_duration, SIFS);
		current_nav_time = FixTimeOffset(current_nav_time,13,12); // Update the NAV time according to the time offsets

		/*
		 * IMPORTANT: to avoid synchronization problems in Slotted BO, we put a
		 * random time epsilon trigger before sending the channel occupancy notification.
		 * E.g. If two APs A and B finish their BO at the very same time, both A and B will
		 * find the channel free and will pick the corresponding channels accordingly. This
		 * way we are able to capture slotted BO collisions.
		 */
		time_rand_value = 0;
		int rand_number_rts (2 + rand() % (MAX_NUM_RAND_TIME-2));	// in [2, MAX_NUM_RAND_TIME]
		time_rand_value = (double) rand_number_rts * MAX_DIFFERENCE_SAME_TIME/MAX_NUM_RAND_TIME; // in [FEMTO_SECOND, MAX_DIFFERENCE_SAME_TIME]
		// Sergio on 28/09/2017
		// time_rand_value = RoundToDigits(time_rand_value, 15);
		time_rand_value = FixTimeOffset(time_rand_value,13,12);
		current_nav_time = current_nav_time - time_rand_value;

		// Generate the RTS notification
		Notification first_packet_buffer = buffer.GetFirstPacket();

		rts_notification = GenerateNotification(PACKET_TYPE_RTS, current_destination_id,
			first_packet_buffer.packet_id, limited_num_packets_aggregated,
			first_packet_buffer.timestamp_generated, current_tx_duration);

		// Reset the flag that indicates whether the tx power changed or not
		sr_state.flag_change_in_tx_power = FALSE;

		ScheduleTransmission(PACKET_TYPE_RTS);

	} else if (exchange_sequence.frame_types[0] == PACKET_TYPE_ICF) {

		// MAPC exchange (Co-TDMA or Co-BF/Co-SR): start with ICF
		// ICF duration is approximated by rts_duration (both are short control frames)
		node_state = STATE_TX_ICF;
		++node_stats.num_icf_tx;
		current_tx_duration = rts_duration;

		// NAV covers the full MAPC exchange; computed by ComputeNavTime STATE_TX_ICF case
		// Co-TDMA: ICF + SIFS + ICR + SIFS + own DATA + SIFS + ACK; the peer's slot is
		// covered by the MU-RTS/TXS NAV. Co-BF/Co-SR: ICF + SIFS + ICR + SIFS + the whole
		// TF round (TF + SIFS + DATA + sequential ACK phase), with the coordinator's own
		// DATA duration; the TF re-arms it with the agreed one.
		if (wlan.mapc_method_ids[mapc_active_group_idx] == CO_TDMA) {
			current_nav_time = ComputeNavTime(STATE_TX_ICF, rts_duration, cts_duration, data_duration, ack_duration, SIFS);
		} else {
			current_nav_time = rts_duration + SIFS + cts_duration + SIFS
				+ ComputeNavTime(STATE_TX_TF, rts_duration, cts_duration, data_duration, ack_duration, SIFS);
		}
		current_nav_time = FixTimeOffset(current_nav_time,13,12);

		time_rand_value = 0;
		int rand_number_icf (2 + rand() % (MAX_NUM_RAND_TIME-2));
		time_rand_value = (double) rand_number_icf * MAX_DIFFERENCE_SAME_TIME/MAX_NUM_RAND_TIME;
		time_rand_value = FixTimeOffset(time_rand_value,13,12);
		current_nav_time = current_nav_time - time_rand_value;

		// Generate the ICF notification
		// ICF is a control frame; data buffer is managed at DATA preparation phase
		icf_notification = GenerateNotification(PACKET_TYPE_ICF, current_destination_id,
			last_packet_generated_id, limited_num_packets_aggregated,
			SimTime(), current_tx_duration);

		// Broadcast ICF to the MAPC group (all nodes update NAV)
		icf_notification.destination_id = NODE_ID_MAPC_BROADCAST;
		icf_notification.mapc_group_id  = wlan.mapc_group_ids[mapc_active_group_idx];
		// Tag which coordinated AP should respond with ICR (round-robin)
		icf_notification.mapc_target_ap_id = mapc_selected_peer_id;

		// Reset the flag that indicates whether the tx power changed or not
		sr_state.flag_change_in_tx_power = FALSE;

		ScheduleTransmission(PACKET_TYPE_ICF);

	} else {

		// 2-way handshake: start with DATA directly
		node_state = STATE_TX_DATA;
		current_tx_duration = data_duration;

		// Compute the NAV time
		current_nav_time = ComputeNavTime(node_state, rts_duration, cts_duration, data_duration, ack_duration, SIFS);
		current_nav_time = FixTimeOffset(current_nav_time,13,12);

		time_rand_value = 0;
		// Co-SR simultaneous DATA: suppress random jitter so both APs fire at the exact
		// same simulation time. The random offset exists only to break backoff ties, which
		// is not relevant here since neither AP is contending — both start immediately.
		// The same holds for any MAPC DATA sent SIFS after an ICR, TF or MU-RTS/TXS.
		if (!(wlan.mapc_enabled && sr_state.mapc_cosr_active) && !mapc_sifs_start) {
			int rand_number_data (2 + rand() % (MAX_NUM_RAND_TIME-2));
			time_rand_value = (double) rand_number_data * MAX_DIFFERENCE_SAME_TIME/MAX_NUM_RAND_TIME;
			time_rand_value = FixTimeOffset(time_rand_value,13,12);
		}
		current_nav_time = current_nav_time - time_rand_value;

		// Generate the DATA notification
		Notification first_packet_buffer_data = buffer.GetFirstPacket();

		data_notification = GenerateNotification(PACKET_TYPE_DATA, current_destination_id,
			first_packet_buffer_data.packet_id, limited_num_packets_aggregated,
			first_packet_buffer_data.timestamp_generated, current_tx_duration);

		// Reset the flag that indicates whether the tx power changed or not
		sr_state.flag_change_in_tx_power = FALSE;

		ScheduleTransmission(PACKET_TYPE_DATA);
	}
}

/**
 * Called when backoff finishes (triggered-based operation)
 */
void Node :: EndBackoff(trigger_t &){

	LOGS(node_params.save_node_logs,node_logger.file, "\n----------------------------------------------------------\n");
	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s EndBackoff()\n",
			SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1);

	// Spatial Reuse: apply SR TX power/PD parameters if an SR TXOP was identified
	ApplySRParametersAtBackoffEnd();

	// Select MAPC or standard frame exchange sequence
	if (wlan.mapc_enabled) {
		// Round-robin over groups: select which group to coordinate this TXOP
		mapc_active_group_idx = mapc_coordinator_group_rr % wlan.num_mapc_groups;
		++mapc_coordinator_group_rr;
		if (wlan.mapc_method_ids[mapc_active_group_idx] == CO_TDMA) {
			exchange_sequence = IEEE_802_11_COTDMA;
		} else if (wlan.mapc_method_ids[mapc_active_group_idx] == CO_BF
				|| wlan.mapc_method_ids[mapc_active_group_idx] == CO_SR) {
			exchange_sequence = IEEE_802_11_COBF_COSR;
		} else {
			printf("ERROR: MAPC method not found.\n");
		}
		// Declare this node as coordinator for the upcoming TXOP
		coordinator_ap_id = NODE_ID_NONE;
		num_coordinated_aps = wlan.mapc_num_peers[mapc_active_group_idx];
		for (int i = 0; i < num_coordinated_aps; ++i)
			coordinated_ap_ids[i] = wlan.mapc_peer_ap_ids[mapc_active_group_idx][i];
		// Round-robin: select which coordinated AP to invite this TXOP
		mapc_selected_peer_id = coordinated_ap_ids[mapc_current_peer_idx % num_coordinated_aps];
		mapc_peer_icr_timed_out = FALSE; // reset -- set by CtsTimeout() only if THIS peer's ICR is lost
		mapc_peer_rank_gap_exceeded = FALSE; // reset -- set by ProceedAfterIcr() if applicable
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s MAPC: selected peer N%d (round-robin idx %d)\n",
			SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2,
			mapc_selected_peer_id, mapc_current_peer_idx % num_coordinated_aps);
	} else {
		exchange_sequence = node_params.rts_cts_enabled ? IEEE_802_11_RTS_CTS : IEEE_802_11_NO_RTS_CTS;
	}
	mapc_seq_pos = 0;
	mapc_icr_received_count = 0;

	// Sergio on 26th June 2018:
	// - Compute average BO waiting time
	node_stats.sum_waiting_time = node_stats.sum_waiting_time + SimTime() - node_stats.timestamp_new_trial_started;
	++node_stats.num_average_waiting_time_measurements;

	// Update the performance_report
	performance_report.sum_waiting_time += SimTime() - node_stats.timestamp_new_trial_started;
	++performance_report.num_waiting_time_measurements;
	if (SimTime() - node_stats.timestamp_new_trial_started > performance_report.max_waiting_time) {
		performance_report.max_waiting_time = SimTime() - node_stats.timestamp_new_trial_started;
	}
	if (SimTime() - node_stats.timestamp_new_trial_started < performance_report.min_waiting_time) {
		performance_report.min_waiting_time = SimTime() - node_stats.timestamp_new_trial_started;
	}

	// Measurements in the last part of the simulation
	if (SimTime() > (node_params.simulation_time_komondor - node_stats.last_measurements_window)) {
		node_stats.last_sum_waiting_time = node_stats.last_sum_waiting_time + SimTime() - node_stats.timestamp_new_trial_started;
		++node_stats.last_num_average_waiting_time_measurements;
	}

	// Cancel NAV TIMEOUT trigger
	trigger_NAV_timeout.Cancel();

	// Cancel RECOVER CTS trigger for safety
	trigger_recover_cts_timeout.Cancel();

	// Check if MCS has been already defined for every potential receiver
	for(int n = 0; n < wlan.num_stas; ++n) {
		current_destination_id = wlan.list_sta_id[n];
		// Receive the possible MCS to be used for each number of channels
		if (change_modulation_flag[n]) {
			LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s Requesting MCS to N%d\n",
				SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2, current_destination_id);
			RequestMCS();
		}
	}

	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s Allowed LEFT/RIGHT: %d - %d\n",
		SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2, node_params.min_channel_allowed, node_params.max_channel_allowed);

	// Pick one receiver from the pool of potential receivers
	SelectDestination();

	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s Trying to start TX to STA N%d\n",
		SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2, current_destination_id);

	// Identify free channels
	++node_stats.num_tx_init_tried;

	// Compute effective TX channel range: cap AP's range to the destination STA's declared bandwidth.
	// Exceptions that always use the full AP range:
	//   (a) Broadcast frames (destination_id < 0).
	//   (b) MAPC coordinator: the first frame after EndBackoff is an ICF, which is a broadcast
	//       control frame sent at full BSS bandwidth. The coordinator's own DATA-phase channel
	//       selection is re-done in ProceedAfterIcr / MyTxFinished with the STA cap applied there.
	int eff_min_channel = node_params.min_channel_allowed;
	int eff_max_channel = node_params.max_channel_allowed;
	{
		int is_mapc_coordinator = (wlan.mapc_enabled && coordinator_ap_id == NODE_ID_NONE);
		// DSO: skip STA bandwidth cap — DSO uses the full AP range for CCA + ICF;
		// the secondary subband is chosen per-STA in the DSO scan block below.
		int is_dso = (dso_enabled && !wlan.mapc_enabled);
		if (!is_mapc_coordinator && !is_dso && current_destination_id >= 0) {
			int sta_min_ch, sta_max_ch;
			wlan.GetStaChannelBounds(current_destination_id, &sta_min_ch, &sta_max_ch);
			if (sta_min_ch >= 0 && sta_min_ch > eff_min_channel) eff_min_channel = sta_min_ch;
			if (sta_max_ch >= 0 && sta_max_ch < eff_max_channel) eff_max_channel = sta_max_ch;
		}
	}
	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s Effective TX range for N%d: [%d, %d]\n",
		SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL3,
		current_destination_id, eff_min_channel, eff_max_channel);

	// CCA + channel selection via pluggable channel access policy (default: CSMA/CA).
	// SR uses a relaxed PD threshold when an OBSS TXOP opportunity was identified.
	double effective_pd = (sr_state.spatial_reuse_enabled && sr_state.txop_sr_identified)
		? sr_state.current_obss_pd_threshold : current_pd;
	pp_punctured_bitmap = 0;	// Reset; PP_CheckAndSelectChannels will set if puncturing occurs
	channel_access_policy.checkAndSelectChannels(
		node_params.current_primary_channel, node_params.pifs_activated,
		channels_free, eff_min_channel, eff_max_channel,
		&channel_power, effective_pd, timestamp_channel_becomes_free, SimTime(), PIFS,
		node_params.current_dcb_policy, NUM_CHANNELS_KOMONDOR, channel_aggregation_cca_model,
		channels_for_tx, &pp_punctured_bitmap);

	LOGS(node_params.save_node_logs,node_logger.file,
		"%.15f;N%d;S%d;%s;%s Power sensed per channel [dBm]: ",
		SimTime(), node_params.node_id, node_state, LOG_E18, LOG_LVL3);

	PrintOrWriteChannelPower(WRITE_LOG, node_params.save_node_logs, node_params.print_node_logs, node_logger,
		&channel_power);

	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s Channels founds free (mind PIFS if activated): ",
		SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL3);

	PrintOrWriteChannelsFree(WRITE_LOG, node_params.save_node_logs, node_params.print_node_logs, node_logger,
		channels_free);

	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s Channels for transmitting: ",
		SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2);

	PrintOrWriteChannelForTx(WRITE_LOG, node_params.save_node_logs, node_params.print_node_logs, node_logger,
		channels_for_tx);

	// DSO. Multi-user DSO is tried first (DsoMuSchedule); otherwise, single-user DSO: the
	// STAs are served in round robin, one per TXOP. Every STA
	// operates on its primary subband (the one containing the BSS primary). A DSO STA is
	// served on its DSO subband (DSO exchange: ICF, ICR, DATA, ACK) when the subband is idle and
	// wider than what its primary subband offers now (e.g., part of it is busy); the DSO PPDUs
	// span from P20 to the subband, the busy channels in between punctured
	// and P20 occupied. Otherwise, it is served on its primary subband. A STA that
	// is still switching back from its last DSO exchange is skipped.
	dso_tx_flag = 0;
	dso_mu_active = 0;
	dso_mu_num_users = 0;
	// Multi-user DSO first: several STAs together, at least one on its DSO subband (DsoMuSchedule)
	int dso_mu_scheduled = 0;
	if (dso_enabled && node_params.node_type == NODE_TYPE_AP && !wlan.mapc_enabled
			&& channels_for_tx[0] != TX_NOT_POSSIBLE) {
		dso_mu_scheduled = DsoMuSchedule();
	}
	if (!dso_mu_scheduled && dso_enabled && node_params.node_type == NODE_TYPE_AP && !wlan.mapc_enabled
			&& channels_for_tx[0] != TX_NOT_POSSIBLE) {
		int _free[NUM_CHANNELS_KOMONDOR];
		for (int _c = 0; _c < NUM_CHANNELS_KOMONDOR; ++_c) _free[_c] = channels_free[_c];
		int _prim = node_params.current_primary_channel;
		int _n_stas = wlan.num_stas;
		int _served = 0;
		int _no_traffic = 0;
		for (int _i = 0; _i < _n_stas; ++_i) {
			int _idx = (dso_rr_idx + _i) % _n_stas;
			int _cand = wlan.list_sta_id[_idx];
			if (node_params.traffic_model != TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION
					&& buffer.QueueSize() == 0) {
				_no_traffic = 1;
				break;
			}
			std::map<int,double>::iterator _av = dso_sta_available_at.find(_cand);
			if (_av != dso_sta_available_at.end() && _av->second > SimTime()) {
				LOGS(node_params.save_node_logs, node_logger.file,
					"%.15f;N%d;S%d;%s;%s DSO: N%d still switching back from its DSO subband (until %.9f)\n",
					SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2, _cand, _av->second);
				continue;
			}
			int _s_min, _s_max;
			wlan.GetStaChannelBounds(_cand, &_s_min, &_s_max);
			if (_s_min < 0) _s_min = node_params.min_channel_allowed;
			if (_s_max < 0) _s_max = node_params.max_channel_allowed;
			if (_s_min > _prim || _prim > _s_max) {
				LOGS(node_params.save_node_logs, node_logger.file,
					"%.15f;N%d;S%d;%s;%s DSO: N%d does not operate on the BSS primary [%d,%d]: not served\n",
					SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2, _cand, _s_min, _s_max);
				continue;
			}
			// Transmission on the primary subband, capped to the STA bandwidth
			int _e_min = (_s_min > eff_min_channel) ? _s_min : eff_min_channel;
			int _e_max = (_s_max < eff_max_channel) ? _s_max : eff_max_channel;
			pp_punctured_bitmap = 0;
			channel_access_policy.checkAndSelectChannels(
				_prim, node_params.pifs_activated,
				channels_free, _e_min, _e_max,
				&channel_power, effective_pd, timestamp_channel_becomes_free, SimTime(), PIFS,
				node_params.current_dcb_policy, NUM_CHANNELS_KOMONDOR, channel_aggregation_cca_model,
				channels_for_tx, &pp_punctured_bitmap);
			int _w_normal = 0;
			if (channels_for_tx[0] != TX_NOT_POSSIBLE)
				for (int _c = 0; _c < NUM_CHANNELS_KOMONDOR; ++_c)
					if (channels_for_tx[_c] == TRUE) ++_w_normal;
			// DSO on the DSO subband if idle and wider than the primary-subband allocation
			int _dso_ok = 0;
			int _sl, _sr, _pl, _pr;
			if (wlan.IsStaDsoEnabled(_cand)
					&& GetDsoSubband(_s_min, _s_max, &_sl, &_sr, &_pl, &_pr)
					&& (_sr - _sl + 1) > _w_normal) {
				int _sub_idle = 1;
				for (int _c = _sl; _c <= _sr; ++_c) if (!_free[_c]) _sub_idle = 0;
				int _punct = 0, _n_punct = 0;
				for (int _c = _pl; _c <= _pr; ++_c) {
					if (_c == _prim || (_c >= _sl && _c <= _sr)) continue;
					if (!_free[_c]) { _punct |= (1 << _c); ++_n_punct; }
				}
				if (_sub_idle && _free[_prim] && _n_punct <= PP_MAX_PUNCTURED) {
					for (int _c = 0; _c < NUM_CHANNELS_KOMONDOR; ++_c) {
						channels_for_tx[_c] = (_c >= _pl && _c <= _pr && !(_punct & (1 << _c))) ? TRUE : FALSE;
						dso_span_channels[_c] = channels_for_tx[_c];
					}
					pp_punctured_bitmap = _punct;
					dso_span_pp_bitmap  = _punct;
					dso_channels_for_tx[0] = _sl;
					dso_channels_for_tx[1] = _sr;
					dso_tx_flag = 1;
					exchange_sequence = IEEE_802_11_DSO;
					_dso_ok = 1;
					LOGS(node_params.save_node_logs, node_logger.file,
						"%.15f;N%d;S%d;%s;%s DSO: N%d served on its DSO subband [%d,%d] (primary subband offers %d channel(s)); PPDU on [%d,%d], punctured bitmap 0x%x\n",
						SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2,
						_cand, _sl, _sr, _w_normal, _pl, _pr, _punct);
				}
			}
			if (!_dso_ok && channels_for_tx[0] == TX_NOT_POSSIBLE) continue;
			if (!_dso_ok) {
				LOGS(node_params.save_node_logs, node_logger.file,
					"%.15f;N%d;S%d;%s;%s DSO: N%d served on its primary subband within [%d,%d]\n",
					SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2, _cand, _e_min, _e_max);
			}
			current_destination_id = _cand;
			dso_rr_idx = (_idx + 1) % _n_stas;
			_served = 1;
			break;
		}
		if (!_served && !_no_traffic) {
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s DSO: no STA can be served now\n",
				SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2);
			channels_for_tx[0] = TX_NOT_POSSIBLE;
		}
	}

	// Act according to possible (not possible) transmission
	if(channels_for_tx[0] != TX_NOT_POSSIBLE) {
		//&& current_modulation != MODULATION_FORBIDDEN){	// Transmission IS POSSIBLE
		PrepareNewTransmission();
	} else {	// Transmission IS NOT POSSIBLE, compute a new backoff.
		AbortInitialTransmission();
	}
	// LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s EndBackoff() END\n", SimTime(), node_params.node_id, node_state, LOG_F01, LOG_LVL1);
};

/**
 * Called when own transmission is finished (triggered-based operation)
 */
void Node :: MyTxFinished(trigger_t &){

//	LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s MyTxFinished()\n",
//			SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL1);

	switch(node_state){

		case STATE_TX_RTS:{

			if (MapcTimeSharingTxop()) {
				// MAPC Co-TDMA: MU-RTS/TXS finished — advance round-robin and restart coordinator
				Notification notification = GenerateNotification(PACKET_TYPE_MU_RTS_TXS, current_destination_id,
					mu_rts_notification.packet_id, mu_rts_notification.tx_info.num_packets_aggregated,
					mu_rts_notification.timestamp_generated, TX_DURATION_NONE);
				// Propagate per-AP allocation so HandleFinishTX_StateRxMuRts can cap AP_B's DATA
				notification.tx_info.mapc_allocated_data_duration =
					mu_rts_notification.tx_info.mapc_allocated_data_duration;
				outportSelfFinishTX(notification);
				++node_stats.num_mu_rts_tx;
				// The coordinated AP answers with a CTS (PACKET_TYPE_CTS_MAPC) after SIFS.
				// Same timeout as the ICR after the ICF: the CTS must start by then.
				node_state = STATE_WAIT_CTS_MAPC;
				time_to_trigger = SimTime() + SIFS + notification.tx_info.cts_duration;
				trigger_CTS_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
				LOGS(node_params.save_node_logs, node_logger.file,
					"%.15f;N%d;S%d;%s;%s MU-RTS/TXS #%d tx finished. Waiting for the CTS from N%d until %.12f\n",
					SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2,
					notification.packet_id, current_destination_id, trigger_CTS_timeout.GetTime());
			} else {
				// Normal RTS: wait for CTS
				// Set CTS timeout and change state to STATE_WAIT_CTS
				Notification notification = GenerateNotification(PACKET_TYPE_RTS, current_destination_id,
					rts_notification.packet_id, limited_num_packets_aggregated,
					rts_notification.timestamp_generated, TX_DURATION_NONE);

				outportSelfFinishTX(notification);

				// Time out = T_c = T_RTS + SIFS + T_CTS minus T_RTS (already txed)
				time_to_trigger = SimTime() + SIFS + notification.tx_info.cts_duration;
				trigger_CTS_timeout.Set(FixTimeOffset(time_to_trigger,13,12));
				node_state = STATE_WAIT_CTS;

				LOGS(node_params.save_node_logs,node_logger.file,
					"%.15f;N%d;S%d;%s;%s RTS #%d tx finished. Waiting for CTS until %.12f\n",
					SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2,
					notification.packet_id, trigger_CTS_timeout.GetTime());
			}

			break;
		}

		case STATE_TX_CTS:{		// Wait for Data

			Notification notification = GenerateNotification(PACKET_TYPE_CTS, current_destination_id,
				cts_notification.packet_id, cts_notification.tx_info.num_packets_aggregated,
				cts_notification.timestamp_generated, TX_DURATION_NONE);

			outportSelfFinishTX(notification);

			// Set CTS timeout and change state to STATE_WAIT_DATA
			time_to_trigger = SimTime() + SIFS + TIME_OUT_EXTRA_TIME;
			trigger_DATA_timeout.Set(FixTimeOffset(time_to_trigger,13,12));
			node_state = STATE_WAIT_DATA;

			LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s CTS %d tx finished. Waiting for DATA...\n",
				SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2, notification.packet_id);

			break;
		}

		case STATE_TX_DATA:{ 	// Change state to STATE_WAIT_ACK (or ACK TF phase for Co-BF/Co-SR)

			Notification notification = GenerateNotification(PACKET_TYPE_DATA, current_destination_id,
				data_notification.packet_id, data_notification.tx_info.num_packets_aggregated,
				data_notification.timestamp_generated, TX_DURATION_NONE);

			// Carry the ack_required flag from the start notification so the finish
			// notification seen by HandleFinishTX_StateRxData matches exactly.
			notification.tx_info.ack_required = data_notification.tx_info.ack_required;

			// Co-BF/Co-SR: tag DATA finish notification with MAPC group so STAs know
			// to wait for the ACK TF instead of auto-ACKing after SIFS.
			// (A Co-SR time-sharing fallback TXOP uses the plain Co-TDMA DATA/ACK instead.)
			int cobf_cosr = wlan.mapc_enabled && !mapc_time_sharing_round
				&& (wlan.mapc_method_ids[mapc_active_group_idx] == CO_BF
					|| wlan.mapc_method_ids[mapc_active_group_idx] == CO_SR);
			if (cobf_cosr) {
				notification.mapc_group_id = wlan.mapc_group_ids[mapc_active_group_idx];
				// Tell the receiving STA which ACK-TF timing to expect (see field comment
				// in notification.h) -- fast coordinator path vs. delayed sequential path.
				notification.tx_info.mapc_is_coordinator_tx = (coordinator_ap_id == NODE_ID_NONE) ? 1 : 0;
			}

			outportSelfFinishTX(notification);

			if (cobf_cosr && coordinator_ap_id == NODE_ID_NONE) {
				// COORDINATOR: send ACK TF after SIFS to trigger simultaneous ACKs from both STAs
				current_tx_duration = rts_duration;  // ACK TF is a short control frame
				ack_tf_notification = GenerateNotification(PACKET_TYPE_ACK_TF, NODE_ID_MAPC_BROADCAST,
					data_notification.packet_id, 0, SimTime(), current_tx_duration);
				ack_tf_notification.mapc_group_id = wlan.mapc_group_ids[mapc_active_group_idx];
				node_state = STATE_TX_ACK_TF;
				time_to_trigger = SimTime() + SIFS;
				trigger_SIFS.Set(FixTimeOffset(time_to_trigger, 13, 12));
				LOGS(node_params.save_node_logs, node_logger.file,
					"%.15f;N%d;S%d;%s;%s DATA %d tx done (Co-BF/SR coordinator). Sending ACK TF after SIFS.\n",
					SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2, notification.packet_id);
			} else if (cobf_cosr && coordinator_ap_id != NODE_ID_NONE) {
				// The ACK phase is SEQUENTIAL, not simultaneous (Coordinating AP first, then Coordinated AP)
				current_tx_duration = rts_duration;  // ACK TF is a short control frame
				ack_tf_notification = GenerateNotification(PACKET_TYPE_ACK_TF, NODE_ID_MAPC_BROADCAST,
					data_notification.packet_id, 0, SimTime(), current_tx_duration);
				ack_tf_notification.mapc_group_id = wlan.mapc_group_ids[mapc_active_group_idx];
				node_state = STATE_TX_ACK_TF;
				time_to_trigger = SimTime() + SIFS + rts_duration + SIFS + ack_duration + SIFS;
				trigger_SIFS.Set(FixTimeOffset(time_to_trigger, 13, 12));
				LOGS(node_params.save_node_logs, node_logger.file,
					"%.15f;N%d;S%d;%s;%s DATA %d tx done (Co-BF/SR coordinated). Sending own ACK TF after coordinator's ACK sequence.\n",
					SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2, notification.packet_id);
			} else if (data_notification.tx_info.ack_required == 0) {
				// ACK suppressed (assume DATA delivered, return to contention)
				last_transmission_successful = 1;
				++node_stats.data_packets_acked;
				++node_stats.data_packets_acked_per_sta[current_destination_id - node_params.node_id - 1];
				++performance_report.data_packets_acked;
				for (int _i = 0; _i < limited_num_packets_aggregated; ++_i) {
					++node_stats.data_frames_acked;
					++node_stats.data_frames_acked_per_sta[current_destination_id - node_params.node_id - 1];
					++performance_report.data_frames_acked;
					++node_stats.num_delay_measurements;
					double _pkt_ts = buffer.GetPacketAt(_i).timestamp_generated;
					node_stats.sum_delays = node_stats.sum_delays + (SimTime() - _pkt_ts);
					delay_rec.Add(_pkt_ts, SimTime() - _pkt_ts, node_params.simulation_code, node_params.node_code);
					if (_pkt_ts > (node_params.simulation_time_komondor - node_stats.last_measurements_window)) {
						++node_stats.last_data_frames_acked;
						++node_stats.last_num_delay_measurements;
						node_stats.last_sum_delays = node_stats.last_sum_delays + (SimTime() - _pkt_ts);
					}
					performance_report.sum_delays = performance_report.sum_delays + (SimTime() - _pkt_ts);
					++performance_report.num_delay_measurements;
					if ((SimTime() - _pkt_ts) > performance_report.max_delay)
						performance_report.max_delay = SimTime() - _pkt_ts;
					if ((SimTime() - _pkt_ts) < performance_report.min_delay)
						performance_report.min_delay = SimTime() - _pkt_ts;
					LOGS(node_params.save_node_logs, node_logger.file,
						"%.15f;N%d;S%d;%s;%s Packet delay: %f us (id: %d, generated at %f).\n",
						SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL4,
						(SimTime() - _pkt_ts) * pow(10,6),
						buffer.m_queue[_i].packet_id, _pkt_ts);
				}
				AckPacketsInFlight();
				HandleContentionWindow(
					node_params.cw_adaptation, RESET_CW, &ca_state.deterministic_bo_active,
					&ca_state.current_cw_min, &ca_state.current_cw_max, &ca_state.cw_stage_current,
					node_params.cw_min_default, node_params.cw_max_default, node_params.cw_stage_max,
					distance_to_token, node_params.backoff_type, current_traffic_type, node_params.edca_param_set);
				LOGS(node_params.save_node_logs, node_logger.file,
					"%.15f;N%d;S%d;%s;%s DATA %d tx done. ACK suppressed, assuming delivery success.\n",
					SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2, notification.packet_id);
				RestartNode(FALSE);
			} else {
				// Normal / Co-TDMA: wait for ACK directly
				time_to_trigger = SimTime() + SIFS + TIME_OUT_EXTRA_TIME;
				trigger_ACK_timeout.Set(FixTimeOffset(time_to_trigger,13,12));
				node_state = STATE_WAIT_ACK;
				LOGS(node_params.save_node_logs,node_logger.file,
					"%.15f;N%d;S%d;%s;%s DATA %d tx finished. Waiting for ACK...\n",
					SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2, notification.packet_id);
			}

			break;
		}

		case STATE_TX_ACK_TF:{		// ACK TF sent (wait for STA's ACK)

			Notification notification = GenerateNotification(PACKET_TYPE_ACK_TF, NODE_ID_MAPC_BROADCAST,
				ack_tf_notification.packet_id, 0,
				ack_tf_notification.timestamp_generated, TX_DURATION_NONE);
			notification.mapc_group_id = wlan.mapc_group_ids[mapc_active_group_idx];
			outportSelfFinishTX(notification);

			// Now wait for ACK from own STA
			time_to_trigger = SimTime() + SIFS + TIME_OUT_EXTRA_TIME;
			trigger_ACK_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
			node_state = STATE_WAIT_ACK;

			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s ACK TF #%d tx finished. Waiting for ACK from N%d.\n",
				SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2,
				notification.packet_id, current_destination_id);

			break;
		}

		case STATE_TX_ACK:{		// Restart node

			Notification notification = GenerateNotification(PACKET_TYPE_ACK, current_destination_id,
				ack_notification.packet_id, ack_notification.tx_info.num_packets_aggregated,
				ack_notification.timestamp_generated, TX_DURATION_NONE);

			outportSelfFinishTX(notification);

			LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s ACK %d tx finished. Restarting node...\n",
				SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2, notification.packet_id);

			RestartNode(FALSE);

			break;
		}

		case STATE_TX_ICF:{		// Wait for ICR (MAPC response to ICF, analogous to CTS after RTS)

			// Use NODE_ID_MAPC_BROADCAST so HandleFinishTX_StateRxIcf guard passes at coordinated APs
			Notification notification = GenerateNotification(PACKET_TYPE_ICF, NODE_ID_MAPC_BROADCAST,
				icf_notification.packet_id, limited_num_packets_aggregated,
				icf_notification.timestamp_generated, TX_DURATION_NONE);
			notification.mapc_group_id = wlan.mapc_group_ids[mapc_active_group_idx];
			notification.mapc_target_ap_id = icf_notification.mapc_target_ap_id;

			outportSelfFinishTX(notification);

			// ICR timeout reuses trigger_CTS_timeout (same semantic role: waiting for control response)
			time_to_trigger = SimTime() + SIFS + notification.tx_info.cts_duration;
			trigger_CTS_timeout.Set(FixTimeOffset(time_to_trigger,13,12));

			node_state = STATE_WAIT_ICR;

			LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s ICF #%d tx finished. Waiting for ICR until %.12f\n",
				SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2,
				notification.packet_id, trigger_CTS_timeout.GetTime());

			break;
		}

		case STATE_TX_CTS_MAPC:{	// CTS answering the MU-RTS/TXS sent: DATA follows after SIFS
			outportSelfFinishTX(cts_mapc_notification);
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s CTS to N%d tx finished. Starting the shared slot's DATA\n",
				SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2, current_destination_id);
			StartTxsSlotData();
			break;
		}

		case STATE_TX_NPCA_ICR:{	// NPCA/DSO ICR sent: the AP's DATA follows after SIFS
			outportSelfFinishTX(icr_notification);
			node_state = STATE_WAIT_DATA;
			time_to_trigger = SimTime() + SIFS + TIME_OUT_EXTRA_TIME;
			trigger_DATA_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s ICR sent; waiting for DATA from N%d\n",
				SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2, current_destination_id);
			break;
		}

		case STATE_TX_ICR:{		// ICR sent (wait for MU-RTS/TXS or TF)
			outportSelfFinishTX(icr_notification);
			int icr_rejected = FALSE;
			if (wlan.mapc_method_ids[mapc_active_group_idx] == CO_TDMA) {
				if (icr_notification.mapc_has_data) {
					// Has data: wait for MU-RTS/TXS after coordinator's DATA/ACK exchange
					node_state = STATE_WAIT_MU_RTS;
					time_to_trigger = SimTime() + SIFS + data_duration + SIFS + ack_duration
									+ SIFS + TIME_OUT_EXTRA_TIME;
					trigger_NAV_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
				} else {
					// ICR rejection (no data): coordinator will continue TXOP solo.
					// Channel will be busy during coordinator's DATA slot, so our backoff freezes naturally.
					icr_rejected = TRUE;
					LOGS(node_params.save_node_logs, node_logger.file,
						"%.15f;N%d;S%d;%s;%s ICR sent as rejection (no data). Coordinator continues solo; returning to SENSING.\n",
						SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2);
					coordinator_ap_id = NODE_ID_NONE;
					RestartNode(TRUE);
				}
			} else {
				// Co-BF / Co-SR
				if (icr_notification.mapc_has_data) {
					// Has data: wait for TF from coordinator
					node_state = STATE_WAIT_TF;
					time_to_trigger = SimTime() + SIFS + TIME_OUT_EXTRA_TIME;
					trigger_DATA_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
				} else {
					// ICR rejection (no data): coordinator will transmit solo; return to SENSING.
					icr_rejected = TRUE;
					LOGS(node_params.save_node_logs, node_logger.file,
						"%.15f;N%d;S%d;%s;%s ICR sent as rejection (no data). Coordinator continues solo; returning to SENSING.\n",
						SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2);
					coordinator_ap_id = NODE_ID_NONE;
					RestartNode(TRUE);
				}
			}
			if (!icr_rejected) {
				LOGS(node_params.save_node_logs, node_logger.file,
					"%.15f;N%d;S%d;%s;%s ICR tx finished; waiting for %s\n",
					SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2,
					(wlan.mapc_method_ids[mapc_active_group_idx] == CO_TDMA) ? "MU-RTS/TXS" : "TF");
			}
			break;
		}

		case STATE_TX_TF:{		// TF sent -> coordinator starts DATA simultaneously (Co-BF/Co-SR)

			// Use NODE_ID_MAPC_BROADCAST to match the TF start notification (broadcast frame)
			Notification notification = GenerateNotification(PACKET_TYPE_TF, NODE_ID_MAPC_BROADCAST,
				tf_notification.packet_id, tf_notification.tx_info.num_packets_aggregated,
				tf_notification.timestamp_generated, TX_DURATION_NONE);
			notification.mapc_group_id                          = wlan.mapc_group_ids[mapc_active_group_idx];
			notification.tx_info.mapc_sr_peer_tx_power          = tf_notification.tx_info.mapc_sr_peer_tx_power;
			notification.tx_info.mapc_allocated_data_duration   = tf_notification.tx_info.mapc_allocated_data_duration;

			outportSelfFinishTX(notification);

			LOGS(node_params.save_node_logs,node_logger.file,
				"%.15f;N%d;S%d;%s;%s TF #%d tx finished. Coordinator starts DATA simultaneously.\n",
				SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2, notification.packet_id);

			// Coordinator transmits DATA SIFS after the TF (simultaneous with the coordinated AP)
			mapc_sifs_start = TRUE;
			exchange_sequence = IEEE_802_11_NO_RTS_CTS;
			SelectDestination();
			// Apply STA BW cap for the coordinator's DATA phase (ICF used full BW; DATA is unicast).
			{
				int eff_min = node_params.min_channel_allowed;
				int eff_max = node_params.max_channel_allowed;
				if (current_destination_id >= 0) {
					int sta_min_ch, sta_max_ch;
					wlan.GetStaChannelBounds(current_destination_id, &sta_min_ch, &sta_max_ch);
					if (sta_min_ch >= 0 && sta_min_ch > eff_min) eff_min = sta_min_ch;
					if (sta_max_ch >= 0 && sta_max_ch < eff_max) eff_max = sta_max_ch;
				}
				GetChannelOccupancyByCCA(node_params.current_primary_channel, node_params.pifs_activated,
					channels_free, eff_min, eff_max,
					&channel_power, current_pd, timestamp_channel_becomes_free, SimTime(), PIFS);
				GetTxChannels(channels_for_tx, node_params.current_dcb_policy, channels_free,
					eff_min, eff_max, node_params.current_primary_channel,
					NUM_CHANNELS_KOMONDOR, &channel_power, channel_aggregation_cca_model, NULL);
			}
			// No packets were ACKed during the ICF/ICR/TF exchange; reset so
			// PrepareNewTransmission does not attempt to delete from the empty buffer
			limited_num_packets_aggregated = 0;
			PrepareNewTransmission();

			break;
		}

		case STATE_TX_NPCA_ICF:{
			Notification _npca_icf_fin = GenerateNotification(PACKET_TYPE_NPCA_ICF, current_destination_id,
				icf_notification.packet_id, limited_num_packets_aggregated, SimTime(), TX_DURATION_NONE);
			outportSelfFinishTX(_npca_icf_fin);
			time_to_trigger = SimTime() + SIFS
				+ (double)NPCA_SWITCH_TIME_US * MICRO_VALUE
				+ (double)NPCA_ICR_DURATION_US * MICRO_VALUE;
			trigger_npca_icr_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
			node_state = STATE_RX_NPCA_ICR;
			break;
		}

		case STATE_TX_DATA_NPCA:{
			Notification _npca_data_fin = GenerateNotification(PACKET_TYPE_DATA, current_destination_id,
				data_notification.packet_id, data_notification.tx_info.num_packets_aggregated,
				data_notification.timestamp_generated, TX_DURATION_NONE);
			_npca_data_fin.tx_info.ack_required = data_notification.tx_info.ack_required;
			outportSelfFinishTX(_npca_data_fin);
			time_to_trigger = SimTime() + SIFS + TIME_OUT_EXTRA_TIME;
			trigger_ACK_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
			node_state = STATE_WAIT_ACK_NPCA;
			break;
		}

		case STATE_TX_DSO_ICF:{
			if (dso_mu_active) {
				// Multi-user DSO: the ICRs come on the RUs of the users, all SIFS after the ICF
				// end; the AP keeps its primary (each ICR is checked on its own RU, DsoMuRxStart)
				Notification _mu_icf_fin = icf_notification;
				_mu_icf_fin.tx_duration = TX_DURATION_NONE;
				_mu_icf_fin.timestamp = SimTime();
				outportSelfFinishTX(_mu_icf_fin);
				for (int _k = 0; _k < dso_mu_num_users; ++_k) dso_mu_rx_state[_k] = DSO_MU_RX_NONE;
				// ICR timeout, as in single-user DSO: cancelled when a decodable ICR starts
				time_to_trigger = SimTime() + SIFS + TIME_OUT_EXTRA_TIME;
				trigger_CTS_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
				node_state = STATE_RX_DSO_ICR;
				LOGS(node_params.save_node_logs, node_logger.file,
					"%.15f;N%d;S%d;%s;%s DSO MU: ICF sent; waiting for the ICRs of %d user(s)\n",
					SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2, dso_mu_num_users);
				break;
			}
			Notification _dso_icf_fin = GenerateNotification(PACKET_TYPE_DSO_ICF, current_destination_id,
				icf_notification.packet_id, limited_num_packets_aggregated, SimTime(), TX_DURATION_NONE);
			_dso_icf_fin.tx_info.pp_punctured_bitmap = icf_notification.tx_info.pp_punctured_bitmap;
			_dso_icf_fin.tx_info.dso_tx           = 1;
			_dso_icf_fin.tx_info.dso_subband_left  = dso_channels_for_tx[0];
			_dso_icf_fin.tx_info.dso_subband_right = dso_channels_for_tx[1];
			outportSelfFinishTX(_dso_icf_fin);
			// The ICR (and later the ACK) comes on the DSO subband only: receive there until the
			// end of the exchange (RestartNode restores the BSS primary)
			dso_ap_stored_primary = node_params.current_primary_channel;
			SetPrimaryChannel(dso_channels_for_tx[0]);
			dso_ap_on_subband = 1;
			icr_rx_decodable = 0;
			// ICR timeout (as the CTS timeout): the ICR starts SIFS after the ICF end; cancelled
			// at the start of a decodable ICR (CtsTimeout handles the failure)
			time_to_trigger = SimTime() + SIFS + TIME_OUT_EXTRA_TIME;
			trigger_CTS_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
			node_state = STATE_RX_DSO_ICR;
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s DSO: ICF sent; waiting for the ICR of N%d on [%d,%d]\n",
				SimTime(), node_params.node_id, node_state, LOG_G00, LOG_LVL2, current_destination_id,
				dso_channels_for_tx[0], dso_channels_for_tx[1]);
			break;
		}

		case STATE_TX_DATA_DSO:{
			if (dso_mu_active) {
				// Multi-user DSO: the BAs come on the RUs of the users, all SIFS after the DATA
				Notification _mu_data_fin = data_notification;
				_mu_data_fin.tx_duration = TX_DURATION_NONE;
				_mu_data_fin.timestamp = SimTime();
				outportSelfFinishTX(_mu_data_fin);
				for (int _k = 0; _k < dso_mu_num_users; ++_k) dso_mu_rx_state[_k] = DSO_MU_RX_NONE;
				time_to_trigger = SimTime() + SIFS + TIME_OUT_EXTRA_TIME;
				trigger_ACK_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
				node_state = STATE_WAIT_ACK_DSO;
				break;
			}
			Notification _dso_data_fin = GenerateNotification(PACKET_TYPE_DATA, current_destination_id,
				data_notification.packet_id, data_notification.tx_info.num_packets_aggregated,
				data_notification.timestamp_generated, TX_DURATION_NONE);
			_dso_data_fin.tx_info.dso_tx = 1;
			_dso_data_fin.tx_info.ack_required = data_notification.tx_info.ack_required;
			outportSelfFinishTX(_dso_data_fin);
			time_to_trigger = SimTime() + SIFS + TIME_OUT_EXTRA_TIME;
			trigger_ACK_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
			node_state = STATE_WAIT_ACK_DSO;
			break;
		}

		default:
			break;
	}

    // Reset the flag that indicates whether the tx power changed or not
    sr_state.flag_change_in_tx_power = FALSE;

	// LOGS(node_params.save_node_logs,node_logger.file, "%.15f;N%d;S%d;%s;%s  MyTxFinished()\n", SimTime(), node_params.node_id, node_state, LOG_G01, LOG_LVL1);
};

/**
 * SetPrimaryChannel: change of the primary channel the node operates/receives on (NPCA and
 * DSO switches and switch backs). power_received_per_node only holds the transmissions that
 * cover the primary (interference for the SINR), so it is rebuilt for the new primary from
 * the transmissions still on the air (otherwise it keeps those of the old primary).
 */
void Node :: SetPrimaryChannel(int primary_channel) {
	node_params.current_primary_channel = primary_channel;
	power_received_per_node.clear();
	std::map<int,Notification>::iterator _it;
	for (_it = ongoing_tx_notification.begin(); _it != ongoing_tx_notification.end(); ++_it) {
		UpdatePowerSensedPerNode(primary_channel, power_received_per_node, _it->second,
			node_params.central_frequency, node_params.path_loss_model,
			received_power_array[_it->first], TX_INITIATED,
			node_params.x, node_params.y, node_params.z);
	}
}

/**
 * DsoSwitchBack (DSO STA): end of the switching back delay after the DSO exchange: back on the primary subband.
 */
void Node :: DsoSwitchBack(trigger_t &){
	if (!dso_sta_on_subband) return;
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s DSO: switched back to the primary subband (primary ch%d)\n",
		SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1, dso_sta_stored_primary);
	SetPrimaryChannel(dso_sta_stored_primary);
	dso_sta_on_subband = 0;
	current_left_channel  = node_params.min_channel_allowed;
	current_right_channel = node_params.max_channel_allowed;
}

/**
 * GetDsoSubband: DSO subband of a DSO STA operating on [sta_min, sta_max]:
 *  - 20 MHz-only STA: the secondary 20 MHz channel (PPDU of 40 MHz: P20 + S20)
 *  - 80 MHz STA in a BSS of 160 MHz or wider: the secondary 80 MHz channel
 *    (with 320 MHz, the AP could assign any 80 MHz outside P80; the S80 is used)
 *  - 160 MHz STA in a 320 MHz BSS: the secondary 160 MHz channel
 * The STA must operate on its primary subband (aligned, containing the BSS primary). The
 * DSO PPDUs span the aligned block of twice the STA bandwidth containing both.
 * Returns 1 and the subband/span bounds, or 0 if the STA has no DSO subband.
 */
int Node :: GetDsoSubband(int sta_min, int sta_max, int *sub_l, int *sub_r, int *span_l, int *span_r) {
	int prim = node_params.current_primary_channel;
	int w = sta_max - sta_min + 1;
	int ap_w = node_params.max_channel_allowed - node_params.min_channel_allowed + 1;
	if (sta_min > prim || sta_max < prim) return 0;
	if (w != 1 && w != 4 && w != 8) return 0;	// 40 MHz STAs cannot be DSO STAs
	if (sta_min % w != 0) return 0;
	if (w == 1 && ap_w < 2) return 0;
	if (w == 4 && ap_w < 8) return 0;
	if (w == 8 && ap_w < 16) return 0;
	*sub_l = sta_min ^ w;		// sibling block of the same size
	*sub_r = *sub_l + w - 1;
	if (*sub_l < node_params.min_channel_allowed || *sub_r > node_params.max_channel_allowed) return 0;
	*span_l = (sta_min < *sub_l) ? sta_min : *sub_l;
	*span_r = *span_l + 2 * w - 1;
	return 1;
}

/**
 * DsoStaStartExchange (DSO STA): end of a decodable DSO ICF of its AP. The STA switches to the
 * DSO subband (within the ICF padding), runs carrier sense (energy detection on
 * the 20 MHz channels of its RU; it is not in NAV, as it is in SENSING) and, if idle, sends the
 * ICR on the DSO subband SIFS after the ICF end. If busy, no ICR: the
 * exchange ends and the STA switches back.
 */
void Node :: DsoStaStartExchange(const Notification &notification) {
	// RU of the STA (its DSO subband; with multi-user DSO, possibly an RU of its primary subband)
	int _sl = notification.tx_info.dso_subband_left;
	int _sr = notification.tx_info.dso_subband_right;
	int _prim = node_params.current_primary_channel;
	int _on_dso = (_sl < node_params.min_channel_allowed || _sr > node_params.max_channel_allowed);
	if (_on_dso) {
		if (!dso_sta_on_subband) dso_sta_stored_primary = _prim;
		trigger_dso_switch_back.Cancel();
		dso_sta_on_subband = 1;
		SetPrimaryChannel(_sl);
	} else if (_prim < _sl || _prim > _sr) {
		// RU of the primary subband without P20: no switch, it receives on the RU
		if (!dso_sta_ru_moved) dso_sta_stored_primary = _prim;
		dso_sta_ru_moved = 1;
		SetPrimaryChannel(_sl);
	}
	int _cs_idle = 1;
	double _ed = ConvertPower(DBM_TO_PW, DSO_UL_MU_CS_ED_DBM);
	for (int _c = _sl; _c <= _sr; ++_c) if (channel_power[_c] > _ed) _cs_idle = 0;
	if (!_cs_idle) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s DSO: ICF from N%d done; carrier sense busy on [%d,%d]: no ICR\n",
			SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2,
			notification.source_id, _sl, _sr);
		if (_on_dso) {
			trigger_dso_switch_back.Set(FixTimeOffset(SimTime() + SIFS + SLOT_TIME
				+ (double)(DSO_RX_PHY_START_DELAY_US + DSO_SWITCH_BACK_DELAY_US) * MICRO_VALUE, 13, 12));
		} else if (dso_sta_ru_moved) {
			SetPrimaryChannel(dso_sta_stored_primary);
			dso_sta_ru_moved = 0;
		}
		return;
	}
	current_destination_id = notification.source_id;
	current_left_channel  = _sl;
	current_right_channel = _sr;
	node_state = STATE_TX_NPCA_ICR;		// ICR state shared with NPCA (send ICR, then wait for DATA)
	current_tx_duration = (double)DSO_ICR_DURATION_US * MICRO_VALUE;
	icr_notification = GenerateNotification(PACKET_TYPE_DSO_ICR,
		current_destination_id, notification.packet_id, 0, SimTime(), current_tx_duration);
	icr_notification.tx_info.dso_tx = 1;
	icr_notification.tx_info.dso_subband_left  = _sl;
	icr_notification.tx_info.dso_subband_right = _sr;
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s DSO: ICF from N%d done; %s [%d,%d]; sending ICR after SIFS\n",
		SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2,
		current_destination_id, _on_dso ? "switched to the DSO subband" : "RU on the primary subband", _sl, _sr);
	time_to_trigger = SimTime() + SIFS;
	trigger_SIFS.Set(FixTimeOffset(time_to_trigger, 13, 12));
}

/**
 * CheckIcrDecodable (AP, waiting for a DSO/NPCA ICR): start of the ICR of the STA. Its SINR is
 * checked as for any frame (the AP receives on the ICR channels: DSO subband / NPCA primary).
 */
void Node :: CheckIcrDecodable(const Notification &notification) {
	power_rx_interest = power_received_per_node[notification.source_id];
	ComputeMaxInterference(&max_pw_interference, &channel_max_interference,
		notification, node_state, power_received_per_node, &channel_power);
	current_sinr = UpdateSINR(power_rx_interest, max_pw_interference);
	loss_reason = IsPacketLost(node_params.current_primary_channel, notification, notification,
		current_sinr, node_params.capture_effect, current_pd,
		power_rx_interest, node_params.constant_per, node_params.node_id, node_params.capture_effect_model);
	icr_rx_decodable = (loss_reason == PACKET_NOT_LOST);
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s ICR from N%d %s (SINR = %.2f dB, reason %d)\n",
		SimTime(), node_params.node_id, node_state, LOG_D16, LOG_LVL3, notification.source_id,
		icr_rx_decodable ? "can be decoded" : "CANNOT be decoded",
		ConvertPower(LINEAR_TO_DB, current_sinr), loss_reason);
}

/**
 * DsoMuSchedule (AP, EndBackoff): multi-user DSO (DL MU PPDU, RUs of 20 MHz
 * channels). The DSO STAs that can be served now are taken in round-robin order (a STA still
 * switching back from its DSO subband is skipped):
 *  1) an 80/160 MHz STA gets its whole DSO subband if it is idle (one STA per subband);
 *  2) the other STAs, narrowest first, get the widest idle aligned block of their primary
 *     subband not taken yet (the one with P20 if possible); a 20 MHz-only STA whose P20 is
 *     taken gets its DSO subband (S20) instead, if idle.
 * Used only if at least 2 STAs are served and at least one is on its DSO subband (otherwise,
 * single-user DSO, see EndBackoff). The PPDUs (ICF, DATA) span the smallest aligned block with
 * P20 and every RU; busy channels in it are punctured (at most PP_MAX_PUNCTURED; P20 idle).
 * Idle channels without user are transmitted too (no data), so P20 is always occupied.
 * Returns 1 if a multi-user exchange was planned (dso_mu_*, channels_for_tx).
 */
int Node :: DsoMuSchedule() {
	dso_mu_active = 0;
	dso_mu_num_users = 0;
	if (node_params.traffic_model != TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION && buffer.QueueSize() < 2) return 0;
	int prim = node_params.current_primary_channel;
	int ap_min = node_params.min_channel_allowed, ap_max = node_params.max_channel_allowed;
	int owner[NUM_CHANNELS_KOMONDOR];
	for (int c = 0; c < NUM_CHANNELS_KOMONDOR; ++c) owner[c] = -1;
	// Candidates, in round-robin order
	std::vector<int> cand, cmin, cmax;
	for (int i = 0; i < wlan.num_stas; ++i) {
		int sta = wlan.list_sta_id[(dso_rr_idx + i) % wlan.num_stas];
		if (!wlan.IsStaDsoEnabled(sta)) continue;
		std::map<int,double>::iterator av = dso_sta_available_at.find(sta);
		if (av != dso_sta_available_at.end() && av->second > SimTime()) continue;
		int s_min, s_max;
		wlan.GetStaChannelBounds(sta, &s_min, &s_max);
		if (s_min < 0) s_min = ap_min;
		if (s_max < 0) s_max = ap_max;
		if (s_min > prim || prim > s_max || s_min < ap_min || s_max > ap_max) continue;
		cand.push_back(sta);
		cmin.push_back(s_min);
		cmax.push_back(s_max);
	}
	int n_cand = (int) cand.size();
	if (n_cand < 2) return 0;
	std::vector<int> ru_l(n_cand, -1), ru_r(n_cand, -1), on_dso(n_cand, 0);
	int n_dso = 0;
	// 1) 80/160 MHz STAs on their DSO subband
	for (int k = 0; k < n_cand; ++k) {
		int sl, sr, pl, pr;
		if (cmax[k] - cmin[k] + 1 < 4) continue;
		if (!GetDsoSubband(cmin[k], cmax[k], &sl, &sr, &pl, &pr)) continue;
		int ok = 1;
		for (int c = sl; c <= sr; ++c) if (!channels_free[c] || owner[c] >= 0) ok = 0;
		if (!ok) continue;
		for (int c = sl; c <= sr; ++c) owner[c] = k;
		ru_l[k] = sl; ru_r[k] = sr; on_dso[k] = 1; ++n_dso;
	}
	// 2) The others on their primary subband, narrowest first (stable)
	std::vector<int> order;
	for (int k = 0; k < n_cand; ++k) {
		if (ru_l[k] >= 0) continue;
		size_t pos = order.size();
		while (pos > 0 && (cmax[order[pos - 1]] - cmin[order[pos - 1]]) > (cmax[k] - cmin[k])) --pos;
		order.insert(order.begin() + pos, k);
	}
	for (size_t j = 0; j < order.size(); ++j) {
		int k = order[j];
		for (int w = cmax[k] - cmin[k] + 1; w >= 1 && ru_l[k] < 0; w /= 2) {
			int best = -1;
			for (int b = cmin[k]; b + w - 1 <= cmax[k]; b += w) {
				int ok = 1;
				for (int c = b; c < b + w; ++c) if (!channels_free[c] || owner[c] >= 0) ok = 0;
				if (!ok) continue;
				if (best < 0 || (b <= prim && prim < b + w)) best = b;
			}
			if (best >= 0) {
				for (int c = best; c < best + w; ++c) owner[c] = k;
				ru_l[k] = best; ru_r[k] = best + w - 1;
			}
		}
		// 20 MHz-only STA whose P20 is taken: its DSO subband (S20)
		int sl, sr, pl, pr;
		if (ru_l[k] < 0 && cmax[k] == cmin[k]
				&& GetDsoSubband(cmin[k], cmax[k], &sl, &sr, &pl, &pr)
				&& channels_free[sl] && owner[sl] < 0) {
			owner[sl] = k;
			ru_l[k] = sl; ru_r[k] = sr; on_dso[k] = 1; ++n_dso;
		}
	}
	// Users, in round-robin order (without full buffer, at most one per queued packet)
	int max_users = MAX_DSO_MU_USERS;
	if (node_params.traffic_model != TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION && buffer.QueueSize() < max_users)
		max_users = buffer.QueueSize();
	int n_users = 0;
	int lo = prim, hi = prim;
	for (int k = 0; k < n_cand && n_users < max_users; ++k) {
		if (ru_l[k] < 0) continue;
		dso_mu_sta[n_users] = cand[k];
		dso_mu_ru_left[n_users] = ru_l[k];
		dso_mu_ru_right[n_users] = ru_r[k];
		dso_mu_on_dso_subband[n_users] = on_dso[k];
		if (ru_l[k] < lo) lo = ru_l[k];
		if (ru_r[k] > hi) hi = ru_r[k];
		++n_users;
	}
	int n_dso_users = 0;
	for (int u = 0; u < n_users; ++u) n_dso_users += dso_mu_on_dso_subband[u];
	if (n_users < 2 || n_dso_users == 0) return 0;
	// PPDU span: smallest aligned block with P20 and every RU
	int w = 1;
	while ((lo / w) * w + w - 1 < hi) w *= 2;
	int span_l = (lo / w) * w, span_r = span_l + w - 1;
	if (span_l < ap_min || span_r > ap_max || !channels_free[prim]) return 0;
	int punct = 0, n_punct = 0;
	for (int c = span_l; c <= span_r; ++c) {
		if (!channels_free[c]) { punct |= (1 << c); ++n_punct; }
	}
	if (n_punct > PP_MAX_PUNCTURED) return 0;
	// Commit
	for (int c = 0; c < NUM_CHANNELS_KOMONDOR; ++c) {
		channels_for_tx[c] = (c >= span_l && c <= span_r && !(punct & (1 << c))) ? TRUE : FALSE;
		dso_span_channels[c] = channels_for_tx[c];
	}
	pp_punctured_bitmap = punct;
	dso_span_pp_bitmap = punct;
	dso_mu_num_users = n_users;
	for (int u = 0; u < n_users; ++u) {
		// The AP's power is spread over the whole PPDU: the SNR on an RU is that of a
		// transmission over the span, so the MCS is the one the STA reported for that width
		int mcs = mcs_per_node[dso_mu_sta[u] - wlan.list_sta_id[0]][(int)log2((double)(span_r - span_l + 1))];
		dso_mu_mcs[u] = (mcs > 0) ? mcs : MODULATION_BPSK_1_2;
		dso_mu_rx_state[u] = DSO_MU_RX_NONE;
	}
	for (int u = 0; u < n_users; ++u) {
		if (!dso_mu_on_dso_subband[u]) continue;
		dso_channels_for_tx[0] = dso_mu_ru_left[u];
		dso_channels_for_tx[1] = dso_mu_ru_right[u];
		break;
	}
	dso_mu_active = 1;
	dso_tx_flag = 1;
	exchange_sequence = IEEE_802_11_DSO;
	current_destination_id = dso_mu_sta[0];
	dso_rr_idx = (dso_rr_idx + 1) % wlan.num_stas;
	if (node_params.save_node_logs) {
		std::string txt;
		char tmp[96];
		for (int u = 0; u < n_users; ++u) {
			sprintf(tmp, "%sN%d on [%d,%d]%s", u ? ", " : "", dso_mu_sta[u], dso_mu_ru_left[u],
				dso_mu_ru_right[u], dso_mu_on_dso_subband[u] ? " (DSO subband)" : "");
			txt.append(tmp);
		}
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s DSO MU: %d users: %s; PPDU on [%d,%d], punctured bitmap 0x%x\n",
			SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2,
			n_users, txt.c_str(), span_l, span_r, punct);
	}
	return 1;
}

/**
 * DsoMuSetUserList (AP): user list of a multi-user DSO frame (RUs; with with_packets, the
 * A-MPDU of each user, from dso_mu_offset in the buffer).
 */
void Node :: DsoMuSetUserList(TxInfo &tx_info, int with_packets) {
	tx_info.dso_mu_num_users = dso_mu_num_users;
	for (int u = 0; u < dso_mu_num_users; ++u) {
		tx_info.dso_mu_sta[u] = dso_mu_sta[u];
		tx_info.dso_mu_ru_left[u] = dso_mu_ru_left[u];
		tx_info.dso_mu_ru_right[u] = dso_mu_ru_right[u];
		tx_info.dso_mu_num_packets[u] = dso_mu_num_packets[u];
		tx_info.dso_mu_first_packet_id[u] = (with_packets && dso_mu_offset[u] < buffer.QueueSize())
			? buffer.GetPacketAt(dso_mu_offset[u]).packet_id : NO_PACKET_ID;
	}
}

/**
 * DsoMuPrepareIcf (AP): DSO ICF of a multi-user exchange (over the PPDU span, with the DSO
 * padding). Plans the A-MPDU of every user on its RU (its
 * MCS; the longest one, within the PPDU cap, sets the DL MU PPDU duration; the others are
 * padded), generates the packets (full buffer) or shares the queued ones (in user order),
 * and sets the NAV: ICF + SIFS + ICR + SIFS + DATA + SIFS + BA.
 */
void Node :: DsoMuPrepareIcf() {
	node_state = STATE_TX_DSO_ICF;
	current_tx_duration = (double)(DSO_ICF_DURATION_US + DSO_SWITCH_TIME_US) * MICRO_VALUE;
	int full_buffer = (node_params.traffic_model == TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION);
	double pre = (double)(DSO_ICF_DURATION_US + DSO_SWITCH_TIME_US + DSO_ICR_DURATION_US) * MICRO_VALUE + 2.0 * SIFS;
	double r, c, d, a;
	double ack_max = 0, data_max = 0;
	int total = 0;
	// Largest A-MPDU of every user on its RU within the PPDU cap
	for (int u = 0; u < dso_mu_num_users; ++u) {
		int nch = dso_mu_ru_right[u] - dso_mu_ru_left[u] + 1;
		int mcs = dso_mu_mcs[u];
		double bpsy = GetNumberSubcarriers(nch) * Mcs_array::modulation_bits[mcs - 1]
			* Mcs_array::coding_rates[mcs - 1] * IEEE_AX_SU_SPATIAL_STREAMS;
		int n = FindMaximumPacketsAggregated(node_params.max_num_packets_aggregated, node_params.frame_length, bpsy);
		if (n < 1) n = 1;
		ComputeFramesDuration(&r, &c, &d, &a, nch, mcs, n, node_params.frame_length, bpsy);
		double cap = IEEE_AX_MAX_PPDU_DURATION - pre - SIFS - a;
		while (n > 1 && d > cap) {
			--n;
			ComputeFramesDuration(&r, &c, &d, &a, nch, mcs, n, node_params.frame_length, bpsy);
		}
		dso_mu_num_packets[u] = n;
	}
	// Without full buffer, share the queued packets: one per user first (DsoMuSchedule takes
	// at most one user per queued packet), then in user order
	if (!full_buffer) {
		int left = buffer.QueueSize() - dso_mu_num_users;
		for (int u = 0; u < dso_mu_num_users; ++u) {
			int extra = dso_mu_num_packets[u] - 1;
			if (extra > left) extra = left;
			if (extra < 0) extra = 0;
			dso_mu_num_packets[u] = 1 + extra;
			left -= extra;
		}
	}
	for (int u = 0; u < dso_mu_num_users; ++u) {
		int nch = dso_mu_ru_right[u] - dso_mu_ru_left[u] + 1;
		int mcs = dso_mu_mcs[u];
		double bpsy = GetNumberSubcarriers(nch) * Mcs_array::modulation_bits[mcs - 1]
			* Mcs_array::coding_rates[mcs - 1] * IEEE_AX_SU_SPATIAL_STREAMS;
		ComputeFramesDuration(&r, &c, &d, &a, nch, mcs, dso_mu_num_packets[u], node_params.frame_length, bpsy);
		dso_mu_data_duration[u] = d;
		if (d > data_max) data_max = d;
		if (a > ack_max) ack_max = a;
		total += dso_mu_num_packets[u];
	}
	if (full_buffer) {
		// Packets for every user (those generated for the span plan are generated again, same IDs)
		last_packet_generated_id -= buffer.QueueSize();
		while (buffer.QueueSize() > 0) buffer.DelFirstPacket();
		limited_num_packets_aggregated = total;
		InitiateBurstPackets();
	} else {
		limited_num_packets_aggregated = total;
	}
	data_duration = data_max;
	ack_duration = ack_max;
	current_nav_time = current_tx_duration + SIFS + (double)DSO_ICR_DURATION_US * MICRO_VALUE
		+ SIFS + data_duration + SIFS + ack_duration;
	current_nav_time = FixTimeOffset(current_nav_time, 13, 12);
	time_rand_value = 0;
	int rand_icf (2 + rand() % (MAX_NUM_RAND_TIME-2));
	time_rand_value = (double)rand_icf * MAX_DIFFERENCE_SAME_TIME/MAX_NUM_RAND_TIME;
	time_rand_value = FixTimeOffset(time_rand_value, 13, 12);
	current_nav_time = current_nav_time - time_rand_value;
	icf_notification = GenerateNotification(PACKET_TYPE_DSO_ICF, NODE_ID_DSO_MU,
		(buffer.QueueSize() > 0) ? buffer.GetFirstPacket().packet_id : last_packet_generated_id,
		limited_num_packets_aggregated, SimTime(), current_tx_duration);
	icf_notification.tx_info.pp_punctured_bitmap = pp_punctured_bitmap;
	icf_notification.tx_info.dso_tx = 1;
	icf_notification.tx_info.dso_subband_left  = dso_channels_for_tx[0];
	icf_notification.tx_info.dso_subband_right = dso_channels_for_tx[1];
	DsoMuSetUserList(icf_notification.tx_info, 0);
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s DSO MU: ICF on [%d,%d] for %d users (%d packets planned, DATA %.0f us)\n",
		SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL3, current_left_channel, current_right_channel,
		dso_mu_num_users, total, data_duration * 1e6);
	sr_state.flag_change_in_tx_power = FALSE;
	ScheduleTransmission(PACKET_TYPE_DSO_ICF);
}

/**
 * DsoMuPrepareData (AP): DL MU PPDU of a multi-user DSO exchange, SIFS after the ICRs, to the
 * users whose ICR was received (DsoMuResolveIcrs). It spans the PPDU span of the ICF; every user
 * gets its A-MPDU on its RU, in user order from the head of the buffer. The packets planned for
 * users without ICR stay queued.
 */
void Node :: DsoMuPrepareData() {
	int off = 0;
	double data_max = 0, ack_max = 0;
	double r, c, d, a;
	for (int u = 0; u < dso_mu_num_users; ++u) {
		dso_mu_offset[u] = off;
		off += dso_mu_num_packets[u];
		int nch = dso_mu_ru_right[u] - dso_mu_ru_left[u] + 1;
		int mcs = dso_mu_mcs[u];
		double bpsy = GetNumberSubcarriers(nch) * Mcs_array::modulation_bits[mcs - 1]
			* Mcs_array::coding_rates[mcs - 1] * IEEE_AX_SU_SPATIAL_STREAMS;
		ComputeFramesDuration(&r, &c, &d, &a, nch, mcs, dso_mu_num_packets[u], node_params.frame_length, bpsy);
		if (d > data_max) data_max = d;
		if (a > ack_max) ack_max = a;
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s DSO MU DATA: N%d: N_agg = %d on [%d,%d] with modulation %d (%.0f us)\n",
			SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL3, dso_mu_sta[u],
			dso_mu_num_packets[u], dso_mu_ru_left[u], dso_mu_ru_right[u], mcs, d * 1e6);
	}
	limited_num_packets_aggregated = off;
	current_destination_id = dso_mu_sta[0];
	current_modulation = dso_mu_mcs[0];
	data_duration = data_max;
	ack_duration = ack_max;
	current_tx_duration = data_duration;
	current_nav_time = ComputeNavTime(STATE_TX_DATA, rts_duration, cts_duration, data_duration, ack_duration, SIFS);
	current_nav_time = FixTimeOffset(current_nav_time, 13, 12);
	time_rand_value = 0;
	int rand_data (2 + rand() % (MAX_NUM_RAND_TIME-2));
	time_rand_value = (double)rand_data * MAX_DIFFERENCE_SAME_TIME/MAX_NUM_RAND_TIME;
	time_rand_value = FixTimeOffset(time_rand_value, 13, 12);
	current_nav_time = current_nav_time - time_rand_value;
	Notification first = buffer.GetFirstPacket();
	data_notification = GenerateNotification(PACKET_TYPE_DATA, NODE_ID_DSO_MU, first.packet_id,
		limited_num_packets_aggregated, first.timestamp_generated, current_tx_duration);
	data_notification.tx_info.dso_tx = 1;
	DsoMuSetUserList(data_notification.tx_info, 1);
	sr_state.flag_change_in_tx_power = FALSE;
	ScheduleTransmission(PACKET_TYPE_DATA);
	// ScheduleTransmission counted the DATA of the first user only
	for (int u = 1; u < dso_mu_num_users; ++u) {
		++node_stats.data_packets_sent;
		++node_stats.data_packets_sent_per_sta[dso_mu_sta[u] - node_params.node_id - 1];
		++performance_report.data_packets_sent;
	}
}

/**
 * LocalizeDsoMu (any node): a multi-user DSO frame (destination NODE_ID_DSO_MU) heard by one
 * of its users becomes that user's own frame: destination, RU (dso_subband_*) and, for the DL
 * MU PPDU, its channels (the RU, not punctured), A-MPDU and first packet ID. Other nodes keep
 * it as it is (not the destination). Returns 1 if this node is a user.
 */
int Node :: LocalizeDsoMu(Notification &notification) {
	if (notification.destination_id != NODE_ID_DSO_MU) return 0;
	for (int u = 0; u < notification.tx_info.dso_mu_num_users; ++u) {
		if (notification.tx_info.dso_mu_sta[u] != node_params.node_id) continue;
		notification.destination_id = node_params.node_id;
		notification.tx_info.dso_subband_left  = notification.tx_info.dso_mu_ru_left[u];
		notification.tx_info.dso_subband_right = notification.tx_info.dso_mu_ru_right[u];
		if (notification.packet_type == PACKET_TYPE_DATA) {
			notification.left_channel  = notification.tx_info.dso_mu_ru_left[u];
			notification.right_channel = notification.tx_info.dso_mu_ru_right[u];
			notification.tx_info.pp_punctured_bitmap = 0;
			notification.tx_info.num_packets_aggregated = notification.tx_info.dso_mu_num_packets[u];
			notification.packet_id = notification.tx_info.dso_mu_first_packet_id[u];
		}
		return 1;
	}
	return 0;
}

/**
 * DsoMuSinr (AP): SINR of an ICR/BA of a user, received on the first 20 MHz channel of its RU.
 * Same model as for any reception (power_received_per_node: transmissions covering the channel
 * the node receives on), for that channel instead of the AP's primary.
 */
double Node :: DsoMuSinr(const Notification &notification, double *power_interest) {
	std::map<int,double> power_on_channel;
	std::map<int,Notification>::iterator it;
	for (it = ongoing_tx_notification.begin(); it != ongoing_tx_notification.end(); ++it) {
		UpdatePowerSensedPerNode(notification.left_channel, power_on_channel, it->second,
			node_params.central_frequency, node_params.path_loss_model,
			received_power_array[it->first], TX_INITIATED,
			node_params.x, node_params.y, node_params.z);
	}
	*power_interest = 0;
	double interference = 0;
	std::map<int,double>::iterator p;
	for (p = power_on_channel.begin(); p != power_on_channel.end(); ++p) {
		if (p->first == notification.source_id) *power_interest = p->second;
		else interference += p->second;
	}
	return UpdateSINR(*power_interest, interference);
}

/**
 * DsoMuRxStart (AP, multi-user DSO, waiting for the ICRs or the BAs): start of a frame. An
 * ICR/BA of a user is checked on its RU (DsoMuSinr); any start is new interference for the
 * ICRs/BAs being received. The ICR/ACK timeout is cancelled by the first decodable one.
 */
void Node :: DsoMuRxStart(const Notification &notification) {
	int expected = (node_state == STATE_RX_DSO_ICR) ? PACKET_TYPE_DSO_ICR : PACKET_TYPE_ACK;
	int k = -1;
	if (notification.destination_id == node_params.node_id && notification.packet_type == expected) {
		for (int u = 0; u < dso_mu_num_users; ++u) if (dso_mu_sta[u] == notification.source_id) k = u;
	}
	double p, sinr;
	for (int u = 0; u < dso_mu_num_users; ++u) {
		if (u == k || dso_mu_rx_state[u] != DSO_MU_RX_OK) continue;
		sinr = DsoMuSinr(dso_mu_rx_notification[u], &p);
		if (sinr < node_params.capture_effect) {
			dso_mu_rx_state[u] = DSO_MU_RX_BAD;
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s DSO MU: %s of N%d lost by the interference of N%d (SINR = %.2f dB)\n",
				SimTime(), node_params.node_id, node_state, LOG_D15, LOG_LVL3,
				(expected == PACKET_TYPE_ACK) ? "BA" : "ICR", dso_mu_sta[u], notification.source_id,
				ConvertPower(LINEAR_TO_DB, sinr));
		}
	}
	if (k < 0 || dso_mu_rx_state[k] != DSO_MU_RX_NONE) return;
	dso_mu_rx_notification[k] = notification;
	sinr = DsoMuSinr(notification, &p);
	int loss = IsPacketLost(notification.left_channel, notification, notification, sinr,
		node_params.capture_effect, current_pd, p, node_params.constant_per,
		node_params.node_id, node_params.capture_effect_model);
	dso_mu_rx_state[k] = (loss == PACKET_NOT_LOST) ? DSO_MU_RX_OK : DSO_MU_RX_BAD;
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s DSO MU: %s from N%d on [%d,%d] %s (SINR = %.2f dB, reason %d)\n",
		SimTime(), node_params.node_id, node_state, LOG_D16, LOG_LVL3,
		(expected == PACKET_TYPE_ACK) ? "BA" : "ICR", notification.source_id,
		notification.left_channel, notification.right_channel,
		(loss == PACKET_NOT_LOST) ? "can be decoded" : "CANNOT be decoded",
		ConvertPower(LINEAR_TO_DB, sinr), loss);
	if (loss == PACKET_NOT_LOST) {
		if (expected == PACKET_TYPE_ACK) trigger_ACK_timeout.Cancel();
		else trigger_CTS_timeout.Cancel();
	}
}

/**
 * DsoMuRxFinish (AP, multi-user DSO): end of a frame. Once every ICR/BA that started is over,
 * the exchange goes on (DsoMuResolveIcrs / DsoMuResolveAcks).
 */
void Node :: DsoMuRxFinish(const Notification &notification) {
	int expected = (node_state == STATE_RX_DSO_ICR) ? PACKET_TYPE_DSO_ICR : PACKET_TYPE_ACK;
	if (notification.destination_id == node_params.node_id && notification.packet_type == expected) {
		for (int u = 0; u < dso_mu_num_users; ++u) {
			if (dso_mu_sta[u] != notification.source_id) continue;
			if (dso_mu_rx_state[u] == DSO_MU_RX_OK) dso_mu_rx_state[u] = DSO_MU_RX_DONE_OK;
			else if (dso_mu_rx_state[u] == DSO_MU_RX_BAD) dso_mu_rx_state[u] = DSO_MU_RX_DONE_BAD;
		}
	}
	int in_progress = 0, done = 0;
	for (int u = 0; u < dso_mu_num_users; ++u) {
		if (dso_mu_rx_state[u] == DSO_MU_RX_OK || dso_mu_rx_state[u] == DSO_MU_RX_BAD) in_progress = 1;
		if (dso_mu_rx_state[u] == DSO_MU_RX_DONE_OK || dso_mu_rx_state[u] == DSO_MU_RX_DONE_BAD) done = 1;
	}
	if (in_progress || !done) return;
	if (expected == PACKET_TYPE_DSO_ICR) DsoMuResolveIcrs();
	else DsoMuResolveAcks();
}

/**
 * DsoMuResolveIcrs (AP): ICRs over. The users whose ICR was received get the DL MU PPDU, SIFS
 * after the ICRs (no ICR on P20 is fine, the PPDU still occupies P20). The
 * others are dropped from the exchange (a user on its DSO subband switches back). If no
 * ICR was received, the attempt fails as with an ICR timeout.
 */
void Node :: DsoMuResolveIcrs() {
	int n = 0;
	for (int u = 0; u < dso_mu_num_users; ++u) {
		if (dso_mu_rx_state[u] != DSO_MU_RX_DONE_OK) {
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s DSO MU: no ICR from N%d: not served\n",
				SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2, dso_mu_sta[u]);
			if (dso_mu_on_dso_subband[u]) dso_sta_available_at[dso_mu_sta[u]] = SimTime() + SIFS + SLOT_TIME
				+ (double)(DSO_RX_PHY_START_DELAY_US + DSO_SWITCH_BACK_DELAY_US) * MICRO_VALUE;
			continue;
		}
		dso_mu_sta[n] = dso_mu_sta[u];
		dso_mu_ru_left[n] = dso_mu_ru_left[u];
		dso_mu_ru_right[n] = dso_mu_ru_right[u];
		dso_mu_on_dso_subband[n] = dso_mu_on_dso_subband[u];
		dso_mu_mcs[n] = dso_mu_mcs[u];
		dso_mu_num_packets[n] = dso_mu_num_packets[u];
		dso_mu_data_duration[n] = dso_mu_data_duration[u];
		++n;
	}
	dso_mu_num_users = n;
	for (int u = 0; u < MAX_DSO_MU_USERS; ++u) dso_mu_rx_state[u] = DSO_MU_RX_NONE;
	if (n == 0) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s DSO MU: no ICR received\n",
			SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2);
		trigger_CTS_timeout.Set(FixTimeOffset(SimTime(), 13, 12));	// failed attempt (CtsTimeout)
		return;
	}
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s DSO MU: ICRs received from %d user(s); proceeding to DATA\n",
		SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2, n);
	for (int c = 0; c < NUM_CHANNELS_KOMONDOR; ++c) channels_for_tx[c] = dso_span_channels[c];
	pp_punctured_bitmap = dso_span_pp_bitmap;
	node_state = STATE_TX_DATA_DSO;
	mapc_sifs_start = TRUE;	// DATA starts SIFS after the ICRs
	PrepareNewTransmission();
}

/**
 * DsoMuResolveAcks (AP): BAs over. The A-MPDU of every user with a BA is acknowledged (statistics,
 * removed from the buffer); the packets of the other users count one more failed attempt
 * (dropped at the retry limit; with the full-buffer model, lost), as in FailPacketsInFlight.
 * Success (CW reset) if at least one BA was received; with none, the ACK timeout handles it.
 */
void Node :: DsoMuResolveAcks() {
	int any_ok = 0;
	for (int u = 0; u < dso_mu_num_users; ++u) if (dso_mu_rx_state[u] == DSO_MU_RX_DONE_OK) any_ok = 1;
	if (!any_ok) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s DSO MU: no BA received\n",
			SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2);
		trigger_ACK_timeout.Set(FixTimeOffset(SimTime(), 13, 12));	// failed attempt (AckTimeout)
		return;
	}
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s -------------------------------------\n",
		SimTime(), node_params.node_id, node_state, LOG_D08, LOG_LVL2);
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s TRANSMISSION #%d SUCCESSFULLY FINISHED! (DSO MU)\n",
		SimTime(), node_params.node_id, node_state, LOG_D08, LOG_LVL2, current_tx_attempt);
	last_transmission_successful = 1;
	current_tx_duration = current_tx_duration + (ack_duration + SIFS);
	int full_buffer = (node_params.traffic_model == TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION);
	int saved_destination = current_destination_id;
	std::vector<int> del;	// buffer indices to remove
	char suffix[96];
	for (int u = 0; u < dso_mu_num_users; ++u) {
		int sta = dso_mu_sta[u];
		int ix_sta = sta - node_params.node_id - 1;
		int first = dso_mu_offset[u];
		int last = first + dso_mu_num_packets[u];
		if (last > buffer.QueueSize()) last = buffer.QueueSize();
		current_destination_id = sta;	// for the per-packet trace
		std::vector<int> ids;
		for (int i = first; i < last; ++i) ids.push_back(buffer.m_queue[i].packet_id);
		if (dso_mu_rx_state[u] == DSO_MU_RX_DONE_OK) {
			++node_stats.data_packets_acked;
			++node_stats.data_packets_acked_per_sta[ix_sta];
			++performance_report.data_packets_acked;
			for (int i = first; i < last; ++i) {
				++node_stats.data_frames_acked;
				++node_stats.data_frames_acked_per_sta[ix_sta];
				++performance_report.data_frames_acked;
				++node_stats.num_delay_measurements;
				double pkt_ts = buffer.GetPacketAt(i).timestamp_generated;
				node_stats.sum_delays = node_stats.sum_delays + (SimTime() - pkt_ts);
				delay_rec.Add(pkt_ts, SimTime() - pkt_ts, node_params.simulation_code, node_params.node_code);
				if (pkt_ts > (node_params.simulation_time_komondor - node_stats.last_measurements_window)) {
					++node_stats.last_data_frames_acked;
					++node_stats.last_num_delay_measurements;
					node_stats.last_sum_delays = node_stats.last_sum_delays + (SimTime() - pkt_ts);
				}
				performance_report.sum_delays = performance_report.sum_delays + (SimTime() - pkt_ts);
				++performance_report.num_delay_measurements;
				if ((SimTime() - pkt_ts) > performance_report.max_delay) performance_report.max_delay = SimTime() - pkt_ts;
				if ((SimTime() - pkt_ts) < performance_report.min_delay) performance_report.min_delay = SimTime() - pkt_ts;
				del.push_back(i);
			}
			LogPacketIdList("ACKED", ids, "");
		} else {
			// No BA from this user: a failed attempt for its packets
			++node_stats.data_packets_lost;
			++node_stats.data_packets_lost_per_sta[ix_sta];
			++performance_report.data_packets_lost;
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s DSO MU: no BA from N%d\n",
				SimTime(), node_params.node_id, node_state, LOG_D17, LOG_LVL2, sta);
			if (full_buffer) {
				LogPacketIdList("LOST", ids, "(full-buffer model: no retransmissions)");
				node_stats.data_frames_lost_retry += (int) ids.size();
				continue;
			}
			std::vector<int> lost_ids, retry_ids;
			for (int i = first; i < last; ++i) {
				Notification &packet = buffer.m_queue[i];
				++packet.num_retries;
				if (packet.num_retries > node_params.max_retries) {
					lost_ids.push_back(packet.packet_id);
					del.push_back(i);
				} else {
					retry_ids.push_back(packet.packet_id);
				}
			}
			sprintf(suffix, "(retry follows, max_retries = %d)", node_params.max_retries);
			LogPacketIdList("RETRY", retry_ids, suffix);
			sprintf(suffix, "(dropped after %d attempt(s))", node_params.max_retries + 1);
			LogPacketIdList("LOST", lost_ids, suffix);
			node_stats.data_frames_lost_retry += (int) lost_ids.size();
			if (!retry_ids.empty()) ++node_stats.data_packets_retried;
		}
	}
	current_destination_id = saved_destination;
	if (!full_buffer) {
		std::sort(del.begin(), del.end());
		for (int i = (int) del.size() - 1; i >= 0; --i) buffer.DeletePacketIn(del[i]);
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s Data packet/s removed from buffer (queue: %d/%d).\n",
			SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3,
			buffer.QueueSize(), PACKET_BUFFER_SIZE);
	}
	num_packets_in_flight = 0;
	HandleContentionWindow(
		node_params.cw_adaptation, RESET_CW, &ca_state.deterministic_bo_active, &ca_state.current_cw_min, &ca_state.current_cw_max,
		&ca_state.cw_stage_current, node_params.cw_min_default, node_params.cw_max_default, node_params.cw_stage_max,
		distance_to_token, node_params.backoff_type, current_traffic_type, node_params.edca_param_set);
	RestartNode(FALSE);
}

/**
 * IsInterBssFrame: BSS color if both are known (> 0; 0 means no color); otherwise, WLAN
 * membership of the sender.
 */
int Node :: IsInterBssFrame(const Notification &notification) {
	if (node_params.bss_color > 0 && notification.tx_info.bss_color > 0)
		return notification.tx_info.bss_color != node_params.bss_color;
	if (notification.source_id == wlan.ap_id) return 0;
	for (int _si = 0; _si < wlan.num_stas; ++_si)
		if (wlan.list_sta_id[_si] == notification.source_id) return 0;
	return 1;
}

/**
 * CheckNpcaTrigger: start of a decodable frame on the BSS primary channel, heard in SENSING
 * or in NAV. Arms the switch to the NPCA primary if:
 *  - the frame is an inter-BSS DATA (RTS/CTS/ICF/ICR/ACK never trigger the switch);
 *  - it covers the BSS primary and not the NPCA primary (punctured channels excluded);
 *  - in NAV, the NAV is not intra-BSS (a NAV set by the RTS/ICF or CTS/ICR of that same
 *    TXOP does not block the switch);
 *  - the remaining duration, minus the switching and switch back delays, exceeds
 *    npca_min_dur_threshold_us.
 * Remaining duration: max of the DATA, its NAV and, if the RTS/ICF or CTS/ICR of the same TXOP
 * set the NAV, that NAV.
 */
void Node :: CheckNpcaTrigger(const Notification &notification) {
	if (!npca_enabled || npca_primary_channel < 0 || npca_on_npca_channel
			|| trigger_npca_switch.Active()) return;
	if (notification.packet_type != PACKET_TYPE_DATA) return;
	int _prim = node_params.current_primary_channel;
	if (notification.left_channel > _prim || _prim > notification.right_channel
			|| (notification.tx_info.pp_punctured_bitmap & (1 << _prim))) return;
	if (!IsInterBssFrame(notification)) return;
	if (notification.left_channel <= npca_primary_channel && npca_primary_channel <= notification.right_channel
			&& !(notification.tx_info.pp_punctured_bitmap & (1 << npca_primary_channel))) return;
	double _rem_us = notification.tx_duration / MICRO_VALUE;
	double _nav_us = notification.tx_info.nav_time / MICRO_VALUE;
	if (_nav_us > _rem_us) _rem_us = _nav_us;
	if (node_state == STATE_NAV) {
		int _intra_nav = sr_state.spatial_reuse_enabled ? trigger_NAV_timeout.Active()
			: !IsInterBssFrame(nav_notification);
		if (_intra_nav) {
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s NPCA: inter-BSS DATA from N%d, but the intra-BSS NAV is set: no switch\n",
				SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL2, notification.source_id);
			return;
		}
		// NAV set by the ICF (RTS) or ICR (CTS) of this same TXOP
		if (nav_notification.source_id == notification.source_id
				|| nav_notification.destination_id == notification.source_id) {
			double _nav_end = sr_state.spatial_reuse_enabled ? trigger_inter_bss_NAV_timeout.GetTime()
				: trigger_NAV_timeout.GetTime();
			double _cframe_us = (_nav_end - SimTime()) / MICRO_VALUE;
			if (_cframe_us > _rem_us) _rem_us = _cframe_us;
		}
	} else if (node_state != STATE_SENSING) {
		return;
	}
	if (_rem_us - npca_switching_delay_us - npca_switch_back_delay_us
			<= (double)npca_min_dur_threshold_us) return;
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s NPCA: inter-BSS DATA from N%d on the BSS primary (remaining %.1f us)\n",
		SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1, notification.source_id, _rem_us);
	CheckAndArmNpcaSwitch(SimTime() + _rem_us * MICRO_VALUE);
}

/**
 * CheckAndArmNpcaSwitch: freeze primary backoff and arm switch to NPCA channel.
 */
void Node :: CheckAndArmNpcaSwitch(double obss_txop_end) {
	if (trigger_npca_switch.Active()) return;
	npca_obss_txop_end = obss_txop_end;
	if (trigger_end_backoff.Active())
		npca_stored_backoff_counter = (int)(ComputeRemainingBackoff(
			node_params.backoff_type, trigger_end_backoff.GetTime() - SimTime()) / SLOT_TIME + 0.5);
	else
		npca_stored_backoff_counter = (ca_state.remaining_backoff > 0)
			? (int)(ca_state.remaining_backoff / SLOT_TIME + 0.5) : 0;
	npca_stored_cw = ca_state.current_cw_max;
	npca_stored_primary_channel = node_params.current_primary_channel;
	trigger_end_backoff.Cancel();
	trigger_start_backoff.Cancel();
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s NPCA: arming switch to ch%d (stored BO=%d)\n",
		SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1,
		npca_primary_channel, npca_stored_backoff_counter);
	time_to_trigger = SimTime() + (double)npca_switching_delay_us * MICRO_VALUE;
	trigger_npca_switch.Set(FixTimeOffset(time_to_trigger, 13, 12));
}

/**
 * NpcaSwitchComplete: radio tuned to NPCA channel. Start NPCA_TIMER and draw backoff.
 */
void Node :: NpcaSwitchComplete(trigger_t &) {
	if (node_state != STATE_NAV && node_state != STATE_SENSING) {
		// Busy with its own BSS since the switch was armed (e.g., it started receiving a frame
		// of its AP/STA at the same time as the OBSS PPDU): stay on the BSS primary
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s NPCA: switch cancelled (busy in state %d)\n",
			SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1, node_state);
		if (node_params.node_type == NODE_TYPE_AP) {
			ca_state.remaining_backoff = (double)npca_stored_backoff_counter * SLOT_TIME;
			ca_state.current_cw_max    = npca_stored_cw;
		}
		return;
	}
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s NPCA: on ch%d; starting NPCA_TIMER\n",
		SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1, npca_primary_channel);
	npca_on_npca_channel = 1;
	// STA: it only listens on the NPCA primary (for its AP's ICF); whether the NPCA channels
	// are idle for a transmission is the AP's check (below and in EndNpcaBackoff).
	if (node_params.node_type != NODE_TYPE_AP) {
		SetPrimaryChannel(npca_primary_channel);
		// NPCA_TIMER = remaining duration - switching delay - switch back delay,
		// counted from now (the switch completion): it expires a switch back delay before the
		// end of the OBSS PPDU/TXOP
		trigger_npca_timer.Set(FixTimeOffset(NpcaTimerEnd(), 13, 12));
		return;
	}
	int _nl = -1, _nr = -1;
	if (!GetTxChannelsNPCA(&_nl, &_nr, npca_primary_channel,
			node_params.current_primary_channel,
			node_params.min_channel_allowed, node_params.max_channel_allowed,
			&channel_power, current_pd)) {
		npca_on_npca_channel = 0;
		ca_state.remaining_backoff = (double)npca_stored_backoff_counter * SLOT_TIME;
		ca_state.current_cw_max    = npca_stored_cw;
		// The OBSS PPDU is still on the BSS primary: if its NAV is set, wait in NAV
		// (NavTimeout resumes the backoff) instead of counting down over it
		// (with spatial reuse, an inter-BSS NAV runs on trigger_inter_bss_NAV_timeout)
		if (trigger_NAV_timeout.Active() || trigger_inter_bss_NAV_timeout.Active()) return;
		time_to_trigger = SimTime() + DIFS;
		trigger_start_backoff.Set(FixTimeOffset(time_to_trigger, 13, 12));
		return;
	}
	for (int _c = 0; _c < NUM_CHANNELS_KOMONDOR; ++_c)
		npca_channels_for_tx[_c] = (_c >= _nl && _c <= _nr) ? TRUE : FALSE;
	// Update effective primary channel so IsPacketLost passes for NPCA frames
	SetPrimaryChannel(npca_primary_channel);
	trigger_npca_timer.Set(FixTimeOffset(NpcaTimerEnd(), 13, 12));	// (as for the STA)
	{
		int _cw_base = (1 << npca_init_qsrc) * (GetAcCwMin(current_traffic_type, node_params.edca_param_set) + 1) - 1;
		npca_cw = _cw_base;
		int _bo = (int)(((double)rand() / (double)RAND_MAX) * (double)_cw_base);
		time_to_trigger = SimTime() + (double)_bo * SLOT_TIME;
		if (time_to_trigger <= SimTime()) time_to_trigger = SimTime() + SLOT_TIME;
		trigger_npca_backoff.Set(FixTimeOffset(time_to_trigger, 13, 12));
	}
}

/**
 * EndNpcaBackoff: NPCA EDCA backoff expired. Check channels and start ICF.
 */
void Node :: EndNpcaBackoff(trigger_t &) {
	if (!npca_on_npca_channel) return;
	if (node_params.node_type != NODE_TYPE_AP) return;
	int _nl = -1, _nr = -1;
	if (!GetTxChannelsNPCA(&_nl, &_nr, npca_primary_channel,
			npca_stored_primary_channel,
			node_params.min_channel_allowed, node_params.max_channel_allowed,
			&channel_power, current_pd)) {
		int _bo = (int)(((double)rand() / (double)RAND_MAX) * (double)npca_cw);
		if (_bo < 1) _bo = 1;
		time_to_trigger = SimTime() + (double)_bo * SLOT_TIME;
		trigger_npca_backoff.Set(FixTimeOffset(time_to_trigger, 13, 12));
		return;
	}
	for (int _c = 0; _c < NUM_CHANNELS_KOMONDOR; ++_c)
		npca_channels_for_tx[_c] = (_c >= _nl && _c <= _nr) ? TRUE : FALSE;
	// MCS not known yet for a STA (e.g., the first transmission of the AP is this NPCA one):
	// request it, as EndBackoff does (RequestMCS sets the channel range to the primary)
	for (int n = 0; n < wlan.num_stas; ++n) {
		if (change_modulation_flag[n]) {
			current_destination_id = wlan.list_sta_id[n];
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s NPCA: requesting MCS to N%d\n",
				SimTime(), node_params.node_id, node_state, LOG_F02, LOG_LVL2, current_destination_id);
			RequestMCS();
		}
	}
	current_left_channel  = _nl;
	current_right_channel = _nr;
	for (int _c = 0; _c < NUM_CHANNELS_KOMONDOR; ++_c)
		channels_for_tx[_c] = npca_channels_for_tx[_c];
	if (wlan.num_stas > 0)
		current_destination_id = wlan.list_sta_id[dso_rr_idx % wlan.num_stas];
	ComputeFramesDuration(&rts_duration, &cts_duration, &data_duration, &ack_duration,
		current_right_channel - current_left_channel + 1, current_modulation,
		limited_num_packets_aggregated, node_params.frame_length, bits_ofdm_sym);
	{
		// The NPCA TXOP must end by the end of the OBSS TXOP: if not even ICF + ICR + a
		// one-MPDU DATA + ACK fits, give up and return to the BSS primary
		int _nch = _nr - _nl + 1;
		int _ix = current_destination_id - wlan.list_sta_id[0];
		int _mcs = mcs_per_node[_ix][(int)log2((double)_nch)];
		if (_mcs <= 0) _mcs = MODULATION_BPSK_1_2;
		double _bpsy = GetNumberSubcarriers(_nch) * Mcs_array::modulation_bits[_mcs - 1]
			* Mcs_array::coding_rates[_mcs - 1] * IEEE_AX_SU_SPATIAL_STREAMS;
		double _r, _c, _d1, _a;
		ComputeFramesDuration(&_r, &_c, &_d1, &_a, _nch, _mcs, 1, node_params.frame_length, _bpsy);
		double _cap = NpcaDataDurationCap(SimTime() + (double)NPCA_ICF_DURATION_US * MICRO_VALUE + SIFS
			+ (double)NPCA_ICR_DURATION_US * MICRO_VALUE + SIFS, _a);
		if (_d1 > _cap) {
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s NPCA: no time left before NPCA_TIMER expires (at %.12f) for an exchange; returning to BSS primary\n",
				SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1, NpcaTimerEnd());
			trigger_npca_timer.Set(FixTimeOffset(SimTime(), 13, 12));
			return;
		}
	}
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s NPCA: backoff done; ICF on [%d,%d]\n",
		SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1, _nl, _nr);
	node_state = STATE_TX_NPCA_ICF;
	exchange_sequence = IEEE_802_11_NPCA;
	PrepareNewTransmission();
}

/**
 * NpcaDataDurationCap: longest NPCA DATA that, starting at data_start_time, ends with its
 * ACK (after SIFS) by the end of the OBSS TXOP that triggered NPCA.
 */
double Node :: NpcaDataDurationCap(double data_start_time, double ack_duration) {
	return NpcaTimerEnd() - data_start_time - SIFS - ack_duration;
}

/**
 * NpcaTimerEnd: expiry of NPCA_TIMER at the end of the OBSS PPDU/TXOP minus
 * the switch back delay. The node switches back then so the NPCA exchange must
 * end by this time.
 */
double Node :: NpcaTimerEnd() {
	return npca_obss_txop_end - (double)npca_switch_back_delay_us * MICRO_VALUE;
}

/**
 * ResizeIcfPlannedPackets: DATA of an NPCA/DSO exchange. With full-buffer traffic, the
 * packets of the attempt were generated at its ICF, into an empty buffer, for the A-MPDU
 * planned then; the DATA caps may change it. Generate them again for the final A-MPDU,
 * with the same IDs, so that no packet is generated and then dropped unsent (IDs skipped).
 */
void Node :: ResizeIcfPlannedPackets() {
	if (node_params.traffic_model != TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION) return;
	if (buffer.QueueSize() == limited_num_packets_aggregated) return;
	last_packet_generated_id -= buffer.QueueSize();
	while (buffer.QueueSize() > 0) buffer.DelFirstPacket();
	InitiateBurstPackets();
}

/**
 * NpcaIcrTimeout: ICR wait done. Send DATA on NPCA channels.
 */
void Node :: NpcaIcrTimeout(trigger_t &) {
	if (!npca_on_npca_channel || node_state != STATE_RX_NPCA_ICR) return;
	// No ICR: the STA did not get the ICF (or its ICR was lost), so DATA would fail too.
	// Failed attempt, as a CTS timeout: double the NPCA CW and back off again on the NPCA
	// channel, in NAV as before the ICF (the primary backoff stays frozen).
	npca_txop_active = 0;
	node_state = STATE_NAV;
	if (!trigger_npca_timer.Active()) {
		// NPCA_TIMER (or the OBSS NAV, see NavTimeout) expired during the attempt: back to the BSS primary
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s NPCA: ICR timeout; no DATA. NPCA time over: returning to BSS primary\n",
			SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1);
		trigger_npca_timer.Set(FixTimeOffset(SimTime(), 13, 12));
		return;
	}
	int _cw_max = GetAcCwMax(current_traffic_type, node_params.edca_param_set);
	npca_cw = 2 * (npca_cw + 1) - 1;
	if (npca_cw > _cw_max) npca_cw = _cw_max;
	int _bo = (int)(((double)rand() / (double)RAND_MAX) * (double)npca_cw);
	if (_bo < 1) _bo = 1;
	time_to_trigger = SimTime() + SIFS + (double)_bo * SLOT_TIME;
	trigger_npca_backoff.Set(FixTimeOffset(time_to_trigger, 13, 12));
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s NPCA: ICR timeout; no DATA. New NPCA backoff of %d slots (CW = %d)\n",
		SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1, _bo, npca_cw);
}

/**
 * NpcaSwitchBack: NPCA_TIMER expired. Restore BSS primary backoff.
 */
void Node :: NpcaSwitchBack(trigger_t &) {
	if (npca_txop_active) {
		// The exchange ends with RestartNode, which restores the BSS primary
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s NPCA: TIMER expired during an NPCA exchange; returning at its end\n",
			SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1);
		return;
	}
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s NPCA: TIMER expired; returning to BSS primary\n",
		SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1);
	NpcaReturnToPrimary();
}

/**
 * NpcaExchangeEnded: called by RestartNode at the end of an exchange (ICF/ICR/DATA/ACK,
 * successful or not) on the NPCA channel. Before NPCA_TIMER expires, the node stays on the
 * NPCA channel, in NAV as before the exchange (the OBSS still holds the BSS primary): the AP
 * may start another TXOP, a STA waits for another ICF. Once it has expired
 * (during the exchange), the node switches back now.
 */
void Node :: NpcaExchangeEnded() {
	int was_txop = npca_txop_active;
	npca_txop_active = 0;
	trigger_npca_icr_timeout.Cancel();
	trigger_npca_backoff.Cancel();
	if (!trigger_npca_timer.Active()) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s NPCA: exchange ended after NPCA_TIMER expired; returning to BSS primary\n",
			SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1);
		NpcaReturnToPrimary();
		return;
	}
	node_state = STATE_NAV;
	if (node_params.node_type != NODE_TYPE_AP || !node_is_transmitter || buffer.QueueSize() == 0) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s NPCA: exchange ended; staying on ch%d until NPCA_TIMER expires (at %.12f)\n",
			SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1,
			npca_primary_channel, trigger_npca_timer.GetTime());
		return;
	}
	// New NPCA backoff: back to the initial NPCA CW after a success, CW
	// doubled after a failure (NOTE 2)
	int _cw_base = (1 << npca_init_qsrc) * (GetAcCwMin(current_traffic_type, node_params.edca_param_set) + 1) - 1;
	if (was_txop && !last_transmission_successful) {
		int _cw_max = GetAcCwMax(current_traffic_type, node_params.edca_param_set);
		npca_cw = 2 * (npca_cw + 1) - 1;
		if (npca_cw > _cw_max) npca_cw = _cw_max;
	} else {
		npca_cw = _cw_base;
	}
	int _bo = (int)(((double)rand() / (double)RAND_MAX) * (double)npca_cw);
	if (_bo < 1) _bo = 1;
	time_to_trigger = SimTime() + DIFS + (double)_bo * SLOT_TIME;
	trigger_npca_backoff.Set(FixTimeOffset(time_to_trigger, 13, 12));
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s NPCA: exchange ended; staying on ch%d until NPCA_TIMER expires (at %.12f). New NPCA backoff of %d slots (CW = %d)\n",
		SimTime(), node_params.node_id, node_state, LOG_F00, LOG_LVL1,
		npca_primary_channel, trigger_npca_timer.GetTime(), _bo, npca_cw);
}

/**
 * NpcaReturnToPrimary: switch back to the BSS primary channel: restore the backoff
 * counter and CW stored at the switch, then wait in NAV if the OBSS NAV is still set, or
 * resume the backoff after the switch back delay.
 */
void Node :: NpcaReturnToPrimary() {
	trigger_npca_timer.Cancel();
	trigger_npca_switch.Cancel();
	trigger_npca_icr_timeout.Cancel();
	trigger_npca_backoff.Cancel();
	npca_on_npca_channel = 0;
	SetPrimaryChannel(npca_stored_primary_channel);
	current_left_channel  = node_params.min_channel_allowed;
	current_right_channel = node_params.max_channel_allowed;
	for (int _c = 0; _c < NUM_CHANNELS_KOMONDOR; ++_c)
		channels_for_tx[_c] = FALSE;
	channels_for_tx[node_params.current_primary_channel] = TRUE;
	ca_state.remaining_backoff = (double)npca_stored_backoff_counter * SLOT_TIME;
	ca_state.current_cw_max    = npca_stored_cw;
	if (trigger_NAV_timeout.Active() || trigger_inter_bss_NAV_timeout.Active()) {
		// The OBSS NAV (intra- or inter-BSS timer) is still set: wait in NAV; NavTimeout
		// resumes the backoff
		node_state = STATE_NAV;
		return;
	}
	node_state = STATE_SENSING;
	// Only a node with traffic contends (as in RestartNode): a STA just listens again
	if (!node_is_transmitter) return;
	time_to_trigger = SimTime() + (double)npca_switch_back_delay_us * MICRO_VALUE + DIFS;
	trigger_start_backoff.Set(FixTimeOffset(time_to_trigger, 13, 12));
}

/**
 * HandleFinishTX_StateRxIcf: coordinated AP responds with ICR after receiving ICF
 */
void Node :: HandleFinishTX_StateRxIcf(const Notification &notification) {
	// Only the end of the ICF being received counts: the end of an overlapping ICF of
	// another coordinator (simultaneous backoff expiry) is interference, not an invitation.
	if (notification.packet_type != PACKET_TYPE_ICF
			|| notification.destination_id != NODE_ID_MAPC_BROADCAST
			|| notification.source_id != incoming_notification.source_id
			|| notification.mapc_group_id != wlan.mapc_group_ids[mapc_active_group_idx]) return;
	// Only coordinated APs (not STAs) respond; only the targeted AP responds with ICR
	if (node_params.node_type != NODE_TYPE_AP) return;
	if (notification.mapc_target_ap_id != node_params.node_id) {
		// ICF of our group for another peer (groups of 3+ APs): the coordinator and that
		// peer own the channel for the rest of the round. Defer until the end of the ICF's
		// NAV (counted from the ICF start), as any other node that decodes the ICF does.
		coordinator_ap_id = NODE_ID_NONE;
		double nav_end = incoming_notification.timestamp + incoming_notification.tx_info.nav_time;
		if (incoming_notification.packet_type == PACKET_TYPE_ICF
				&& nav_end - TIME_OUT_EXTRA_TIME > SimTime()) {
			if (node_is_transmitter) PauseBackoff();
			nav_notification = incoming_notification;
			current_nav_time = nav_end - SimTime();
			time_to_trigger = nav_end - TIME_OUT_EXTRA_TIME;
			if (sr_state.spatial_reuse_enabled && sr_state.type_last_sensed_packet != INTRA_BSS_FRAME) {
				trigger_inter_bss_NAV_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
			} else {
				trigger_NAV_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
			}
			node_state = STATE_NAV;
			node_stats.last_time_not_in_nav = SimTime();
			++node_stats.times_went_to_nav;
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s ICF from N%d invites N%d, not us: entering NAV during %.12f (until %.12f)\n",
				SimTime(), node_params.node_id, node_state, LOG_D08, LOG_LVL3,
				notification.source_id, notification.mapc_target_ap_id, current_nav_time, time_to_trigger);
		} else {
			RestartNode(FALSE);
		}
		return;
	}

	// CCA check: same pattern as RTS -> CTS
	GetChannelOccupancyByCCA(node_params.current_primary_channel, node_params.pifs_activated,
		channels_free, current_left_channel, current_right_channel,
		&channel_power, current_pd, timestamp_channel_becomes_free, SimTime(), PIFS);

	int resp_punctured_bitmap = 0;	// Preamble puncturing: channels punctured in this response
	GetTxChannels(channels_for_tx, node_params.current_dcb_policy, channels_free,
		current_left_channel, current_right_channel, node_params.current_primary_channel,
		NUM_CHANNELS_KOMONDOR, &channel_power, channel_aggregation_cca_model, &resp_punctured_bitmap);

	if (channels_for_tx[0] == TX_NOT_POSSIBLE) {
		RestartNode(TRUE);
		return;
	}

	GetTxRangeWithPuncturing(channels_for_tx, resp_punctured_bitmap,
		&current_left_channel, &current_right_channel);

	current_destination_id = coordinator_ap_id;
	node_state             = STATE_TX_ICR;
	++node_stats.num_icr_tx;
	current_tx_duration    = cts_duration;

	icr_notification = GenerateNotification(PACKET_TYPE_ICR, coordinator_ap_id,
		notification.packet_id, notification.tx_info.num_packets_aggregated,
		notification.timestamp_generated, current_tx_duration);
	icr_notification.mapc_group_id = wlan.mapc_group_ids[mapc_active_group_idx];
	icr_notification.tx_duration = current_tx_duration;
	// Report data availability to coordinator so it can skip the MU-RTS slot if needed
	icr_notification.mapc_has_data = (node_params.traffic_model == TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION
		|| buffer.QueueSize() > 0) ? TRUE : FALSE;

	// Co-SR/BF: embed this AP's desired DATA duration so coordinator can negotiate aligned TXOP.
	// Use mcs_per_node[0] (first STA); report 0 if MCS is not yet established.
	if (wlan.mapc_method_ids[mapc_active_group_idx] != CO_TDMA) {
		int _ix_ch = (int)log2((double)(current_right_channel - current_left_channel + 1));
		int _mod   = mcs_per_node[0][_ix_ch];
		if (_mod > 0) {
			double _bs = (double)GetNumberSubcarriers(current_right_channel - current_left_channel + 1)
				* Mcs_array::modulation_bits[_mod - 1]
				* Mcs_array::coding_rates[_mod - 1]
				* (double)IEEE_AX_SU_SPATIAL_STREAMS
				* ((double)GetNumActiveChannels(resp_punctured_bitmap, current_left_channel, current_right_channel)
				   / (double)(current_right_channel - current_left_channel + 1));
			int _lnpa = (node_params.traffic_model == TRAFFIC_FULL_BUFFER_NO_DIFFERENTIATION)
				? node_params.max_num_packets_aggregated
				: ((buffer.QueueSize() < node_params.max_num_packets_aggregated)
				   ? buffer.QueueSize() : node_params.max_num_packets_aggregated);
			_lnpa = FindMaximumPacketsAggregated(_lnpa, node_params.frame_length, _bs);
			if (_lnpa > 0) {
				double _req_data = 0.0, _dmy1 = 0.0, _dmy2 = 0.0, _dmy3 = 0.0;
				ComputeFramesDuration(&_dmy1, &_dmy2, &_req_data, &_dmy3,
					current_right_channel - current_left_channel + 1,
					_mod, _lnpa, node_params.frame_length, (int)_bs);
				icr_notification.tx_info.mapc_allocated_data_duration = _req_data;
			} else {
				icr_notification.tx_info.mapc_allocated_data_duration = 0.0;
			}
		} else {
			icr_notification.tx_info.mapc_allocated_data_duration = 0.0;
		}
	}

	sr_state.flag_change_in_tx_power = FALSE;

	// Only the AP targeted by the ICF answers (mapc_target_ap_id), so its ICR always
	// follows the ICF after SIFS: the coordinator's ICR timeout allows no later answer.
	// (A position-based stagger, SIFS + pos * (ICR + SIFS), is only needed if several
	// APs answer the same ICF.)
	double sifs_delay = SIFS;
	time_to_trigger = SimTime() + sifs_delay;
	trigger_SIFS.Set(FixTimeOffset(time_to_trigger, 13, 12));

	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s ICF done, sending ICR after %.9f s (stagger pos %d)\n",
		SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3,
		sifs_delay, mapc_peer_position);
}

/**
 * HandleFinishTX_StateRxIcr: coordinator collects ICRs and proceeds when all received
 */
void Node :: HandleFinishTX_StateRxIcr(const Notification &notification) {
	if (notification.packet_type != PACKET_TYPE_ICR
			|| notification.destination_id != node_params.node_id) return;

	++mapc_icr_received_count;
	++node_stats.num_icr_rx;
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s ICR received from N%d (%d/%d) has_data=%d ac=%d\n",
		SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3,
		notification.source_id, mapc_icr_received_count, num_coordinated_aps,
		notification.mapc_has_data, notification.mapc_traffic_type);

	// Co-TDMA targets exactly one peer per TXOP — proceed immediately after the first ICR
	trigger_CTS_timeout.Cancel();
	mapc_icr_received_count = 0;
	mapc_peer_has_data = notification.mapc_has_data;
	mapc_peer_traffic_type = notification.mapc_traffic_type;
	// Save coordinated AP's requested duration for TXOP negotiation in ProceedAfterIcr
	mapc_icr_requested_duration = notification.tx_info.mapc_allocated_data_duration;
	// The TF (Co-BF/Co-SR) or the coordinator's DATA (Co-TDMA, Co-SR fallback, solo)
	// follows the ICR after SIFS. (After an ICR timeout, ProceedAfterIcr is called
	// without it: the medium has already been idle for longer than SIFS.)
	mapc_sifs_start = TRUE;
	ProceedAfterIcr();
}

/**
 * CoSRRate: link rate for the two-link Co-SR interference channel, treating interference as noise
 */
static double CoSRRate(double h_own, double p_own, double h_cross, double p_cross) {
	double n0_pW = ConvertPower(DBM_TO_PW, NOISE_LEVEL_DBM);
	double sinr = (h_own * p_own) / (n0_pW + h_cross * p_cross);
	return log(1.0 + sinr);
}

/**
 * CoSRPFObjective: ln(R_A) + ln(R_B)
 */
static double CoSRPFObjective(double h_AA, double h_AB, double h_BA, double h_BB,
		double p_a, double p_b) {
	double r_a = CoSRRate(h_AA, p_a, h_BA, p_b);
	double r_b = CoSRRate(h_BB, p_b, h_AB, p_a);
	if (r_a <= 0.0 || r_b <= 0.0) return -1e18;
	return log(r_a) + log(r_b);
}

/**
 * CoSREdgeFeasibleRange: on the edge where the AP indicated by fixed_is_a is held at
 * p_max_pW, both APs must still clear the shared capture-effect SINR target gamma (linear) for their own link to be decodable. 
 * This bounds the free AP's power to [floor, ceil]:
 *   floor: the free AP's own SINR >= gamma
 *   ceil : the fixed AP's SINR (which the free AP interferes with) >= gamma
 * Returns 0 (infeasible, empty interval) or 1 (feasible) and writes [*lo,*hi].
 */
static int CoSREdgeFeasibleRange(double h_AA, double h_AB, double h_BA, double h_BB,
		double p_max_pW, double gamma, int fixed_is_a, double *lo, double *hi) {
	double n0_pW = ConvertPower(DBM_TO_PW, NOISE_LEVEL_DBM);
	double gamma_margin = gamma * ConvertPower(DB_TO_LINEAR, COSR_FEASIBILITY_MARGIN_DB);
	double floor_v, ceil_v;
	if (fixed_is_a) {
		/* free = P_B */
		floor_v = gamma_margin * (n0_pW + h_AB * p_max_pW) / h_BB;
		ceil_v  = (h_AA * p_max_pW / gamma_margin - n0_pW) / h_BA;
	} else {
		/* free = P_A */
		floor_v = gamma_margin * (n0_pW + h_BA * p_max_pW) / h_AA;
		ceil_v  = (h_BB * p_max_pW / gamma_margin - n0_pW) / h_AB;
	}
	*lo = (floor_v > 1e-9) ? floor_v : 1e-9;
	*hi = (ceil_v < p_max_pW) ? ceil_v : p_max_pW;
	return (*hi >= *lo) ? 1 : 0;
}

/**
 * CoSRTernarySearch: maximize the PF objective along one edge of the box, with the AP
 * indicated by fixed_is_a held at p_max_pW and the other varied in [lo,hi] (the
 * capture-effect-feasible sub-range from CoSREdgeFeasibleRange, a subset of
 * (0,Pmax]). Each edge is unimodal (one rate strictly decreasing, the other strictly
 * increasing in the free variable), so ternary search converges to the edge optimum
 * in a handful of iterations.
 */
static double CoSRTernarySearch(double h_AA, double h_AB, double h_BA, double h_BB,
		double p_max_pW, double lo, double hi, int fixed_is_a, double *out_obj) {
	for (int it = 0; it < 40; ++it) {
		double m1 = lo + (hi - lo) / 3.0;
		double m2 = hi - (hi - lo) / 3.0;
		double obj1 = fixed_is_a ? CoSRPFObjective(h_AA, h_AB, h_BA, h_BB, p_max_pW, m1)
		                         : CoSRPFObjective(h_AA, h_AB, h_BA, h_BB, m1, p_max_pW);
		double obj2 = fixed_is_a ? CoSRPFObjective(h_AA, h_AB, h_BA, h_BB, p_max_pW, m2)
		                         : CoSRPFObjective(h_AA, h_AB, h_BA, h_BB, m2, p_max_pW);
		if (obj1 < obj2) lo = m1; else hi = m2;
	}
	double x = (lo + hi) / 2.0;
	*out_obj = fixed_is_a ? CoSRPFObjective(h_AA, h_AB, h_BA, h_BB, p_max_pW, x)
	                      : CoSRPFObjective(h_AA, h_AB, h_BA, h_BB, x, p_max_pW);
	return x;
}

/**
 * CoSRDiscreteRateProxy: real MCS/rate lookup, with the same RSSI -> MCS table as
 * SelectMCSResponse (SelectMcsFromRssi) and Mcs_array
 */
static double CoSRDiscreteRateProxy(double pw_received_pW, int num_channels_ix) {
	int mcs = SelectMcsFromRssi(ConvertPower(PW_TO_DBM, pw_received_pW), num_channels_ix);
	return Mcs_array::modulation_bits[mcs - 1] * Mcs_array::coding_rates[mcs - 1];
}

/**
 * ComputeCoSRTxPowers: compute TX power limits for the Co-SR simultaneous DATA phase.
 *
 * @return 1 if a feasible simultaneous allocation was found (coordinator_pW, peer_pW
 *         are valid), 0 if infeasible (caller should fall back to time-sharing).
 *         COSR_POLICY_STATIC always returns 1 (legacy: no feasibility check, matches
 *         pre-existing behavior exactly).
 */
int Node :: ComputeCoSRTxPowers(double &coordinator_pW, double &peer_pW) {
	int group_idx = mapc_active_group_idx;
	int policy = wlan.mapc_cosr_policy[group_idx];

	if (policy == COSR_POLICY_STATIC) {
		double limit_pW = ConvertPower(DBM_TO_PW, wlan.mapc_sr_tx_power_dbm[group_idx]);
		peer_pW = limit_pW;
#if COSR_POWER_LIMIT_PEER_ONLY == 0
		coordinator_pW = limit_pW;
#endif
		return 1;
	}

	/* Selfish/Continuous/Discrete all need the topology-derived channel gains. */
	double p_max_pW = ConvertPower(DBM_TO_PW, wlan.mapc_sr_tx_power_dbm[group_idx]);
	double gamma    = node_params.capture_effect;

	int own_sta_id  = wlan.list_sta_id[0];
	int peer_ap_id  = wlan.mapc_peer_ap_ids[group_idx][0];
	int peer_sta_id = all_node_first_sta_id[peer_ap_id];

	double d_AA = distances_array[own_sta_id];
	double d_AB = distances_array[peer_sta_id];
	double d_BA = ComputeDistance(all_node_x[peer_ap_id], all_node_y[peer_ap_id], all_node_z[peer_ap_id],
		all_node_x[own_sta_id], all_node_y[own_sta_id], all_node_z[own_sta_id]);
	double d_BB = ComputeDistance(all_node_x[peer_ap_id], all_node_y[peer_ap_id], all_node_z[peer_ap_id],
		all_node_x[peer_sta_id], all_node_y[peer_sta_id], all_node_z[peer_sta_id]);

	const double REF_PW = 1.0;	// 1 pW reference tx power to sample the (tx-power-independent) channel gain
	double h_AA = ComputePowerReceived(d_AA, REF_PW, node_params.central_frequency, node_params.path_loss_model);
	double h_AB = ComputePowerReceived(d_AB, REF_PW, node_params.central_frequency, node_params.path_loss_model);
	double h_BA = ComputePowerReceived(d_BA, REF_PW, node_params.central_frequency, node_params.path_loss_model);
	double h_BB = ComputePowerReceived(d_BB, REF_PW, node_params.central_frequency, node_params.path_loss_model);

	double lo1, hi1;
	int edge1_feasible = CoSREdgeFeasibleRange(h_AA, h_AB, h_BA, h_BB, p_max_pW, gamma, 1, &lo1, &hi1);

	if (policy == COSR_POLICY_SELFISH) {
		/* Only the coordinator-fixed edge is ever considered -- no comparison against
		 * the mirrored (peer-fixed) assignment. See Method 1 / Eq. donor. */
		if (!edge1_feasible) return 0;
		coordinator_pW = p_max_pW;
		peer_pW        = hi1;
		return 1;
	}

	double lo2, hi2;
	int edge2_feasible = CoSREdgeFeasibleRange(h_AA, h_AB, h_BA, h_BB, p_max_pW, gamma, 0, &lo2, &hi2);

	if (!edge1_feasible && !edge2_feasible) return 0;

	double obj_a_fixed = -1e18, obj_b_fixed = -1e18;
	double p_b_when_a_fixed = 0.0, p_a_when_b_fixed = 0.0;
	if (policy == COSR_POLICY_DISCRETE) {
		/* Discrete-rate-aware: within a feasible edge, an AP's achieved MCS/rate depends
		 * only on its OWN received power (SelectMCSResponse), not on the peer's
		 * interference -- decodability is already guaranteed by [lo,hi]. So the free
		 * AP's power should simply be pushed to the top of its feasible range (hi is
		 * already min(ceiling, p_max_pW) by construction); there is no interior
		 * trade-off left to search for within an edge, only the edge choice itself. */
		int channels_ix = (int) log2(node_params.max_channel_allowed - node_params.min_channel_allowed + 1);
		if (edge1_feasible) {
			p_b_when_a_fixed = hi1;
			double rate_a = CoSRDiscreteRateProxy(h_AA * p_max_pW, channels_ix);
			double rate_b = CoSRDiscreteRateProxy(h_BB * p_b_when_a_fixed, channels_ix);
			obj_a_fixed = log(rate_a) + log(rate_b);
		}
		if (edge2_feasible) {
			p_a_when_b_fixed = hi2;
			double rate_a = CoSRDiscreteRateProxy(h_AA * p_a_when_b_fixed, channels_ix);
			double rate_b = CoSRDiscreteRateProxy(h_BB * p_max_pW, channels_ix);
			obj_b_fixed = log(rate_a) + log(rate_b);
		}
	} else { /* COSR_POLICY_CONTINUOUS */
		if (edge1_feasible)
			p_b_when_a_fixed = CoSRTernarySearch(h_AA, h_AB, h_BA, h_BB, p_max_pW, lo1, hi1, 1, &obj_a_fixed);
		if (edge2_feasible)
			p_a_when_b_fixed = CoSRTernarySearch(h_AA, h_AB, h_BA, h_BB, p_max_pW, lo2, hi2, 0, &obj_b_fixed);
	}

	if (obj_a_fixed >= obj_b_fixed) {
		coordinator_pW = p_max_pW;
		peer_pW        = p_b_when_a_fixed;
	} else {
		coordinator_pW = p_a_when_b_fixed;
		peer_pW        = p_max_pW;
	}
	return 1;
}

/**
 * MapcTimeSharingTxop: TRUE if the current MAPC TXOP follows the time-sharing sequence
 * (Co-TDMA DATA/ACK + MU-RTS/TXS slot), i.e., a Co-TDMA group or a Co-SR TXOP that
 * fell back to time sharing because simultaneous transmission was infeasible.
 */
int Node :: MapcTimeSharingTxop() {
	return wlan.mapc_enabled
		&& (wlan.mapc_method_ids[mapc_active_group_idx] == CO_TDMA || mapc_time_sharing_round);
}

/**
 * ProceedAfterIcr: coordinator decides next action after all ICRs collected
 */
void Node :: ProceedAfterIcr() {
	// Co-SR: compute simultaneous-phase powers up front so infeasibility (neither
	// edge clears the shared capture-effect target within Pmax) can redirect this
	// TXOP to the time-sharing (Co-TDMA) path below instead of forcing a simultaneous
	// transmission guaranteed to drop a packet. The peer detects the fallback when
	// the coordinator's DATA arrives instead of the TF (HandleStartTX_StateWaitTf),
	// and waits for its MU-RTS/TXS slot.
	int mapc_time_sharing_fallback = FALSE;
	double cosr_coord_pW = current_tx_power;
	double cosr_peer_pW  = current_tx_power;
	if (wlan.mapc_method_ids[mapc_active_group_idx] == CO_SR && mapc_peer_has_data) {
		if (!ComputeCoSRTxPowers(cosr_coord_pW, cosr_peer_pW)) {
			mapc_time_sharing_fallback = TRUE;
			mapc_time_sharing_round = TRUE;
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s Co-SR infeasible (capture-effect targets unreachable "
				"within Pmax); falling back to time-sharing this TXOP\n",
				SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL2);
		}
	}

	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s All ICRs collected. Proceeding with %s\n",
		SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL2,
		(wlan.mapc_method_ids[mapc_active_group_idx] == CO_TDMA || mapc_time_sharing_fallback)
			? "Co-TDMA DATA" : "Co-BF/SR TF");

	if (wlan.mapc_method_ids[mapc_active_group_idx] == CO_TDMA || mapc_time_sharing_fallback) {
		// Coordinator sends its own DATA first (2-way: DATA/ACK)
		exchange_sequence = IEEE_802_11_NO_RTS_CTS;
		SelectDestination();
		// Apply STA BW cap for coordinator DATA (ICF used full BSS BW; DATA is unicast).
		{
			int eff_min = node_params.min_channel_allowed;
			int eff_max = node_params.max_channel_allowed;
			if (current_destination_id >= 0) {
				int sta_min_ch, sta_max_ch;
				wlan.GetStaChannelBounds(current_destination_id, &sta_min_ch, &sta_max_ch);
				if (sta_min_ch >= 0 && sta_min_ch > eff_min) eff_min = sta_min_ch;
				if (sta_max_ch >= 0 && sta_max_ch < eff_max) eff_max = sta_max_ch;
			}
			GetChannelOccupancyByCCA(node_params.current_primary_channel, node_params.pifs_activated,
				channels_free, eff_min, eff_max,
				&channel_power, current_pd, timestamp_channel_becomes_free, SimTime(), PIFS);
			GetTxChannels(channels_for_tx, node_params.current_dcb_policy, channels_free,
				eff_min, eff_max, node_params.current_primary_channel,
				NUM_CHANNELS_KOMONDOR, &channel_power, channel_aggregation_cca_model, NULL);
		}
		// No packets were ACKed during the ICF/ICR exchange; reset so
		// PrepareNewTransmission does not attempt to delete from the empty buffer
		limited_num_packets_aggregated = 0;
		// Compute per-AP data duration based on TXOP split method (mapc_txop_splits,
		// set per group from the mapc config CSV's ExtraParams "txop_split" key --
		// see GenerateMapcConfiByReadingInputFile in input_loader.h; defaults to
		// TXOP_SPLIT_EQUAL when unspecified).
		mapc_txop_peer_data_duration = 0.0;
		mapc_peer_rank_gap_exceeded = FALSE;
		if (wlan.mapc_txop_splits[mapc_active_group_idx] == TXOP_SPLIT_EQUAL) {
			int _rank_diff = mapc_peer_has_data
				? (GetAcPriorityRank(mapc_peer_traffic_type) - GetAcPriorityRank(current_traffic_type))
				: 1;
			int _will_share = mapc_peer_has_data && _rank_diff <= 0;
			if (mapc_peer_has_data && _rank_diff > 0) mapc_peer_rank_gap_exceeded = TRUE;
			int _n_active = 1 + (_will_share ? 1 : 0);
			mapc_txop_per_ap_data_duration = mapc_txop_data_budget / _n_active;
			if (_n_active > 1) {
				// See the overhead comment in the TXOP_SPLIT_REMAINDER branch below
				double exchange_overhead = 2.0 * rts_duration + 2.0 * cts_duration
					+ 2.0 * ack_duration + 5.0 * SIFS;
				double per_ap_txop_limit = (IEEE_AX_MAX_PPDU_DURATION - exchange_overhead) / (double) _n_active;
				if (per_ap_txop_limit < 0.0) per_ap_txop_limit = 0.0;
				if (mapc_txop_per_ap_data_duration > per_ap_txop_limit)
					mapc_txop_per_ap_data_duration = per_ap_txop_limit;
				mapc_txop_peer_data_duration = mapc_txop_per_ap_data_duration;
			}
			if (mapc_txop_per_ap_data_duration > IEEE_AX_MAX_PPDU_DURATION)
				mapc_txop_per_ap_data_duration = IEEE_AX_MAX_PPDU_DURATION;
		} else if (wlan.mapc_txop_splits[mapc_active_group_idx] == TXOP_SPLIT_REMAINDER) {
			int _will_share = FALSE;
			if (mapc_peer_has_data) {
				int _rank_diff = GetAcPriorityRank(mapc_peer_traffic_type)
					- GetAcPriorityRank(current_traffic_type);
				if (_rank_diff <= wlan.mapc_max_rank_gap[mapc_active_group_idx]) {
					_will_share = TRUE;
				} else {
					mapc_peer_rank_gap_exceeded = TRUE; // denied outright, no overhead paid
				}
			}
			double _own_txop_limit = ComputeTxopLimit(current_traffic_type, node_params.edca_param_set);
			double _ceiling = (_own_txop_limit > 0.0) ? _own_txop_limit : IEEE_AX_MAX_PPDU_DURATION;
			if (_ceiling > IEEE_AX_MAX_PPDU_DURATION) _ceiling = IEEE_AX_MAX_PPDU_DURATION;
			// Overhead when sharing (ICF+SIFS+ICR+ACK_A+SIFS+SIFS+MU-RTS+SIFS+CTS+ACK_B+SIFS+SIFS):
			//   = 2*rts_duration + 2*cts_duration + 2*ack_duration + 5*SIFS
			// When not sharing (no MU-RTS slot): just the coordinator's own DATA/ACK.
			if (_will_share) {
				double exchange_overhead = 2.0 * rts_duration + 2.0 * cts_duration
					+ 2.0 * ack_duration + 5.0 * SIFS;
				_ceiling -= exchange_overhead;
				if (_ceiling < 0.0) _ceiling = 0.0;
			}
			// Coordinator's own need is protected first, in full.
			mapc_txop_per_ap_data_duration = mapc_txop_data_budget;
			if (mapc_txop_per_ap_data_duration > _ceiling)
				mapc_txop_per_ap_data_duration = _ceiling;
			// Peer gets the ENTIRE remainder (not a fraction of it) -- it will
			// only use as much as it actually has buffered.
			if (_will_share) {
				mapc_txop_peer_data_duration = _ceiling - mapc_txop_per_ap_data_duration;
				if (mapc_txop_peer_data_duration < 0.0) mapc_txop_peer_data_duration = 0.0;
				double _peer_txop_limit = ComputeTxopLimit(mapc_peer_traffic_type, node_params.edca_param_set);	// peer is an AP like us: same parameter set
				if (_peer_txop_limit > 0.0 && mapc_txop_peer_data_duration > _peer_txop_limit)
					mapc_txop_peer_data_duration = _peer_txop_limit;
			}
			// Enforce IEEE 802.11ax per-PPDU duration limit
			if (mapc_txop_per_ap_data_duration > IEEE_AX_MAX_PPDU_DURATION)
				mapc_txop_per_ap_data_duration = IEEE_AX_MAX_PPDU_DURATION;
		}
		// Track TXOP sharing durations (Co-TDMA)
		node_stats.total_mapc_data_duration_own += mapc_txop_per_ap_data_duration;
		if (mapc_peer_has_data)
			node_stats.total_mapc_data_duration_shared += mapc_txop_peer_data_duration;
		PrepareNewTransmission();
	} else {
		// Co-BF / Co-SR
		if (!mapc_peer_has_data) {
			// Peer has no data: skip TF, coordinator transmits DATA alone
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s ICR: peer N%d has no data; skipping TF, transmitting solo\n",
				SimTime(), node_params.node_id, node_state, LOG_F04, LOG_LVL3,
				mapc_selected_peer_id);
			exchange_sequence = IEEE_802_11_NO_RTS_CTS;
			SelectDestination();
			// Apply STA BW cap for coordinator solo DATA (ICF used full BSS BW; DATA is unicast).
			{
				int eff_min = node_params.min_channel_allowed;
				int eff_max = node_params.max_channel_allowed;
				if (current_destination_id >= 0) {
					int sta_min_ch, sta_max_ch;
					wlan.GetStaChannelBounds(current_destination_id, &sta_min_ch, &sta_max_ch);
					if (sta_min_ch >= 0 && sta_min_ch > eff_min) eff_min = sta_min_ch;
					if (sta_max_ch >= 0 && sta_max_ch < eff_max) eff_max = sta_max_ch;
				}
				GetChannelOccupancyByCCA(node_params.current_primary_channel, node_params.pifs_activated,
					channels_free, eff_min, eff_max,
					&channel_power, current_pd, timestamp_channel_becomes_free, SimTime(), PIFS);
				GetTxChannels(channels_for_tx, node_params.current_dcb_policy, channels_free,
					eff_min, eff_max, node_params.current_primary_channel,
					NUM_CHANNELS_KOMONDOR, &channel_power, channel_aggregation_cca_model, NULL);
			}
			limited_num_packets_aggregated = 0;
			mapc_txop_per_ap_data_duration = 0.0;
			node_stats.total_mapc_data_duration_own += data_duration;
			PrepareNewTransmission();
		} else {
			// Peer has data: send TF to trigger simultaneous DATA

			// Co-SR only: power limits already computed above (feasibility-gated)
			if (wlan.mapc_method_ids[mapc_active_group_idx] == CO_SR) {
				sr_state.current_tx_power_sr = cosr_coord_pW;
				sr_state.mapc_cosr_active    = TRUE;
				for (int n = 0; n < wlan.num_stas; ++n) change_modulation_flag[n] = TRUE;
			}

			// Negotiate aligned TXOP duration: max(coordinator's need, peer's request), capped by MAX_PPDU
			double mapc_agreed_data_duration = (mapc_icr_requested_duration > data_duration)
				? mapc_icr_requested_duration : data_duration;
			if (mapc_agreed_data_duration > IEEE_AX_MAX_PPDU_DURATION)
				mapc_agreed_data_duration = IEEE_AX_MAX_PPDU_DURATION;
			// Both coordinator and coordinated AP will cap/pad to this agreed duration
			mapc_txop_per_ap_data_duration = mapc_agreed_data_duration;

			node_state = STATE_TX_TF;
			++node_stats.num_tf_tx;
			node_stats.total_mapc_data_duration_own    += data_duration;
			node_stats.total_mapc_data_duration_shared += data_duration;
			current_tx_duration = rts_duration;

			// NAV of the rest of the round, from the TF start (current_nav_time still held
			// the ICF's NAV, which counts from the ICF start)
			current_nav_time = ComputeNavTime(STATE_TX_TF, rts_duration, cts_duration,
				mapc_agreed_data_duration, ack_duration, SIFS);
			current_nav_time = FixTimeOffset(current_nav_time, 13, 12);

			// TF is a control frame; data buffer is managed at DATA preparation phase
			tf_notification = GenerateNotification(PACKET_TYPE_TF, NODE_ID_MAPC_BROADCAST,
				last_packet_generated_id, limited_num_packets_aggregated,
				SimTime(), current_tx_duration);
			tf_notification.mapc_group_id                       = wlan.mapc_group_ids[mapc_active_group_idx];
			tf_notification.tx_info.mapc_sr_peer_tx_power       = cosr_peer_pW;
			// Carry agreed TXOP duration so both APs align start and end
			tf_notification.tx_info.mapc_allocated_data_duration = mapc_agreed_data_duration;

			sr_state.flag_change_in_tx_power = FALSE;
			time_rand_value = 0;	// no tie-breaking offset (the TF is sent SIFS after the ICR, if mapc_sifs_start)
			ScheduleTransmission(PACKET_TYPE_TF);
		}
	}
}

/**
 * HandleFinishTX_StateRxMuRts: coordinated AP (Co-TDMA) received MU-RTS/TXS. It answers
 * with a CTS (PACKET_TYPE_CTS_MAPC) after SIFS, if the medium is idle (same CCA check as
 * the CTS after an RTS); the DATA of its slot follows the CTS after SIFS (StartTxsSlotData).
 * If the medium is busy, no CTS is sent: the coordinator times out and keeps the TXOP.
 */
void Node :: HandleFinishTX_StateRxMuRts(const Notification &notification) {
	if (notification.packet_type != PACKET_TYPE_MU_RTS_TXS
			|| notification.destination_id != node_params.node_id) return;

	// Apply per-AP duration allocation from coordinator's MU-RTS
	mapc_txop_per_ap_data_duration = notification.tx_info.mapc_allocated_data_duration;
	if (mapc_txop_per_ap_data_duration > IEEE_AX_MAX_PPDU_DURATION)
		mapc_txop_per_ap_data_duration = IEEE_AX_MAX_PPDU_DURATION;
	++node_stats.num_mu_rts_rx;
	node_stats.total_mapc_data_duration_allocated += mapc_txop_per_ap_data_duration;

	// CCA check on the MU-RTS channels before answering (as RTS -> CTS)
	current_left_channel  = notification.left_channel;
	current_right_channel = notification.right_channel;
	GetChannelOccupancyByCCA(node_params.current_primary_channel, node_params.pifs_activated,
		channels_free, current_left_channel, current_right_channel,
		&channel_power, current_pd, timestamp_channel_becomes_free, SimTime(), PIFS);
	int resp_punctured_bitmap = 0;	// Preamble puncturing: channels punctured in this response
	GetTxChannels(channels_for_tx, node_params.current_dcb_policy, channels_free,
		current_left_channel, current_right_channel, node_params.current_primary_channel,
		NUM_CHANNELS_KOMONDOR, &channel_power, channel_aggregation_cca_model, &resp_punctured_bitmap);
	if (channels_for_tx[0] == TX_NOT_POSSIBLE) {
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s MU-RTS/TXS done, but the medium is busy: no CTS\n",
			SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3);
		RestartNode(TRUE);
		return;
	}
	GetTxRangeWithPuncturing(channels_for_tx, resp_punctured_bitmap,
		&current_left_channel, &current_right_channel);

	current_destination_id = notification.source_id;
	node_state             = STATE_TX_CTS_MAPC;
	current_tx_duration    = cts_duration;
	// Like every nav_time, counted from the CTS's own start: CTS + SIFS + DATA + SIFS + ACK
	current_nav_time = cts_duration + SIFS + mapc_txop_per_ap_data_duration + SIFS + ack_duration;
	cts_mapc_notification = GenerateNotification(PACKET_TYPE_CTS_MAPC, notification.source_id,
		notification.packet_id, notification.tx_info.num_packets_aggregated,
		notification.timestamp_generated, current_tx_duration);
	cts_mapc_notification.mapc_group_id = notification.mapc_group_id;
	cts_mapc_notification.tx_duration   = current_tx_duration;
	++node_stats.num_cts_mapc_tx;

	time_to_trigger = SimTime() + SIFS;
	trigger_SIFS.Set(FixTimeOffset(time_to_trigger, 13, 12));
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s MU-RTS/TXS done (slot of %.9f s), sending CTS to N%d after SIFS\n",
		SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3,
		mapc_txop_per_ap_data_duration, current_destination_id);
}

/**
 * StartTxsSlotData: coordinated AP (Co-TDMA) starts the DATA of its shared slot, SIFS
 * after the CTS that answered the MU-RTS/TXS.
 */
void Node :: StartTxsSlotData() {
	// Coordinated AP uses 2-way DATA/ACK for its TDMA slot
	exchange_sequence = IEEE_802_11_NO_RTS_CTS;
	SelectDestination();
	// Cap channel range to the destination STA's declared bandwidth.
	{
		int eff_min = node_params.min_channel_allowed;
		int eff_max = node_params.max_channel_allowed;
		if (current_destination_id >= 0) {
			int sta_min_ch, sta_max_ch;
			wlan.GetStaChannelBounds(current_destination_id, &sta_min_ch, &sta_max_ch);
			if (sta_min_ch >= 0 && sta_min_ch > eff_min) eff_min = sta_min_ch;
			if (sta_max_ch >= 0 && sta_max_ch < eff_max) eff_max = sta_max_ch;
		}
		// Use DCB to determine the channel range, mirroring the coordinator's EndBackoff path.
		GetChannelOccupancyByCCA(node_params.current_primary_channel, node_params.pifs_activated,
			channels_free, eff_min, eff_max,
			&channel_power, current_pd, timestamp_channel_becomes_free, SimTime(), PIFS);
		GetTxChannels(channels_for_tx, node_params.current_dcb_policy, channels_free,
			eff_min, eff_max, node_params.current_primary_channel,
			NUM_CHANNELS_KOMONDOR, &channel_power, channel_aggregation_cca_model, NULL);
	}
	if (channels_for_tx[0] == TX_NOT_POSSIBLE) {
		RestartNode(TRUE);
		return;
	}
	{
		int ix_dest (current_destination_id - wlan.list_sta_id[0]);
		if (change_modulation_flag[ix_dest]) {
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s MU-RTS: first TDMA slot, requesting MCS for N%d\n",
				SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3,
				current_destination_id);
			RequestMCS();
		}
	}
	mapc_sifs_start = TRUE;		// DATA follows the CTS after SIFS
	PrepareNewTransmission();
}

/**
 * HandleFinishTX_StateRxCtsMapc: coordinator (Co-TDMA) received the CTS answering its
 * MU-RTS/TXS: the slot now belongs to the coordinated AP.
 */
void Node :: HandleFinishTX_StateRxCtsMapc(const Notification &notification) {
	if (notification.packet_type != PACKET_TYPE_CTS_MAPC
			|| notification.destination_id != node_params.node_id
			|| notification.source_id != incoming_notification.source_id) return;
	++node_stats.num_cts_mapc_rx;
	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s CTS received from N%d: TXOP shared. Advancing round-robin and restarting.\n",
		SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL2, notification.source_id);
	++mapc_current_peer_idx;
	RestartNode(FALSE);
}

/**
 * HandleFinishTX_StateRxTf: coordinated AP (Co-BF/Co-SR) received TF, starts simultaneous DATA
 */
void Node :: HandleFinishTX_StateRxTf(const Notification &notification) {
	if (notification.packet_type != PACKET_TYPE_TF
			|| notification.mapc_group_id != wlan.mapc_group_ids[mapc_active_group_idx]) return;

	LOGS(node_params.save_node_logs, node_logger.file,
		"%.15f;N%d;S%d;%s;%s TF done, starting simultaneous DATA transmission\n",
		SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3);

	// Coordinated AP transmits DATA simultaneously with coordinator
	exchange_sequence = IEEE_802_11_NO_RTS_CTS;
	SelectDestination();
	// Cap channel range to the destination STA's declared bandwidth.
	{
		int eff_min = node_params.min_channel_allowed;
		int eff_max = node_params.max_channel_allowed;
		if (current_destination_id >= 0) {
			int sta_min_ch, sta_max_ch;
			wlan.GetStaChannelBounds(current_destination_id, &sta_min_ch, &sta_max_ch);
			if (sta_min_ch >= 0 && sta_min_ch > eff_min) eff_min = sta_min_ch;
			if (sta_max_ch >= 0 && sta_max_ch < eff_max) eff_max = sta_max_ch;
		}
		// Use DCB to determine the channel range, mirroring the coordinator's EndBackoff path.
		GetChannelOccupancyByCCA(node_params.current_primary_channel, node_params.pifs_activated,
			channels_free, eff_min, eff_max,
			&channel_power, current_pd, timestamp_channel_becomes_free, SimTime(), PIFS);
		GetTxChannels(channels_for_tx, node_params.current_dcb_policy, channels_free,
			eff_min, eff_max, node_params.current_primary_channel,
			NUM_CHANNELS_KOMONDOR, &channel_power, channel_aggregation_cca_model, NULL);
	}
	if (channels_for_tx[0] == TX_NOT_POSSIBLE) {
		RestartNode(TRUE);
		return;
	}
	// Co-SR: apply the TX power limit assigned by the coordinator in the TF
	limited_num_packets_aggregated = 0;   // recomputed by PrepareNewTransmission below
	if (wlan.mapc_method_ids[mapc_active_group_idx] == CO_SR) {
		sr_state.current_tx_power_sr = notification.tx_info.mapc_sr_peer_tx_power;
		sr_state.mapc_cosr_active    = TRUE;
		for (int n = 0; n < wlan.num_stas; ++n) change_modulation_flag[n] = TRUE;
	}
	{
		int ix_dest (current_destination_id - wlan.list_sta_id[0]);
		if (change_modulation_flag[ix_dest]) {
			LOGS(node_params.save_node_logs, node_logger.file,
				"%.15f;N%d;S%d;%s;%s TF: first slot, requesting MCS for N%d\n",
				SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3,
				current_destination_id);
			RequestMCS();
		}
	}
	// Apply the coordinator's data_duration as the TXOP slot for this AP.
	// PrepareNewTransmission will cap packets (if over-budget) or pad data_duration
	// (if under-budget) so that both APs' DATA frames end at the same time.
	mapc_txop_per_ap_data_duration = notification.tx_info.mapc_allocated_data_duration;
	if (mapc_txop_per_ap_data_duration > IEEE_AX_MAX_PPDU_DURATION)
		mapc_txop_per_ap_data_duration = IEEE_AX_MAX_PPDU_DURATION;
	++node_stats.num_tf_rx;
	node_stats.total_mapc_data_duration_allocated += mapc_txop_per_ap_data_duration;
	mapc_sifs_start = TRUE;		// DATA follows the TF after SIFS, simultaneously with the coordinator
	PrepareNewTransmission();
}

/**
 * HandleFinishTX_StateWaitAckTf: handles ACK TF reception for STAs.
 */
void Node :: HandleFinishTX_StateWaitAckTf(const Notification &notification) {
	if (notification.packet_type != PACKET_TYPE_ACK_TF
			|| wlan.FindMapcGroupIdx(notification.mapc_group_id) < 0) return;
	// Ignore an ACK TF from an AP other than our own (the other WLAN's coordinator or
	// coordinated AP, sequentially triggering its own STA, not us).
	if (notification.source_id != wlan.ap_id) return;

	trigger_DATA_timeout.Cancel();

	if (node_params.node_type == NODE_TYPE_AP) {
		// Fallback: an AP should no longer reach STATE_WAIT_ACK_TF under the
		// sequential ACK flow, but keep prior behavior in case it ever does.
		time_to_trigger = SimTime() + SIFS + TIME_OUT_EXTRA_TIME;
		trigger_ACK_timeout.Set(FixTimeOffset(time_to_trigger, 13, 12));
		node_state = STATE_WAIT_ACK;
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s ACK TF received. Waiting for ACK from own STA (N%d).\n",
			SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3, current_destination_id);
	} else if (mapc_pending_ack_valid) {
		// STA: own AP's ACK TF received -- send ACK to own AP after SIFS
		node_state = STATE_TX_ACK;
		time_to_trigger = SimTime() + SIFS;
		trigger_SIFS.Set(FixTimeOffset(time_to_trigger, 13, 12));
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s ACK TF received. Sending ACK to N%d after SIFS.\n",
			SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3, current_destination_id);
	} else {
		// Should not normally be reachable, kept as a fallback.
		LOGS(node_params.save_node_logs, node_logger.file,
			"%.15f;N%d;S%d;%s;%s ACK TF received but no valid pending reception for this TXOP "
			"(already lost/restarted). Ignoring and restarting.\n",
			SimTime(), node_params.node_id, node_state, LOG_E14, LOG_LVL3);
		RestartNode(FALSE);
	}
}

#endif /* NODE_PACKET_METHODS_H */
