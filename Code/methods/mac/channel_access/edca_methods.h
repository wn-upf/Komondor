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
 */

 /**
 * edca_methods.h: this file contains functions for EDCA
 */

#include <math.h>
#include <algorithm>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <string>

/* ---------------------------------------------------------------------------
 * Runtime EDCA parameter table: g_edca[edca_set][AC].
 *  - edca_set: EDCA_SET_STA (non-AP STA parameters, i.e. the EDCA Parameter Set
 *    advertised to STAs) or EDCA_SET_AP (the AP's own parameters). Which set a
 *    node uses is node_params.edca_param_set (node CSV column IX_EDCA_PARAM_SET,
 *    default by node type).
 *  - Both sets default to the compile-time macros in list_of_macros.h, so
 *    behaviour is unchanged unless a profile is loaded with --edca <file>.
 *  - Profile file: lines "set;ac;aifsn;cw_min;cw_max;txop_us" with set in
 *    {STA,AP} and ac in {VO,VI,BE,BK,AI}; '#' starts a comment; rows not
 *    given keep their defaults. CW values are in slots (backoff drawn from
 *    [0,CW], BEB CW -> 2(CW+1)-1), i.e. the 802.11 CWmin/CWmax values.
 * ------------------------------------------------------------------------- */
struct EdcaAcParams {
    int aifsn;
    int cw_min;
    int cw_max;
    double txop_limit;	///> [s]; 0 = single PPDU per access
};
static EdcaAcParams g_edca[EDCA_NUM_SETS][EDCA_NUM_ACS];
static bool g_edca_initialized = false;
static std::string g_edca_profile_name = "compile-time defaults (list_of_macros.h)";

static void EdcaInitDefaults() {
    for (int s = 0; s < EDCA_NUM_SETS; ++s) {
        g_edca[s][AC_VO].aifsn = AIFSN_VO; g_edca[s][AC_VO].cw_min = CW_MIN_AC_VO; g_edca[s][AC_VO].cw_max = CW_MAX_AC_VO; g_edca[s][AC_VO].txop_limit = TXOP_LIMIT_AC_VO;
        g_edca[s][AC_VI].aifsn = AIFSN_VI; g_edca[s][AC_VI].cw_min = CW_MIN_AC_VI; g_edca[s][AC_VI].cw_max = CW_MAX_AC_VI; g_edca[s][AC_VI].txop_limit = TXOP_LIMIT_AC_VI;
        g_edca[s][AC_BE].aifsn = AIFSN_BE; g_edca[s][AC_BE].cw_min = CW_MIN_AC_BE; g_edca[s][AC_BE].cw_max = CW_MAX_AC_BE; g_edca[s][AC_BE].txop_limit = TXOP_LIMIT_AC_BE;
        g_edca[s][AC_BK].aifsn = AIFSN_BK; g_edca[s][AC_BK].cw_min = CW_MIN_AC_BK; g_edca[s][AC_BK].cw_max = CW_MAX_AC_BK; g_edca[s][AC_BK].txop_limit = TXOP_LIMIT_AC_BK;
        g_edca[s][AC_AI].aifsn = AIFSN_AI; g_edca[s][AC_AI].cw_min = CW_MIN_AC_AI; g_edca[s][AC_AI].cw_max = CW_MAX_AC_AI; g_edca[s][AC_AI].txop_limit = TXOP_LIMIT_AC_AI;
    }
    g_edca_initialized = true;
}

/**
 * Parameters for (AC, set). Unknown AC ids fall back to AC_BK (as the legacy
 * switch statements did); unknown sets fall back to EDCA_SET_STA.
 */
static const EdcaAcParams &EdcaParams(int traffic_type, int edca_set) {
    if (!g_edca_initialized) EdcaInitDefaults();
    if (traffic_type < 0 || traffic_type >= EDCA_NUM_ACS) traffic_type = AC_BK;
    if (edca_set < 0 || edca_set >= EDCA_NUM_SETS) edca_set = EDCA_SET_STA;
    return g_edca[edca_set][traffic_type];
}

static int EdcaAcFromName(const char *s) {
    if (strcmp(s, "VO") == 0) return AC_VO;
    if (strcmp(s, "VI") == 0) return AC_VI;
    if (strcmp(s, "BE") == 0) return AC_BE;
    if (strcmp(s, "BK") == 0) return AC_BK;
    if (strcmp(s, "AI") == 0) return AC_AI;
    return -1;
}

/**
 * Load an EDCA profile (see format above). Exits on any malformed row, so a
 * typo can never silently fall back to defaults.
 */
static void EdcaLoadProfile(const char *path) {
    if (!g_edca_initialized) EdcaInitDefaults();
    FILE *f = fopen(path, "r");
    if (f == NULL) { printf("ERROR: cannot open EDCA profile %s\n", path); exit(-1); }
    char line[512]; int line_no = 0, rows = 0;
    while (fgets(line, sizeof(line), f)) {
        ++line_no;
        char *hash = strchr(line, '#'); if (hash) *hash = '\0';
        char set_s[16], ac_s[16]; int aifsn, cw_min, cw_max; double txop_us;
        // skip blank lines and the header
        bool blank = true; for (char *p = line; *p; ++p) if (!isspace((unsigned char)*p)) { blank = false; break; }
        if (blank || strncmp(line, "set", 3) == 0) continue;
        if (sscanf(line, " %15[^;];%15[^;];%d;%d;%d;%lf", set_s, ac_s, &aifsn, &cw_min, &cw_max, &txop_us) != 6) {
            printf("ERROR: EDCA profile %s line %d malformed: %s\n", path, line_no, line); exit(-1);
        }
        int set = (strcmp(set_s, "STA") == 0) ? EDCA_SET_STA : (strcmp(set_s, "AP") == 0) ? EDCA_SET_AP : -1;
        int ac = EdcaAcFromName(ac_s);
        if (set < 0 || ac < 0 || aifsn < 1 || cw_min < 0 || cw_max < cw_min || txop_us < 0) {
            printf("ERROR: EDCA profile %s line %d invalid values: %s\n", path, line_no, line); exit(-1);
        }
        g_edca[set][ac].aifsn = aifsn; g_edca[set][ac].cw_min = cw_min; g_edca[set][ac].cw_max = cw_max;
        g_edca[set][ac].txop_limit = txop_us * MICRO_VALUE;
        ++rows;
    }
    fclose(f);
    char rows_txt[32]; snprintf(rows_txt, sizeof(rows_txt), " (%d rows)", rows);
    g_edca_profile_name = std::string(path) + rows_txt;
}

static void EdcaPrintTable() {
    if (!g_edca_initialized) EdcaInitDefaults();
    const char *ac_names[EDCA_NUM_ACS] = {"VO", "VI", "BE", "BK", "AI"};
    const int order[EDCA_NUM_ACS] = {AC_VO, AC_VI, AC_AI, AC_BE, AC_BK};
    printf("  - EDCA parameters: %s\n", g_edca_profile_name.c_str());
    for (int s = 0; s < EDCA_NUM_SETS; ++s) {
        for (int k = 0; k < EDCA_NUM_ACS; ++k) {
            int ac = order[k];
            printf("    · %-3s %s: AIFSN=%d CWmin=%d CWmax=%d TXOP=%.0f us\n", s == EDCA_SET_STA ? "STA" : "AP",
                ac_names[ac], g_edca[s][ac].aifsn, g_edca[s][ac].cw_min, g_edca[s][ac].cw_max, g_edca[s][ac].txop_limit / MICRO_VALUE);
        }
    }
}

/**
 * Return AIFS duration [s] for a given EDCA access category and parameter set.
 * AIFS[AC] = SIFS + AIFSN[AC] * SLOT_TIME
 */
double ComputeAIFS(int traffic_type, int edca_set) {
    return SIFS + EdcaParams(traffic_type, edca_set).aifsn * SLOT_TIME;
}

/**
 * Return the EDCA TXOP_Limit [s] for a given access category.
 * A return value of 0.0 means "single PPDU per channel access" (IEEE 802.11-2020
 * §10.22.2.2) — NOT unlimited.  In Komondor's single-PPDU model this is already
 * the default; the A-MPDU size is bounded by IEEE_AX_MAX_PPDU_DURATION.
 * A positive return value additionally caps the A-MPDU data duration to that limit.
 * @param "traffic_type" [type int]: AC_VO, AC_VI, AC_BE, or AC_BK
 */
double ComputeTxopLimit(int traffic_type, int edca_set) {
    return EdcaParams(traffic_type, edca_set).txop_limit;
}

/**
 * Return the per-AC standard CW_min [slots].
 * This is the floor used when resetting after a successful transmission.
 */
static int GetAcCwMin(int traffic_type, int edca_set) {
    return EdcaParams(traffic_type, edca_set).cw_min;
}

/**
 * Return the per-AC standard CW_max [slots].
 * This is the ceiling for the BEB doubling sequence.
 */
static int GetAcCwMax(int traffic_type, int edca_set) {
    return EdcaParams(traffic_type, edca_set).cw_max;
}

/**
 * Return a relative priority rank for a given AC: lower rank = higher priority.
 * Unlike the raw traffic_type/AC id (where AC_AI=4 was appended after AC_BK=3
 * purely to avoid renumbering every existing scenario CSV), this function is
 * THE authority on AC ordering. Use it for any priority COMPARISON between
 * ACs (e.g. the Co-TDMA TXOP-sharing guard in node_fsm_methods.h) -- never
 * compare traffic_type ints directly once AC_AI is in play.
 * Order: VO > VI > AI > BE > BK (AI SIMULATION-ONLY, see AC_AI above).
 */
static int GetAcPriorityRank(int traffic_type) {
    switch (traffic_type) {
        case AC_VO: return 0;
        case AC_VI: return 1;
        case AC_AI: return 2;
        case AC_BE: return 3;
        case AC_BK: default: return 4;
    }
}

/**
 * EDCA Binary Exponential Backoff (BEB) — IEEE 802.11-2020 §10.22.2.4.
 * current_cw_max represents the live CW value; current_cw_min is always 0.
 *
 * INCREASE_CW (collision):  CW = min((CW+1)*2 - 1, CW_max[AC])
 * RESET_CW    (success):    CW = CW_min[AC]
 */
static void HandleBackoffEDCA(int increase_or_reset, int traffic_type, int edca_set,
        int *cw_stage_current, int *current_cw_min, int *current_cw_max) {
    int cw_max_ac = GetAcCwMax(traffic_type, edca_set);
    int cw_min_ac = GetAcCwMin(traffic_type, edca_set);
    switch (increase_or_reset) {
        case INCREASE_CW:
            if (*current_cw_max < cw_max_ac) {
                *current_cw_max = (*current_cw_max + 1) * 2 - 1;
                if (*current_cw_max > cw_max_ac) *current_cw_max = cw_max_ac;
                ++(*cw_stage_current);
            }
            break;
        case RESET_CW:
            *cw_stage_current = 0;
            *current_cw_min   = 0;
            *current_cw_max   = cw_min_ac;
            break;
        default:
            printf("ERROR in HandleBackoffEDCA: Unknown CW operation.\n");
            break;
    }
}

/**
 * Compute a new backoff value for EDCA using the live CW state.
 * Draws uniformly from [current_cw_min, current_cw_max] (in slots).
 * current_cw_min = 0 always for EDCA; current_cw_max doubles on each collision
 * up to CW_max[AC], and resets to CW_min[AC] after a successful transmission.
 *
 * @param "current_cw_min" [type int]: lower bound of the draw range (always 0 for EDCA)
 * @param "current_cw_max" [type int]: current CW size (== live CW value)
 */
double ComputeBackoffEDCA(int current_cw_min, int current_cw_max) {
    int num_slots = current_cw_min + (std::rand() % (current_cw_max - current_cw_min + 1));
    return num_slots * SLOT_TIME;
}