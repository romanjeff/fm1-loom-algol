/* Euclid: integer-only Bjorklund rhythm + 4-generator combine.
 * Bit i of a pattern word is step i (LSB = step 0). Steps 1..64.
 * Portable C99, no malloc, no floats, no static state. */
#ifndef EREF_H
#define EREF_H
#include <stdint.h>

#define EREF_MAX_STEPS 64
#define EREF_NGEN 4

typedef enum { EREF_OR = 0, EREF_AND, EREF_XOR, EREF_NOR, EREF_NAND } eref_logic_t;

/* Low n bits set, n in 0..64 (no shift by 64). */
uint64_t eref_mask(int n);

/* Bjorklund pattern, unrotated. pulses clamped to 0..steps; steps<=0 -> 0,
 * steps>64 treated as 64. */
uint64_t eref_bjorklund(int pulses, int steps);

/* Cyclic right-rotation by rot steps (Python non-negative modulo) inside
 * a steps-bit word. Any int32 rot. */
uint64_t eref_rotate(uint64_t w, int steps, int32_t rot);

/* euclidean_rhythm(pulses, steps, rotate) as a bitmask. */
uint64_t eref_rhythm(int pulses, int steps, int32_t rot);

/* Per-generator config: 6 bytes. */
typedef struct {
    uint8_t enabled;
    uint8_t pulses;
    uint8_t steps;
    int8_t  rot;     /* UI range -63..63 fits */
    uint8_t pitch;
    uint8_t vel;
} eref_gen_t;

/* EuclideanPulse.generate(total): steps=min(steps,total), pad zeros to total,
 * truncate to total. total in 1..64. Not tiled. */
uint64_t eref_gen_pattern(const eref_gen_t *g, int total);

/* EuclideanConfig.get_notes_at_step for all steps at once.
 * out[i] bit s set => generator i's (pitch,vel) is emitted at step s.
 * Disabled generators emit nothing. */
void eref_combine(const eref_gen_t g[EREF_NGEN], eref_logic_t logic,
                    int total, uint64_t out[EREF_NGEN]);

#endif
