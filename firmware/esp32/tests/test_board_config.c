#include "sx_uart_board_config.h"

#include <stdio.h>

static unsigned int checks;
static unsigned int failures;

#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { \
        ++failures; \
        (void)printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
    } \
} while (0)

int main(void)
{
    CHECK(sx_n16r8_gpio_is_available(17));
    CHECK(sx_n16r8_gpio_is_available(18));
    CHECK(sx_n16r8_uart_pair_is_available(17, 18));
    CHECK(sx_n16r8_uart_pair_is_available(18, 17));
    CHECK(!sx_n16r8_uart_pair_is_available(17, 17));
    CHECK(!sx_n16r8_gpio_is_available(-1));
    CHECK(!sx_n16r8_gpio_is_available(49));
    CHECK(!sx_n16r8_gpio_is_available(22));
    CHECK(!sx_n16r8_gpio_is_available(25));
    CHECK(!sx_n16r8_gpio_is_available(26));
    CHECK(!sx_n16r8_gpio_is_available(32));
    CHECK(!sx_n16r8_gpio_is_available(35));
    CHECK(!sx_n16r8_gpio_is_available(37));
    CHECK(!sx_n16r8_gpio_is_available(0));
    CHECK(!sx_n16r8_gpio_is_available(3));
    CHECK(!sx_n16r8_gpio_is_available(45));
    CHECK(!sx_n16r8_gpio_is_available(46));
    CHECK(!sx_n16r8_gpio_is_available(19));
    CHECK(!sx_n16r8_gpio_is_available(20));
    CHECK(!sx_n16r8_gpio_is_available(43));
    CHECK(!sx_n16r8_gpio_is_available(44));
    CHECK(sx_n16r8_gpio_is_available(4));
    CHECK(sx_n16r8_gpio_is_available(21));
    CHECK(sx_n16r8_gpio_is_available(38));
    CHECK(sx_n16r8_gpio_is_available(42));
    CHECK(sx_n16r8_gpio_is_available(47));
    CHECK(sx_n16r8_gpio_is_available(48));

    (void)printf("N16R8 GPIO config: %u checks, %u failures\n",
                 checks, failures);
    return failures == 0u ? 0 : 1;
}
