/* SPDX-License-Identifier: GPL-3.0-only */
/* Fugue Task 13: the one-track bake's own tests (gen_bake_rec_test.c, unchanged) on the fugue live, where the recorder
 * takes a mask of voices (seq.c BK_HAS: seq_bake_arm its one-bit case) or, with LOOM_FUGUE_BAKE=0, is the one-track
 * path as before: the glue included after them (gen_bake_fugue_test.sh links fugue.c and mach.c) */
#include "gen_bake_rec_test.c"
#if SEQ_FUGUE
#include "fugue_glue.c"
#endif
