/* Kom8ndor IEEE 802.11bn Simulator
 *
 * Copyright (c) 2026, Universitat Pompeu Fabra.
 * GNU GENERAL PUBLIC LICENSE
 * Version 3, 29 June 2007
 */

/**
 * mcs_methods.h: PHY-layer MCS selection helpers.
 *
 * Free functions:
 *   - SelectMcsFromRssi  — maps received power (dBm) to MCS for one channel width
 *   - SelectMCSResponse  — maps received power (pW) to MCS for 1/2/4/8 channels
 *   - ComputeEbToNoise   — computes Eb/N0 from SINR (currently unused)
 *
 * Dependencies: list_of_macros.h (MODULATION_* constants, ConvertPower,
 *               NUM_OPTIONS_CHANNEL_LENGTH, PW_TO_DBM).
 */

#ifndef MCS_METHODS_H
#define MCS_METHODS_H

/**
 * Select the MCS for one channel width from the received power. Single RSSI -> MCS table
 * of the simulator: SelectMCSResponse and the Co-SR rate proxy (CoSRDiscreteRateProxy)
 * both use it, so that they never diverge.
 * @param "pw_rx_dbm" [type double]: received power of interest (dBm)
 * @param "ch_num_ix" [type int]: channel width index (0 = 20 MHz, 1 = 40 MHz, ...)
 * @return MODULATION_* value
 */
int SelectMcsFromRssi(double pw_rx_dbm, int ch_num_ix) {

	// Minimum sensitivity per MCS (dBm, 20 MHz, IEEE 802.11bn UHR-MCS table). For wider
	// bandwidths add ch_num_ix*3 dB to each threshold. The MODULATION_* values are the
	// simulator's own indices (sorted by rate), not the UHR-MCS numbers (in brackets).
	// BPSK-DCM (UHR-MCS 15, -82 dBm) is not modelled: it has the same sensitivity as
	// UHR-MCS 0 at half its rate, so an RSSI-based selection would never pick it.
	static const int N_THRESHOLDS = 17;
	static const double MCS_THRESHOLDS[N_THRESHOLDS] = {
		-79, -78, -77, -74, -71, -70, -69, -66, -65, -64, -60, -59, -57, -54, -52, -49, -46
	};
	static const int MCS_VALUES[N_THRESHOLDS + 1] = {
		MODULATION_BPSK_1_2,    // [0]  <  -79 (sensitivity -82)
		MODULATION_QPSK_1_2,    // [1]  >= -79, < -78
		MODULATION_QPSK_2_3,	// [17] >= -78, < -77
		MODULATION_QPSK_3_4,    // [2]  >= -77, < -74
		MODULATION_16QAM_1_2,   // [3]  >= -74, < -71
		MODULATION_16QAM_2_3,   // [19] >= -71, < -70
		MODULATION_16QAM_3_4,   // [4]  >= -70, < -69
		MODULATION_16QAM_5_6,   // [20] >= -69, < -66
		MODULATION_64QAM_2_3,   // [5]  >= -66, < -65
		MODULATION_64QAM_3_4,   // [6]  >= -65, < -64
		MODULATION_64QAM_5_6,   // [7]  >= -64, < -60
		MODULATION_256QAM_2_3,  // [23] >= -60, < -59
		MODULATION_256QAM_3_4,  // [8]  >= -59, < -57
		MODULATION_256QAM_5_6,  // [9]  >= -57, < -54
		MODULATION_1024QAM_3_4, // [10] >= -54, < -52
		MODULATION_1024QAM_5_6, // [11] >= -52, < -49
		MODULATION_4096QAM_3_4, // [12] >= -49, < -46
		MODULATION_4096QAM_5_6  // [13] >= -46
	};

	double offset = ch_num_ix * 3.0;
	int ix;
	for (ix = 0; ix < N_THRESHOLDS; ++ix) {
		if (pw_rx_dbm < MCS_THRESHOLDS[ix] + offset) break;
	}
	return MCS_VALUES[ix];
}

/**
 * Select the proper MCS per each number of channels based on the power received from transmitter
 * @param "mcs_response" [type int*]: array to fill with MCS for 1/2/4/8 channels
 * @param "power_rx_interest" [type double]: received power of interest (pW)
 */
void SelectMCSResponse(int *mcs_response, double power_rx_interest) {
	double pw_rx_dbm = ConvertPower(PW_TO_DBM, power_rx_interest);
	for (int ch_num_ix = 0; ch_num_ix < NUM_OPTIONS_CHANNEL_LENGTH; ++ch_num_ix) {	// For 20, 40, 80, 160, 320 MHz channels
		mcs_response[ch_num_ix] = SelectMcsFromRssi(pw_rx_dbm, ch_num_ix);
	}
}

/**
 * Compute Eb/N0 (energy-per-bit to noise spectral density ratio).
 * @param "sinr" [type double]: SINR received (linear)
 * @param "bit_rate" [type double]: bit rate (bps)
 * @param "bandwidth" [type int]: channel bandwidth (Hz)
 * @param "modulation_type" [type int]: number of modulation symbols
 * @return Eb/N0 in linear
 * NOTE: currently unused.
 */
double ComputeEbToNoise(double sinr, double bit_rate, int bandwidth, int modulation_type){
	double Es_to_N0 (sinr * (bit_rate / bandwidth));
	double Eb_to_N0 (Es_to_N0 * log2(modulation_type));
	return Eb_to_N0;
}

#endif /* MCS_METHODS_H */
