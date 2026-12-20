/* TIMBRE crash breadcrumbs (V09 diagnostics).
 * CK(n) records "about to run step n" in a spare flash sector, but only the
 * first time a higher step is reached, so it costs nothing after the first
 * block. After a crash and reboot, GLO shows the last step reached. */
#ifndef TB_CRUMB_H
#define TB_CRUMB_H
#include <stdint.h>
extern volatile uint8_t tb_crumb_armed;
void tb_crumb(unsigned id);
void tb_crumb_block(void);
void tb_crumb_arm(void);
void tb_crumb_rearm(void);   /* for the self test, even after notes */
void tb_crumb_boot(void);
/* Last run's furthest step (0 = none recorded) and completed audio blocks. */
unsigned tb_crumb_last(void);
unsigned tb_crumb_blocks(void);
#define CK(n) tb_crumb(n)   /* checks tb_crumb_armed itself: smaller code */
#endif
