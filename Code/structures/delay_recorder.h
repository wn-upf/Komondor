/* Kom8ndor IEEE 802.11bn Simulator
 *
 * Copyright (c) 2026, Universitat Pompeu Fabra.
 * GNU GENERAL PUBLIC LICENSE, Version 3, 29 June 2007
 *
 * delay_recorder.h: per-node end-to-end delay distribution (packet generation
 * -> ACK), recorded at exactly the same points as node_stats.sum_delays.
 *
 *  - Always on: a log-binned histogram (DELAY_HIST_MIN_S .. 10^DECADES x MIN,
 *    DELAY_HIST_BINS_PER_DECADE bins/decade, plus under/overflow bins) gives
 *    percentiles with <= ~1.2% relative error (half a bin), with O(1) memory.
 *  - Optional (--delay-hist <file>): one CSV row per transmitting node with the
 *    raw bin counts, for exact re-aggregation across nodes/seeds offline.
 *  - Optional (--delay-trace <dir>): one CSV per transmitting node with every
 *    delivered packet's generation time and delay (for task-level analysis).
 *
 * Purely observational: draws no random numbers and schedules no events, so
 * enabling it never changes simulation results.
 */

#ifndef DELAY_RECORDER_H
#define DELAY_RECORDER_H

#include <stdio.h>
#include <math.h>
#include <string>

#define DELAY_HIST_MIN_S			1e-6	///> Lower edge of the first regular bin [s] (1 us)
#define DELAY_HIST_DECADES			8		///> Regular bins span [1 us, 100 s)
#define DELAY_HIST_BINS_PER_DECADE	100		///> Bin width = 10^(1/100) ~ 2.33% (relative)
#define DELAY_HIST_NUM_REG_BINS		(DELAY_HIST_DECADES * DELAY_HIST_BINS_PER_DECADE)
#define DELAY_HIST_NUM_BINS			(DELAY_HIST_NUM_REG_BINS + 2)	///> [0]=underflow, [last]=overflow

// Run-level output settings, filled in by komondor_main from the CLI.
// Empty string = feature disabled.
static std::string g_delay_hist_file = "";
static std::string g_delay_trace_dir = "";

struct DelayRecorder {

	long long counts[DELAY_HIST_NUM_BINS];
	long long n;
	double sum;
	double max;
	FILE *trace;
	bool trace_failed;

	void Reset() {
		for (int i = 0; i < DELAY_HIST_NUM_BINS; ++i) counts[i] = 0;
		n = 0; sum = 0; max = 0;
		trace = NULL; trace_failed = false;
	}

	static int BinOf(double d) {
		if (d < DELAY_HIST_MIN_S) return 0;
		int b = 1 + (int) floor(log10(d / DELAY_HIST_MIN_S) * DELAY_HIST_BINS_PER_DECADE);
		if (b > DELAY_HIST_NUM_REG_BINS) return DELAY_HIST_NUM_BINS - 1;
		return b;
	}

	// Lower edge of regular bin b (1..NUM_REG_BINS) [s]
	static double BinLow(int b) {
		return DELAY_HIST_MIN_S * pow(10.0, (double)(b - 1) / DELAY_HIST_BINS_PER_DECADE);
	}

	void Add(double t_gen, double delay, const std::string &sim_code, const std::string &node_code) {
		++counts[BinOf(delay)];
		++n;
		sum += delay;
		if (delay > max) max = delay;
		if (!g_delay_trace_dir.empty() && !trace_failed) {
			if (trace == NULL) {
				std::string path = g_delay_trace_dir + "/trace_" + sim_code + "_" + node_code + ".csv";
				trace = fopen(path.c_str(), "w");
				if (trace == NULL) { trace_failed = true; printf("WARNING: cannot open delay trace %s\n", path.c_str()); return; }
				fprintf(trace, "t_gen_s,delay_s\n");
			}
			fprintf(trace, "%.9f,%.9f\n", t_gen, delay);
		}
	}

	// p in [0,1]. Returns the geometric midpoint of the bin holding the p-quantile
	// (clamped to the observed max). -1 if no samples.
	double Percentile(double p) const {
		if (n == 0) return -1;
		long long target = (long long) ceil(p * (double) n);
		if (target < 1) target = 1;
		long long cum = 0;
		for (int b = 0; b < DELAY_HIST_NUM_BINS; ++b) {
			cum += counts[b];
			if (cum >= target) {
				double v;
				if (b == 0) v = DELAY_HIST_MIN_S;
				else if (b == DELAY_HIST_NUM_BINS - 1) v = max;
				else v = sqrt(BinLow(b) * BinLow(b + 1));
				return (v > max) ? max : v;
			}
		}
		return max;
	}

	void CloseTrace() {
		if (trace != NULL) { fclose(trace); trace = NULL; }
	}

	// Append one row (raw bin counts) to the run-level histogram CSV.
	void WriteHistRow(const std::string &sim_code, const std::string &node_code, int node_id, int traffic_type) const {
		if (g_delay_hist_file.empty() || n == 0) return;
		FILE *f = fopen(g_delay_hist_file.c_str(), "a");
		if (f == NULL) { printf("WARNING: cannot open delay histogram file %s\n", g_delay_hist_file.c_str()); return; }
		fprintf(f, "%s;%s;%d;%d;%lld;%.12g;%.12g", sim_code.c_str(), node_code.c_str(), node_id, traffic_type, n, sum, max);
		for (int b = 0; b < DELAY_HIST_NUM_BINS; ++b) fprintf(f, ";%lld", counts[b]);
		fprintf(f, "\n");
		fclose(f);
	}
};

#endif
