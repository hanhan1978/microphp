#include <stdbool.h>
#include <stdio.h>
#include "pico/stdlib.h"
#include "sapi/embed/php_embed.h"

/* MicroPHP Milestone 1: no filesystem yet (Milestone 3). The script to run
 * is compiled directly into firmware rather than read from /app/main.php.
 * See PLAN.md section 5 and reviews/016-pico-embed-integration.md. */
static const char MICROPHP_SCRIPT[] =
	"<?php\n"
	"echo \"Hello MicroPHP\\n\";\n";

int main(void)
{
	stdio_init_all();
	/* Give USB CDC serial time to enumerate before the first output, matching
	 * the already-validated stage 0 platform probe (reviews/000-bootstrap.md). */
	sleep_ms(2000);

	printf("MicroPHP: initializing PHP (embed SAPI)...\n");

	int embed_status = php_embed_init(0, NULL);
	if (embed_status != SUCCESS) {
		printf("MicroPHP: php_embed_init failed; PHP is not initialized.\n");
	} else {
		printf("MicroPHP: PHP initialized; executing embedded script.\n");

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
		} else if (eval_result == SUCCESS) {
			printf("MicroPHP: script executed successfully.\n");
		} else {
			printf("MicroPHP: script execution failed (compile or runtime error).\n");
		}

		/* Shutdown runs whenever PHP initialization succeeded, including
		 * after a bailout: this matches every real PHP SAPI (CLI included),
		 * which always calls php_request_shutdown()/php_module_shutdown()
		 * after its zend_catch regardless of whether one fired -- shutdown
		 * is what makes state consistent again, not something a bailout
		 * makes unsafe to call. It is not retried and does not undo
		 * whatever caused the bailout. */
		printf("MicroPHP: shutting PHP down.\n");
		php_embed_shutdown();
	}

	while (true) {
		printf("MicroPHP: halted (embed_status=%d).\n", embed_status);
		sleep_ms(5000);
	}

	return 0;
}
