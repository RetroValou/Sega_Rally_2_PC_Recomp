/* l2base.h — forced into every file of a DLL's lift (tests/emu/Makefile,
 * -include, with -DBASE_<module>=l2_module_base): the relocated lift adds
 * BASE_<module> to its module's addresses (pcrecomp PCR-13); in the level-2
 * host it is this module's base in the capture, set by l2mod.c. */
#include <stdint.h>
extern uint32_t l2_module_base;
