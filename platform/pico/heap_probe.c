/*
 * MicroPHP temporary Core-MINIT heap telemetry.
 *
 * reviews/049's captured serial transcript showed the Pico SDK's
 * pico_malloc/malloc.c panicking with "Out of memory" during Core's
 * MINIT (Zend/zend_builtin_functions.c's ZEND_MINIT_FUNCTION(core),
 * which calls zend_register_default_classes() then
 * register_class_stdClass()), without identifying which registration
 * call is responsible or whether the cause is cumulative exhaustion or
 * one oversized request. This file, together with the matching
 * `extern void microphp_heap_report(const char *phase);` declarations
 * added to Zend/zend_default_classes.c and Zend/zend_builtin_functions.c
 * (patches/021), reports heap state at each of Core's registration
 * substeps.
 *
 * Hook choice: pico_malloc/malloc.c already wraps malloc/calloc/
 * realloc/free (via -Wl,--wrap=malloc etc., declared by the Pico SDK's
 * own pico_malloc CMake target) to add its "Out of memory" panic check
 * -- that symbol name is already claimed and cannot be wrapped again.
 * _sbrk(), the single lower-level primitive every one of those
 * allocator paths eventually calls when newlib's free list needs
 * replenishing (pico_clib_interface/newlib_interface.c's own weak
 * definition), is NOT wrapped by anything in this project or the Pico
 * SDK, so -Wl,--wrap=_sbrk (added to platform/pico/CMakeLists.txt's
 * microphp target, the same linker mechanism the SDK itself already
 * uses for malloc/calloc/realloc/free and several math functions) is a
 * free, uncontested interception point that requires no change to any
 * Pico SDK vendor file.
 *
 * Recursion safety: __wrap__sbrk only updates fixed-size static
 * integers and a pointer -- no printf, no allocation of any kind -- so
 * it is always safe to call, including when already inside another
 * allocator's own call chain (e.g. holding pico_malloc's mutex, if
 * PICO_USE_MALLOC_MUTEX is enabled). microphp_heap_report() is the only
 * function here that prints, and every one of its call sites (in
 * Zend/zend_default_classes.c and Zend/zend_builtin_functions.c) is
 * ordinary code running between Core's registration substeps, never
 * from inside malloc/calloc/realloc/free/_sbrk itself. By the time
 * execution reaches Core's MINIT, dozens of earlier phase markers
 * (patches/019 and patches/020) have already printed successfully, so
 * stdout's own buffer is already established and this printf cannot
 * recurse into malloc merely to grow it.
 *
 * Remove once the Core MINIT substep responsible for the observed
 * allocator panic is identified and fixed. See
 * reviews/049-codex-review-module-minit-localization.md and
 * reviews/050-core-minit-heap-localization.md.
 */

#include <stdio.h>

extern void *__real__sbrk(int incr);
extern char __StackLimit; /* Set by the Pico SDK's linker script. */
extern char end;          /* Set by the Pico SDK's linker script; the heap's start. */

static long microphp_sbrk_call_count = 0;
static long microphp_sbrk_fail_count = 0;
static int microphp_sbrk_last_incr = 0;
static void *microphp_sbrk_last_result = (void *)0;

/* Intercepts every _sbrk() call made by anyone (newlib's malloc
 * internals included) via the linker's --wrap=_sbrk. Deliberately does
 * not log every call here -- _sbrk() is called only when an allocator's
 * free list needs replenishing, not once per malloc/calloc/realloc, so
 * logging every call would still be far coarser than "every successful
 * allocation" -- the running totals below are printed only from
 * microphp_heap_report(), outside the allocator. */
void *__wrap__sbrk(int incr)
{
	void *result = __real__sbrk(incr);

	microphp_sbrk_call_count++;
	microphp_sbrk_last_incr = incr;
	microphp_sbrk_last_result = result;
	if (result == (void *)-1) {
		microphp_sbrk_fail_count++;
	}

	return result;
}

void microphp_heap_report(const char *phase)
{
	/* _sbrk(0) is the standard, allocation-free way to query the
	 * current program break without growing it -- called directly
	 * against __real__sbrk so this query itself is never counted in
	 * microphp_sbrk_call_count above. */
	char *brk = (char *)__real__sbrk(0);
	long used = (long)(brk - &end);
	long remaining = (long)(&__StackLimit - brk);

	printf("MicroPHP: HEAP[%s]: brk=%p used=%ld remaining_to_stack_limit=%ld "
		"sbrk_calls=%ld sbrk_fails=%ld last_sbrk_incr=%d last_sbrk_result=%p\n",
		phase, (void *)brk, used, remaining,
		microphp_sbrk_call_count, microphp_sbrk_fail_count,
		microphp_sbrk_last_incr, microphp_sbrk_last_result);
	fflush(stdout);
}

/* MicroPHP: temporary, off-by-default diagnostic (reviews/108).
 * reviews/106/108 confirmed removing MICROPHP_DIAG_STANDARD_MINIT_HEAP_REPORTS's
 * earlier output did not change the boundary: two hardware captures (60s,
 * then 180s after a full power cycle) both still truncated mid-line during
 * microphp_heap_report()'s own long, formatted printf immediately before
 * init_compiler() -- proving that specific long write/flush is what fails to
 * complete reliably at the zero-headroom boundary, not the allocation that
 * follows it. This helper is deliberately minimal: one short fixed-prefix
 * line, no heap counters, no _sbrk query, no formatted numeric fields, and
 * no call into microphp_heap_report() itself, so it is far less likely to
 * repeat that failure. It intentionally cannot report heap state -- only
 * whether execution reached a given point. See
 * reviews/108-codex-review-stage-105-hardware.md. */
void microphp_compact_marker(const char *marker)
{
	printf("MicroPHP: %s\n", marker);
	fflush(stdout);
}
