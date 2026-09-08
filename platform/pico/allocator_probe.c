#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"

/* MicroPHP allocator link probe (reviews/017 correction 2 /
 * reviews/018-execution-status-and-heap-probe.md). This target answers a
 * narrow, build/link-time question only: which _sbrk implementation does a
 * heap-using program actually link against on this target, with no
 * --specs=nosys.specs override (that flag is only ever used for
 * build/php-src's own compile-time checks, never for a real firmware link
 * -- see reviews/016). It is NOT evidence that allocation works: nothing
 * here has been run on a real board. Compiling and linking successfully is
 * not device execution. */

int main(void)
{
	stdio_init_all();
	sleep_ms(2000);

	printf("MicroPHP allocator probe: build/link evidence only; "
	       "not device execution until the board runs this.\n");

	const size_t size = 4096;
	char *buf = malloc(size);

	if (buf == NULL) {
		printf("MicroPHP allocator probe: malloc(%u) returned NULL.\n", (unsigned)size);
	} else {
		memset(buf, 0xAB, size);

		bool verified = true;
		for (size_t i = 0; i < size; i++) {
			if ((unsigned char)buf[i] != 0xAB) {
				verified = false;
				break;
			}
		}

		printf("MicroPHP allocator probe: malloc(%u) returned %p; write-verify %s.\n",
		       (unsigned)size, (void *)buf, verified ? "OK" : "FAILED");

		free(buf);
		printf("MicroPHP allocator probe: freed.\n");
	}

	while (true) {
		printf("MicroPHP allocator probe: halted.\n");
		sleep_ms(5000);
	}

	return 0;
}
