# Low-Power Temperature Sensor with ePaper Display on STM32F303RE

## Project Overview

This project implements a low-power temperature monitoring system on the **NUCLEO-F303RE** development board. The MCU reads the internal temperature sensor via ADC, displays the result on a **Waveshare 1.02-inch ePaper** display using partial refresh, and enters STOP mode between updates to minimize power consumption. An RTC wakeup timer triggers periodic temperature readings every ~5 seconds.

### Hardware

| Component | Description |
|-----------|-------------|
| MCU | STM32F303RET6 (ARM Cortex-M4, 72 MHz max) |
| Board | NUCLEO-F303RE |
| Display | Waveshare 1.02" ePaper (80x128, SPI) |
| Sensor | Internal temperature sensor (ADC Channel) |
| Debug | UART2 at 115200 baud via ST-LINK VCP |

### Pin Mapping

| Function | Pin | Interface |
|----------|-----|-----------|
| EPD_RST | PC5 | GPIO Output |
| EPD_DC | PC6 | GPIO Output |
| EPD_CS | PC8 | GPIO Output |
| EPD_BUSY | PC9 | GPIO Input (pull-up) |
| EPD_DIN | PB15 | SPI2_MOSI |
| EPD_CLK | PB13 | SPI2_SCK |
| User Button (B1) | PC13 | EXTI (falling edge) |
| UART TX | PA2 | USART2 |
| UART RX | PA3 | USART2 |

---

## System Architecture

### Boot Sequence

1. `HAL_Init()` — Reset peripherals, initialize Flash and SysTick
2. `SystemClock_Config()` — Configure PLL to 72 MHz for initial setup
3. Initialize peripherals: GPIO, UART2, ADC1, RTC, SPI2
4. Calibrate ADC (`HAL_ADCEx_Calibration_Start`)
5. Full refresh ePaper: clear screen, draw "TEMP:" label
6. Configure RTC wakeup timer (CK_SPRE, ~5 second interval)
7. Enter main loop

### Main Loop (Sleep–Wake Cycle)

```
┌──────────────────────────────────────────────┐
│                 STOP Mode                     │
│          (Low-Power Regulator ON)             │
│     MCU halted, RAM retained, ~µA current     │
└──────────────┬───────────────────────────────┘
               │ RTC Wakeup or Button EXTI
               ▼
┌──────────────────────────────────────────────┐
│         SystemClock_Config_HSI()              │
│   HSI 8 MHz (no PLL), Flash latency = 0      │
│   SPI prescaler adjusted to DIV2 (2 MHz)     │
└──────────────┬───────────────────────────────┘
               │
      ┌────────┴────────┐
      │                 │
  Button?           RTC Wakeup?
      │                 │
      ▼                 ▼
┌───────────┐   ┌────────────────────────┐
│ Clear     │   │ ADC read temperature   │
│ ePaper    │   │ UART print result      │
│ Shutdown  │   │ ePaper partial refresh │
│ → STOP    │   │ → back to STOP         │
│ Wait for  │   └────────────────────────┘
│ 2nd press │
│ → Reset   │
└───────────┘
```

### Temperature Calculation

The internal temperature sensor is read using factory calibration values stored in ROM:

```c
temperature = 30 + (ADC_raw - TS_CAL1) * (110 - 30) / (TS_CAL2 - TS_CAL1)
```

- `TS_CAL1` (address `0x1FFFF7B8`): ADC value at 30 °C, VDDA = 3.3 V
- `TS_CAL2` (address `0x1FFFF7C2`): ADC value at 110 °C, VDDA = 3.3 V
- Result is computed in fixed-point (×100) for two decimal places

---

## Power Optimization Process

### Phase 1: Baseline — PLL at 72 MHz After Every Wake-Up

In the initial implementation, after every STOP mode wake-up, the system called `SystemClock_Config()` which re-enabled the PLL and ran the CPU at 72 MHz. This was the default CubeMX-generated clock configuration.

**Baseline measurements:**
- SYSCLK: 72 MHz (HSI × 9 via PLL)
- Dynamic current during wake: ~30 mA
- PLL startup latency: ~hundreds of µs
- Flash wait states: 2

**Problem identified:** The workload after wake-up (ADC read + SPI ePaper refresh) does not require 72 MHz. The PLL startup adds unnecessary delay and current draw every cycle.

### Phase 2: HSI-Only Wake-Up — Eliminating the PLL

**Key insight:** After STOP mode exit, the STM32F303 automatically runs on HSI 8 MHz. Instead of restarting the PLL, we can stay on HSI and skip the PLL entirely.

**Implementation — `SystemClock_Config_HSI()`:**

```c
static void SystemClock_Config_HSI(void)
{
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    /* Formally switch SYSCLK source to HSI */
    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_SYSCLK;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
    HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0);

    /* Disable PLL to save power */
    __HAL_RCC_PLL_DISABLE();

    /* Reconfigure SysTick for 8 MHz */
    HAL_SYSTICK_Config(HAL_RCC_GetHCLKFreq() / 1000);

    /* Adjust SPI2 prescaler: PCLK1=4MHz, DIV2 => 2MHz SPI clock */
    hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
    HAL_SPI_Init(&hspi2);
}
```

**Changes in main loop:**
```c
// Before (72 MHz PLL):
HAL_PWR_EnterSTOPMode(PWR_LOWPOWERREGULATOR_ON, PWR_STOPENTRY_WFI);
SystemClock_Config();       // 72 MHz PLL — slow, power-hungry
HAL_ResumeTick();

// After (8 MHz HSI only):
HAL_PWR_EnterSTOPMode(PWR_LOWPOWERREGULATOR_ON, PWR_STOPENTRY_WFI);
SystemClock_Config_HSI();   // 8 MHz HSI — fast, low power
HAL_ResumeTick();
```

**Results after optimization:**

| Parameter | Before (PLL) | After (HSI) |
|-----------|-------------|-------------|
| SYSCLK | 72 MHz | 8 MHz |
| Dynamic current | ~30 mA | ~8–10 mA |
| PLL startup time | ~hundreds of µs | Eliminated |
| Flash wait states | 2 | 0 |
| SPI clock | 4.5 MHz (PCLK1/8) | 2 MHz (PCLK1/2) |

**Trade-off analysis:**
- SPI transfer time increases by ~2.25× (2 MHz vs 4.5 MHz)
- But current drops by 60–70%
- Net energy (I × t) is significantly lower
- UART at 115200 baud still works (PCLK1 = 4 MHz, BRR ≈ 34.7, acceptable error)

### Phase 3: ePaper Delay Reduction

The ePaper driver contained conservative delay values that extended the active period unnecessarily.

| Delay Location | Before | After | Rationale |
|----------------|--------|-------|-----------|
| `EPD_WaitUntilIdle()` | 800 ms | 400 ms | Sufficient for BUSY flag polling |
| `EPD_Sleep()` | 200 ms | 100 ms | Deep sleep command settles faster |

### Phase 4: LSE Investigation (Attempted)

**Goal:** Replace LSI (0.75 µA typical) with LSE (0.5 µA typical at the lowest drive level) as the RTC clock source. The saving in STOP mode current is under 1 µA (DS10362, Tables 39 and 41); the main gain would be timing accuracy.

**Attempt 1 — Direct clock source switch:**
```c
RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI | RCC_OSCILLATORTYPE_LSE;
RCC_OscInitStruct.LSEState = RCC_LSE_ON;
PeriphClkInit.RTCClockSelection = RCC_RTCCLKSOURCE_LSE;
```
**Result:** System hung at startup. `HAL_RCC_OscConfig()` waited for LSE ready flag indefinitely.

**Attempt 2 — Backup Domain reset before switch:**
```c
__HAL_RCC_PWR_CLK_ENABLE();
HAL_PWR_EnableBkUpAccess();
__HAL_RCC_BACKUPRESET_FORCE();
__HAL_RCC_BACKUPRESET_RELEASE();
```
**Result:** First boot succeeded (ePaper showed "TEMP:"), but RTC wakeup timer never fired — temperature never updated. The Backup Domain reset cleared the RTCEN bit and disrupted RTC initialization.

**Attempt 3 — Added `__HAL_RCC_RTC_ENABLE()` after PeriphCLKConfig:**
**Result:** System hung at startup again (LSE failed to oscillate).

**Root cause:**

The 32.768 kHz crystal (X2) is **not fitted** on the NUCLEO-F303RE board used for this project. With no crystal on PC14/PC15 the LSE oscillator cannot start, so `HAL_RCC_OscConfig()` never sees the LSE ready flag.

**Decision:** Reverted to LSI. Using the LSE would require fitting a crystal on the board, which is beyond the scope of this project. The system remains on LSI (0.75 µA typical).

### Phase 5: Button-Triggered System Restart

Added functionality for the user button (B1, PC13):

- **First press:** Clears the ePaper display, deactivates RTC wakeup timer, enters deep STOP mode (system shutdown)
- **Second press:** EXTI wakes the MCU from STOP, then `NVIC_SystemReset()` triggers a full system restart — all peripherals reinitialize, ePaper performs a fresh full refresh

```c
if (button_flag)
{
    EPD_Init();
    EPD_ClearWhite();
    EPD_Sleep();
    HAL_RTCEx_DeactivateWakeUpTimer(&hrtc);
    button_flag = 0;
    HAL_SuspendTick();
    __HAL_PWR_CLEAR_FLAG(PWR_FLAG_WU);
    HAL_PWR_EnterSTOPMode(PWR_LOWPOWERREGULATOR_ON, PWR_STOPENTRY_WFI);
    /* Second button press wakes from STOP → full system reset */
    NVIC_SystemReset();
}
```

---

## Power Mode Comparison

| Mode | SYSCLK | Current | RAM | Wake-Up Behavior |
|------|--------|---------|-----|------------------|
| Run (PLL) | 72 MHz | ~30 mA | Retained | N/A |
| Run (HSI) | 8 MHz | ~8–10 mA | Retained | N/A |
| **STOP** (used) | Off | ~µA | **Retained** | Resume from next instruction |
| Standby | Off | <1 µA | **Lost** | Reset (from `main()`) |

**Why STOP mode over Standby:** STOP mode preserves RAM contents, which is essential for ePaper partial refresh. The `image_old[]` buffer (1280 bytes) must persist between updates. Standby mode would require a full refresh every wake cycle, consuming more energy overall.

---

## Clock Tree Summary

### Initial Boot (72 MHz)
```
HSI 8 MHz → PLL (×9) → SYSCLK 72 MHz
                          ├── AHB /1 → HCLK 72 MHz
                          ├── APB1 /2 → PCLK1 36 MHz → SPI2, USART2
                          └── APB2 /1 → PCLK2 72 MHz → ADC1
LSI 32 kHz → RTC (prescaler 128×256 → 1 Hz)
```

### After STOP Wake-Up (8 MHz, optimized)
```
HSI 8 MHz → SYSCLK 8 MHz (PLL disabled)
               ├── AHB /1 → HCLK 8 MHz
               ├── APB1 /2 → PCLK1 4 MHz → SPI2 (DIV2 = 2 MHz), USART2
               └── APB2 /1 → PCLK2 8 MHz → ADC1
LSI 32 kHz → RTC (continues running in STOP mode)
```

---

## File Structure

```
temporture_sensor_epaper/
├── Inc/
│   ├── main.h              # Pin definitions, error handler
│   ├── DEV_Config.h         # ePaper pin mapping, display dimensions
│   ├── EPD.h                # ePaper driver API
│   ├── GUI_Paint.h          # Graphics library (draw string, clear window)
│   ├── fonts.h              # Font data declarations
│   ├── stm32f3xx_hal_conf.h # HAL module enable/disable
│   └── stm32f3xx_it.h       # Interrupt handler prototypes
├── Src/
│   ├── main.c               # Application logic, clock configs, main loop
│   ├── EPD.c                # Waveshare 1.02" ePaper driver (SPI)
│   ├── GUI_Paint.c          # Framebuffer painting functions
│   ├── DEV_Config.c         # Hardware abstraction layer
│   ├── font*.c              # Font bitmap data
│   ├── stm32f3xx_hal_msp.c  # MSP init/deinit (GPIO, clock enable for peripherals)
│   ├── stm32f3xx_it.c       # Interrupt handlers (SysTick, EXTI, RTC_WKUP)
│   └── system_stm32f3xx.c   # System initialization
├── Drivers/                  # STM32 HAL and CMSIS libraries
├── startup/
│   └── startup_stm32f303xe.s # Vector table, reset handler
├── STM32F303RE_FLASH.ld      # Linker script
└── temporture_sensor_epaper.ioc  # STM32CubeMX project file
```

---

## Further Optimization Opportunities

The following optimizations were identified but not implemented in this iteration:

| Optimization | Estimated Savings | Difficulty |
|-------------|-------------------|------------|
| UART DeInit after transmission | ~3–8 µA | Easy |
| SPI2 DeInit after ePaper sleep | ~2–5 µA | Easy |
| Set EPD GPIO pins to analog mode during STOP | ~2–5 µA | Medium |
| Disable unused HAL modules (DMA, I2C) in `stm32f3xx_hal_conf.h` | ~2–5 µA | Easy |
| Disable Flash prefetch at 8 MHz | ~2–5 µA | Easy |
| Remove internal pull-up on EPD_BUSY (PC9) | ~2–5 µA | Easy |
| Switch RTC to LSE (fit the X2 crystal) | <1 µA | Hard (hardware) |

---

## Lessons Learned

1. **PLL is unnecessary for low-speed workloads.** The default CubeMX configuration restores 72 MHz after every STOP wake-up. Replacing it with an HSI-only path reduced dynamic current by 60–70%.

2. **Clock domain awareness is critical.** SPI prescaler, UART BRR, and ADC clock all derive from SYSCLK. Changing SYSCLK from 72 MHz to 8 MHz requires recalculating peripheral configurations — or relying on HAL re-initialization.

3. **The Backup Domain is persistent.** The RTC clock source selection survives software resets. Switching from LSI to LSE requires an explicit Backup Domain reset (`__HAL_RCC_BACKUPRESET_FORCE`), which has side effects on all RTC configuration.

4. **Check what is fitted on the board.** The LSE crystal (X2) was not fitted on this board, so no software configuration could start the LSE. Look at the board before assuming the LSE is available.

5. **STOP mode preserves RAM; Standby does not.** For applications requiring persistent state (e.g., ePaper `image_old` buffer for partial refresh), STOP mode is the correct choice despite slightly higher sleep current.

---

## References

- [STM32F303RE Datasheet](https://www.st.com/resource/en/datasheet/stm32f303re.pdf)
- [UM1724 — STM32 Nucleo-64 Boards User Manual](https://www.st.com/resource/en/user_manual/um1724-stm32-nucleo64-boards-mb1136-stmicroelectronics.pdf)
- [AN2867 — Oscillator Design Guide for STM32 MCUs](https://www.st.com/resource/en/application_note/an2867-guidelines-for-oscillator-design-on-stm8afals-and-stm32-mcusmpus-stmicroelectronics.pdf)
- [Waveshare 1.02-inch ePaper Module Wiki](https://www.waveshare.com/wiki/1.02inch_e-Paper_Module)
- [STM32F3 HAL Reference Manual](https://www.st.com/resource/en/reference_manual/rm0316-stm32f303xbcde-stm32f303x68-stm32f328x8-stm32f358xc-stm32f398xe-advanced-armbased-mcus-stmicroelectronics.pdf)
