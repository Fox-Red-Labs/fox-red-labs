/* One step of field-oriented motor control (FOC) in plain float C, no chip headers,
   so the same file builds for any board. Inputs: two phase currents and the rotor
   angle. Output: three PWM duty cycles. This is the math a motor drive runs every
   PWM period (typically 10 to 20 kHz). sinf/cosf come from the C library; on the
   C2000 with --tmu_support=tmu0 --fp_mode=relaxed the compiler sends them to the TMU. */
#ifndef FOC_H
#define FOC_H
typedef struct { float kp, ki, integ, lo, hi; } pi_t;
typedef struct { pi_t id, iq; float id_ref, iq_ref; float da, db, dc; } foc_t;
void foc_init(foc_t *f);
void foc_step(foc_t *f, float ia, float ib, float theta);
#endif
