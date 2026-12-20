#ifndef TB_SELFTEST_H
#define TB_SELFTEST_H
/* Deliberate float exceptions; returns 249 if none reset the chip. */
unsigned tb_selftest_faults(void);
#endif
