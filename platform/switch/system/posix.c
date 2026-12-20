/* posix.c — the two POSIX calls win32hle uses that devkitA64's newlib and
 * libnx do not provide (the link said so). */
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

/* MapViewOfFile reads a mapped file's bytes at an offset: a seek, the read,
 * and the file's position put back (pread does not move it). Not atomic
 * against another thread using the same descriptor; win32hle's callers hold
 * the machine lock. */
ssize_t pread(int fd, void *buf, size_t n, off_t off)
{
    const off_t was = lseek(fd, 0, SEEK_CUR);
    if (was < 0 || lseek(fd, off, SEEK_SET) < 0)
        return -1;
    const ssize_t got = read(fd, buf, n);
    const int e = errno;
    lseek(fd, was, SEEK_SET);
    errno = e;
    return got;
}

/* SetFileTime: the SD card's file times cannot be set from here; the call
 * fails, as SetFileTime then answers the game (0) */
int futimens(int fd, const struct timespec times[2])
{
    (void)fd, (void)times;
    errno = ENOSYS;
    return -1;
}
