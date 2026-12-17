/* SPDX-License-Identifier: GPL-3.0-only */
/* The device self-test's sequencer cases (up U12d): tests/host/seq_cases.c, the host's seq_cases list, as a unit of its
 * own beside the sequencer's (fm1.toml o2), so its names stay out of the unity build's. Empty unless XY_SELFTEST=1 (a
 * dev build: tools/gen_build.py; tools/build.py refuses a release with it); app/selftest.c drives it. */
#include "loom_build.h"
#if XY_SELFTEST
#include "../../tests/host/seq_cases.c"
#else
typedef int selftest_seq_empty;              /* (a unit needs a declaration) */
#endif
