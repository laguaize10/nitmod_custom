/*
 * ELF module init/fini stubs for the Nitmod modules.
 *
 * glibc 2.19 (2013) changed crti.o so that the module startup stubs
 * _init and _fini are declared GLOBAL HIDDEN.  A modern linker keeps
 * them out of the module's dynamic symbol table, while the original
 * Nitmod 2.3.5 binaries - built with an older toolchain - export both.
 *
 * This file reproduces the two stubs with default visibility.  The
 * modules are linked with -nostartfiles and this file replaces crti.o
 * and crtn.o; crtbeginS.o/crtendS.o (which provide __dso_handle and
 * the global destructor helper) are still linked in, so the module
 * initialisation and teardown behave exactly as before.
 *
 * On x86_64 the stubs match the layout the system crti.o/crtn.o use:
 * push the frame, call __gmon_start__ when the profiler hook is
 * present, pop the frame, return.  The 32 bit build skips the profiler
 * hook because reaching it needs a GOT base register that the module
 * startup code does not set up.
 *
 * Both stubs are the target of the DT_INIT/DT_FINI dynamic entries, so
 * they must stay valid, callable functions.
 */

#if defined(__x86_64__)

	.section .init,"ax",@progbits
	.weak __gmon_start__
	.globl _init
	.type _init,@function
_init:
	endbr64
	sub $0x8, %rsp
	mov __gmon_start__@GOTPCREL(%rip), %rax
	test %rax, %rax
	je 1f
	call *%rax
1:	add $0x8, %rsp
	ret

	.section .fini,"ax",@progbits
	.globl _fini
	.type _fini,@function
_fini:
	endbr64
	sub $0x8, %rsp
	add $0x8, %rsp
	ret

#elif defined(__i386__)

	.section .init,"ax",@progbits
	.globl _init
	.type _init,@function
_init:
	sub $0x8, %rsp
	add $0x8, %rsp
	ret

	.section .fini,"ax",@progbits
	.globl _fini
	.type _fini,@function
_fini:
	sub $0x8, %rsp
	add $0x8, %rsp
	ret

#endif
