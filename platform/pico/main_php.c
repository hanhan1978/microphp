#include <stdbool.h>
#include <stdio.h>
#include "pico/stdlib.h"
#include "sapi/embed/php_embed.h"

#ifdef MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT
/* MicroPHP: temporary, off-by-default diagnostic (reviews/172).
 * reviews/172 reported the real hardware transcript for Stage 169:
 * both PHP module initialization and the complete request-startup
 * path now succeed on the Pico 2 W ("PHP initialized; executing
 * embedded script."), but the first step of source evaluation then
 * failed: "malloc 720 failed to allocate memory". Source localization
 * found the linked MICROPHP_SCRIPT symbol is 0x2bd bytes (701 bytes
 * including its terminating NUL), so strlen(MICROPHP_SCRIPT) is 700;
 * zend_eval_string() calls zend_eval_stringl(), which (retval_ptr is
 * NULL here) immediately executes
 * code_str = zend_string_init(str, str_len, 0) before
 * zend_compile_string() is even called. On this 32-bit target the
 * zend_string header is 16 bytes, so header + 700 source bytes + NUL
 * is 717 bytes, rounded by the allocator to the observed 720-byte
 * request. The full validation script below is useful once basic
 * execution works, but its own source copy currently prevents
 * observing even the compiler entry. This diagnostic substitutes a
 * short script that still proves parsing, bytecode execution,
 * arithmetic, strict comparison, conditional selection, string
 * output, and the success/failure distinction, as a smaller reversible
 * staged validation step -- it does not touch zend_eval_string()
 * itself, bailout handling, result handling, the shutdown path, or
 * the success/failure messages, and it changes no Zend string
 * allocation, compiler data structure, arena, VM stack, object store,
 * symbol table, allocator, or stack boundary. See
 * reviews/172-codex-review-stage-169-hardware.md. */
static const char MICROPHP_SCRIPT[] =
	"echo (2 + 2 === 4) ? \"MICROPHP_RUNTIME_OK\\n\" : \"MICROPHP_RUNTIME_FAILED\\n\";\n";
#else
/* MicroPHP Milestone 1: no filesystem yet (Milestone 3). The script to run
 * is compiled directly into firmware rather than read from /app/main.php.
 * See PLAN.md section 5 and reviews/016-pico-embed-integration.md.
 *
 * reviews/045/046: exercises parsing, bytecode execution, function calls
 * (including a closure), arrays, arithmetic, and a loop, then prints
 * exactly one of two unique, unambiguous markers: MICROPHP_RUNTIME_OK
 * only if every check passed, MICROPHP_RUNTIME_FAILED otherwise. Each
 * check's own pass/fail line is also printed, so a failure identifies
 * which PHP-level capability broke without needing device access to
 * re-run under a debugger. */
static const char MICROPHP_SCRIPT[] =
	"<?php\n"
	"function microphp_add($a, $b) { return $a + $b; }\n"
	"$checks = [];\n"
	"$checks['arithmetic'] = (2 + 2 === 4);\n"
	"$checks['string'] = (strtoupper('microphp') === 'MICROPHP');\n"
	"$checks['array'] = (count([1, 2, 3]) === 3);\n"
	"$checks['function_call'] = (microphp_add(3, 4) === 7);\n"
	"$checks['closure_and_loop'] = (function () {\n"
	"    $sum = 0;\n"
	"    for ($i = 1; $i <= 5; $i++) {\n"
	"        $sum += $i;\n"
	"    }\n"
	"    return $sum === 15;\n"
	"})();\n"
	"$failed = false;\n"
	"foreach ($checks as $name => $passed) {\n"
	"    if ($passed) {\n"
	"        echo \"MICROPHP_CHECK_OK: $name\\n\";\n"
	"    } else {\n"
	"        echo \"MICROPHP_CHECK_FAILED: $name\\n\";\n"
	"        $failed = true;\n"
	"    }\n"
	"}\n"
	"echo $failed ? \"MICROPHP_RUNTIME_FAILED\\n\" : \"MICROPHP_RUNTIME_OK\\n\";\n";
#endif /* MICROPHP_DIAG_MINIMAL_EVAL_SCRIPT */

int main(void)
{
	stdio_init_all();
	/* Give USB CDC serial time to enumerate before the first output, matching
	 * the already-validated stage 0 platform probe (reviews/000-bootstrap.md). */
	sleep_ms(2000);

	printf("MicroPHP: initializing PHP (embed SAPI)...\n");
	fflush(stdout);

	/* MicroPHP: this target has no filesystem, so every php.ini search
	 * path (default locations, PHPRC environment variable, the current
	 * working directory) would otherwise be probed and honestly fail one
	 * stat()/fopen() at a time via platform/pico/posix_shims.c before
	 * MINIT falls back to no ini file -- wasted, misleading work on a
	 * target that will never have one. php_ini_ignore is the supported
	 * embed-SAPI configuration field for skipping that search entirely;
	 * it must be set before php_embed_init() calls sapi_startup(), since
	 * php_ini.c's php_init_config() (invoked from inside MINIT, further
	 * along php_embed_init()'s own call chain) reads it directly. See
	 * reviews/045-codex-review-pico-compat-layer.md and
	 * reviews/046-pico-runtime-startup-audit.md. */
	php_embed_module.php_ini_ignore = 1;

	int embed_status = php_embed_init(0, NULL);
	if (embed_status != SUCCESS) {
		printf("MicroPHP: php_embed_init failed; PHP is not initialized.\n");
		fflush(stdout);
	} else {
		printf("MicroPHP: PHP initialized; executing embedded script.\n");
		fflush(stdout);

		/* MicroPHP: do not treat "the try block returned" as success. A
		 * normal compile/runtime failure returns FAILURE from
		 * zend_eval_string() without unwinding; a fatal error or exit()
		 * calls zend_bailout(), which longjmps past the assignment entirely
		 * and is only observable via zend_catch. Both must be reported
		 * distinctly from success, per reviews/017's correction. */
		zend_result eval_result = FAILURE;
		bool bailed_out = false;

		zend_first_try {
			eval_result = zend_eval_string(MICROPHP_SCRIPT, NULL, "MicroPHP main.php");
		} zend_catch {
			bailed_out = true;
		} zend_end_try();

		if (bailed_out) {
			printf("MicroPHP: script execution bailed out (fatal error or exit()).\n");
			fflush(stdout);
		} else if (eval_result == SUCCESS) {
			printf("MicroPHP: script executed successfully.\n");
			fflush(stdout);
		} else {
			printf("MicroPHP: script execution failed (compile or runtime error).\n");
			fflush(stdout);
		}

		/* Shutdown runs whenever PHP initialization succeeded, including
		 * after a bailout: this matches every real PHP SAPI (CLI included),
		 * which always calls php_request_shutdown()/php_module_shutdown()
		 * after its zend_catch regardless of whether one fired -- shutdown
		 * is what makes state consistent again, not something a bailout
		 * makes unsafe to call. It is not retried and does not undo
		 * whatever caused the bailout. */
		printf("MicroPHP: shutting PHP down.\n");
		fflush(stdout);
		php_embed_shutdown();
		printf("MicroPHP: PHP shut down.\n");
		fflush(stdout);
	}

	while (true) {
		printf("MicroPHP: halted (embed_status=%d).\n", embed_status);
		fflush(stdout);
		sleep_ms(5000);
	}

	return 0;
}
