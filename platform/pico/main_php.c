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

		zend_first_try {
			zend_eval_string(MICROPHP_SCRIPT, NULL, "MicroPHP main.php");
		} zend_end_try();

		printf("MicroPHP: script execution finished; shutting PHP down.\n");
		php_embed_shutdown();
	}

	while (true) {
		printf("MicroPHP: halted (embed_status=%d).\n", embed_status);
		sleep_ms(5000);
	}

	return 0;
}
