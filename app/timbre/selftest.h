#ifndef TB_SELFTEST_H
#define TB_SELFTEST_H
/* Runs every step; returns 199 if nothing reset the chip. */
unsigned tb_selftest(void);
/* Deliberate float exceptions; returns 249 if none reset the chip. */
unsigned tb_selftest_faults(void);
#endif
