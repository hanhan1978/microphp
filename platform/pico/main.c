#include <stdio.h>
#include "pico/stdlib.h"

int main(void)
{
    stdio_init_all();
    while (true) {
        puts("MicroPHP platform probe: PHP is not integrated yet.");
        sleep_ms(2000);
    }
}
