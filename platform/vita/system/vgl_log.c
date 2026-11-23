/* vgl_log.c — vitaGL's own messages in sr2.log (GPUPROF=1 only: the
 * Makefile links with --wrap=sceClibPrintf and the vitaGL of
 * scripts/setup_vita.py --profile gpuprof, built with HAVE_PROFILING and
 * LOG_ERRORS). vitaGL prints through sceClibPrintf, which only a debug
 * console sees; here each line goes to stderr (ux0:data/sr2/port/sr2.log) as
 * "[vgl] ...". Its profile comes every 30 frames: the frames' time, the
 * draws' time on the render thread, and the time spent waiting for the
 * display queue (the GPU behind). Other messages (GL errors) are kept to
 * the first 200, so a repeated error cannot flood the log. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int is_profile(const char *s)
{
    return strstr(s, "frames") || strstr(s, "spent") || strstr(s, "cache stats") || strstr(s, "-----");
}

int __wrap_sceClibPrintf(const char *fmt, ...)
{
    static unsigned others;
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (!is_profile(line) && ++others > 200) {
        if (others == 201)
            fputs("[vgl] (further vitaGL messages dropped)\n", stderr);
        return n;
    }
    size_t len = strlen(line);
    fprintf(stderr, "[vgl] %s%s", line, len && line[len - 1] == '\n' ? "" : "\n");
    return n;
}
