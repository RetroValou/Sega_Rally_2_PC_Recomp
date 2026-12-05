#ifndef SR2_VITA_NOTICE_H
#define SR2_VITA_NOTICE_H
/* notice.c: lines of text (NULL ends them, the first one the title) shown alone on the screen,
 * without vitaGL; START or CROSS closes the application. Never returns. */
void sr2_notice(const char *const *lines) __attribute__((noreturn));
#endif
