/* module_base.h — forced into every file of a DLL's lift (Makefile, -include,
 * with -DBASE_<module>=mod_base): the relocated lift adds BASE_<module> to
 * its module's addresses (pcrecomp PCR-13); here it is where win32hle
 * mapped the DLL, set by module_glue.c. */
#include <stdint.h>
extern uint32_t mod_base;
