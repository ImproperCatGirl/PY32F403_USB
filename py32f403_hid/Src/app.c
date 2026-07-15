#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "py32f4xx_hal.h"
#include "tusb.h"
#include "usb_descriptors.h"

enum {
  BLINK_NOT_MOUNTED = 250,
  BLINK_MOUNTED = 1000,
  BLINK_SUSPENDED = 2500,
};

typedef struct {
  uint32_t r0;
  uint32_t r1;
  uint32_t r2;
  uint32_t r3;
  uint32_t r12;
  uint32_t lr;
  uint32_t pc;
  uint32_t psr;
  uint32_t exc_return;
  uint32_t cfsr;
  uint32_t hfsr;
  uint32_t dfsr;
  uint32_t afsr;
  uint32_t mmfar;
  uint32_t bfar;
} fault_info_t;

static uint32_t blink_interval_ms = BLINK_NOT_MOUNTED;
static UART_HandleTypeDef log_uart;
volatile fault_info_t fault_info;

static void SystemClock_Config(void);
static void UART_LogInit(void);
static void USB_ClockEnable(void);
static void led_blinking_task(void);
static void cdc_task(void);
static void hid_task(void);
static void send_hid_report(uint8_t report_id, uint32_t btn);
static void Fault_HandlerC(uint32_t *stack, uint32_t exc_return);
static void Error_Handler(void);

int main(void) {
  HAL_Init();
  SystemClock_Config();
  UART_LogInit();
  USB_ClockEnable();

  tusb_rhport_init_t dev_init = {
    .role = TUSB_ROLE_DEVICE,
    .speed = TUSB_SPEED_AUTO,
  };
  tusb_init(BOARD_TUD_RHPORT, &dev_init);

  while (1) {
    tud_task();
    led_blinking_task();
    cdc_task();
    hid_task();
  }
}

static void SystemClock_Config(void) {
  RCC_OscInitTypeDef osc = {0};
  RCC_ClkInitTypeDef clk = {0};

  osc.OscillatorType = RCC_OSCILLATORTYPE_HSI | RCC_OSCILLATORTYPE_HSI48M;
  osc.HSIState = RCC_HSI_ON;
  osc.HSI48MState = RCC_HSI48M_ON;
  osc.PLL.PLLState = RCC_PLL_OFF;
  if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
    Error_Handler();
  }

  clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                  RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
  clk.APB1CLKDivider = RCC_HCLK_DIV1;
  clk.APB2CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_0) != HAL_OK) {
    Error_Handler();
  }
}

static void USB_ClockEnable(void) {

  __HAL_RCC_SYSCFG_CLK_ENABLE();
  SET_BIT(RCC->CFGR1, RCC_CFGR1_USBSELHSI48_Msk);

  __HAL_RCC_USB_CLK_ENABLE();
  __HAL_RCC_USB_FORCE_RESET();
  __HAL_RCC_USB_RELEASE_RESET();
}

static void UART_LogInit(void) {
  log_uart.Instance = USART2;
  log_uart.Init.BaudRate = 115200;
  log_uart.Init.WordLength = UART_WORDLENGTH_8B;
  log_uart.Init.StopBits = UART_STOPBITS_1;
  log_uart.Init.Parity = UART_PARITY_NONE;
  log_uart.Init.Mode = UART_MODE_TX;
  log_uart.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  log_uart.Init.OverSampling = UART_OVERSAMPLING_16;

  if (HAL_UART_Init(&log_uart) != HAL_OK) {
    Error_Handler();
  }
}

void HAL_MspInit(void) {
  __HAL_RCC_SYSCFG_CLK_ENABLE();
  __HAL_RCC_PWR_CLK_ENABLE();
}

void HAL_UART_MspInit(UART_HandleTypeDef *huart) {
  if (huart->Instance != USART2) {
    return;
  }

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_USART2_CLK_ENABLE();

  GPIO_InitTypeDef gpio = {0};
  gpio.Pin = GPIO_PIN_2;
  gpio.Mode = GPIO_MODE_AF_PP;
  gpio.Pull = GPIO_PULLUP;
  gpio.Speed = GPIO_SPEED_FREQ_HIGH;
  gpio.Alternate = GPIO_AF2_USART2;
  HAL_GPIO_Init(GPIOA, &gpio);
}

void USB_IRQHandler(void) {
  tud_int_handler(0);
}

void SysTick_Handler(void) {
  HAL_IncTick();
}

__attribute__((naked)) void HardFault_Handler(void) {
  __asm volatile(
      "tst lr, #4\n"
      "ite eq\n"
      "mrseq r0, msp\n"
      "mrsne r0, psp\n"
      "mov r1, lr\n"
      "b Fault_HandlerC\n");
}

void MemManage_Handler(void) {
  Fault_HandlerC((uint32_t *) __get_MSP(), 0);
}

void BusFault_Handler(void) {
  Fault_HandlerC((uint32_t *) __get_MSP(), 0);
}

void UsageFault_Handler(void) {
  Fault_HandlerC((uint32_t *) __get_MSP(), 0);
}

uint32_t tusb_time_millis_api(void) {
  return HAL_GetTick();
}

void board_led_write(bool state) {
  (void) state;
}

uint32_t board_button_read(void) {
  return 0;
}

static void cdc_task(void) {
  if (!tud_cdc_connected()) {
    return;
  }

  uint8_t buf[64];
  while (tud_cdc_available()) {
    uint32_t const count = tud_cdc_read(buf, sizeof(buf));
    if (count == 0) {
      break;
    }

    tud_cdc_write(buf, count);
    tud_cdc_write_flush();
  }
}

size_t board_usb_get_serial(uint16_t desc_str1[], size_t max_chars) {
  static const char serial[] = "PY32F403";
  size_t count = sizeof(serial) - 1;

  if (count > max_chars) {
    count = max_chars;
  }

  for (size_t i = 0; i < count; i++) {
    desc_str1[i] = serial[i];
  }

  return count;
}

int _write(int file, char *ptr, int len) {
  (void) file;

  if (len <= 0) {
    return 0;
  }

  if (log_uart.gState == HAL_UART_STATE_RESET) {
    return len;
  }

  HAL_UART_Transmit(&log_uart, (uint8_t *) ptr, (uint16_t) len, HAL_MAX_DELAY);
  return len;
}

void tud_mount_cb(void) {
  blink_interval_ms = BLINK_MOUNTED;
}

void tud_umount_cb(void) {
  blink_interval_ms = BLINK_NOT_MOUNTED;
}

void tud_suspend_cb(bool remote_wakeup_en) {
  (void) remote_wakeup_en;
  blink_interval_ms = BLINK_SUSPENDED;
}

void tud_resume_cb(void) {
  blink_interval_ms = tud_mounted() ? BLINK_MOUNTED : BLINK_NOT_MOUNTED;
}

static void send_hid_report(uint8_t report_id, uint32_t btn) {
  if (!tud_hid_ready()) {
    return;
  }

  switch (report_id) {
    case REPORT_ID_KEYBOARD: {
      static bool has_keyboard_key = false;

      if (btn != 0u) {
        uint8_t keycode[6] = {0};
        keycode[0] = HID_KEY_A;
        tud_hid_keyboard_report(REPORT_ID_KEYBOARD, 0, keycode);
        has_keyboard_key = true;
      } else {
        if (has_keyboard_key) {
          tud_hid_keyboard_report(REPORT_ID_KEYBOARD, 0, NULL);
        }
        has_keyboard_key = false;
      }
      break;
    }

    case REPORT_ID_MOUSE:
      tud_hid_mouse_report(REPORT_ID_MOUSE, 0x00, 5, 5, 0, 0);
      break;

    case REPORT_ID_CONSUMER_CONTROL: {
      static bool has_consumer_key = false;

      if (btn != 0u) {
        uint16_t volume_down = HID_USAGE_CONSUMER_VOLUME_DECREMENT;
        tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &volume_down, sizeof(volume_down));
        has_consumer_key = true;
      } else {
        uint16_t empty_key = 0;
        if (has_consumer_key) {
          tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &empty_key, sizeof(empty_key));
        }
        has_consumer_key = false;
      }
      break;
    }

    case REPORT_ID_GAMEPAD: {
      static bool has_gamepad_key = false;
      hid_gamepad_report_t report = {
        .x = 0, .y = 0, .z = 0, .rz = 0, .rx = 0, .ry = 0,
        .hat = GAMEPAD_HAT_CENTERED, .buttons = 0,
      };

      if (btn != 0u) {
        report.hat = GAMEPAD_HAT_UP;
        report.buttons = GAMEPAD_BUTTON_A;
        tud_hid_report(REPORT_ID_GAMEPAD, &report, sizeof(report));
        has_gamepad_key = true;
      } else if (has_gamepad_key) {
        tud_hid_report(REPORT_ID_GAMEPAD, &report, sizeof(report));
        has_gamepad_key = false;
      }
      break;
    }

    case REPORT_ID_STYLUS_PEN: {
      static bool touch_state = false;
      hid_stylus_report_t report = {.attr = 0, .x = 0, .y = 0};

      if (btn != 0u) {
        report.attr = STYLUS_ATTR_TIP_SWITCH | STYLUS_ATTR_IN_RANGE;
        report.x = 100;
        report.y = 100;
        tud_hid_report(REPORT_ID_STYLUS_PEN, &report, sizeof(report));
        touch_state = true;
      } else if (touch_state) {
        tud_hid_report(REPORT_ID_STYLUS_PEN, &report, sizeof(report));
        touch_state = false;
      }
      break;
    }

    default:
      break;
  }
}

static void hid_task(void) {
  const uint32_t interval_ms = 10;
  static uint32_t start_ms = 0;

  if (tusb_time_millis_api() - start_ms < interval_ms) {
    return;
  }
  start_ms += interval_ms;

  uint32_t const btn = board_button_read();

  if (tud_suspended() && btn != 0u) {
    tud_remote_wakeup();
  } else {
    send_hid_report(REPORT_ID_KEYBOARD, btn);
  }
}

void tud_hid_report_complete_cb(uint8_t instance, uint8_t const *report, uint16_t len) {
  (void) instance;
  (void) len;

  uint8_t next_report_id = report[0] + 1u;
  if (next_report_id < REPORT_ID_COUNT) {
    send_hid_report(next_report_id, board_button_read());
  }
}

uint16_t tud_hid_get_report_cb(
    uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen) {
  (void) instance;
  (void) report_id;
  (void) report_type;
  (void) buffer;
  (void) reqlen;
  return 0;
}

void tud_hid_set_report_cb(
    uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t const *buffer, uint16_t bufsize) {
  (void) instance;

  if (report_type == HID_REPORT_TYPE_OUTPUT && report_id == REPORT_ID_KEYBOARD && bufsize >= 1) {
    bool const capslock = (buffer[0] & KEYBOARD_LED_CAPSLOCK) != 0u;
    blink_interval_ms = capslock ? 0 : BLINK_MOUNTED;
    board_led_write(capslock);
  }
}

static void led_blinking_task(void) {
  static uint32_t start_ms = 0;
  static bool led_state = false;

  if (blink_interval_ms == 0u) {
    return;
  }

  if (tusb_time_millis_api() - start_ms < blink_interval_ms) {
    return;
  }
  start_ms += blink_interval_ms;

  board_led_write(led_state);
  led_state = !led_state;
}

static void Fault_HandlerC(uint32_t *stack, uint32_t exc_return) {
  __disable_irq();

  fault_info.r0 = stack[0];
  fault_info.r1 = stack[1];
  fault_info.r2 = stack[2];
  fault_info.r3 = stack[3];
  fault_info.r12 = stack[4];
  fault_info.lr = stack[5];
  fault_info.pc = stack[6];
  fault_info.psr = stack[7];
  fault_info.exc_return = exc_return;
  fault_info.cfsr = SCB->CFSR;
  fault_info.hfsr = SCB->HFSR;
  fault_info.dfsr = SCB->DFSR;
  fault_info.afsr = SCB->AFSR;
  fault_info.mmfar = SCB->MMFAR;
  fault_info.bfar = SCB->BFAR;

  while (1) {
    __BKPT(0);
  }
}

static void Error_Handler(void) {
  while (1) {
    __BKPT(0);
  }
}
