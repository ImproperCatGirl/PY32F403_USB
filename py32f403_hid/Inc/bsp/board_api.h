#ifndef BOARD_API_H_
#define BOARD_API_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

uint32_t tusb_time_millis_api(void);
uint32_t board_button_read(void);
void board_led_write(bool state);
size_t board_usb_get_serial(uint16_t desc_str1[], size_t max_chars);

#ifdef __cplusplus
}
#endif

#endif
