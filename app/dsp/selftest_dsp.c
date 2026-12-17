/* SPDX-License-Identifier: MPL-2.0 */
/* The device self-test's DSP cases (up U12d): tests/host/dsp_cases.c, the host's dsp_hash list, as a unit of its own
 * beside the DSP's (fm1.toml o2), so its names stay out of the unity build's. Empty unless XY_SELFTEST=1 (a dev build:
 * tools/gen_build.py; tools/build.py refuses a release with it); app/selftest.c drives it. */
#include "loom_build.h"
#if XY_SELFTEST
/* the RAM code (tools/size_fns.py: master_process, synth_note_on) through a pointer, as engine.c's DSP_FAR: a direct
 * call from the flash does not reach it */
static inline void *dc_far(void *p) { void *volatile q = p; return q; }
#define DC_FAR(fn) ((__typeof__(&fn))dc_far((void *)&fn))
#include "../../tests/host/dsp_cases.c"
#else
typedef int selftest_dsp_empty;              /* (a unit needs a declaration) */
#endif
