# Revision List — 2026/06/09

## 1. RTC Prescaler Correction (LSI Frequency Mismatch)

### Problem
The RTC prescaler was configured for a 32.768 kHz LSE crystal, but the system uses the internal LSI oscillator (~40 kHz). This caused the RTC wakeup interval to be shorter than expected.

### Before vs After

| Parameter | Before | After |
|-----------|--------|-------|
| AsynchPrediv | 127 | 124 |
| SynchPrediv | 255 | 319 |
| Total divider | (127+1) x (255+1) = **32,768** | (124+1) x (319+1) = **40,000** |
| Target clock | LSE 32.768 kHz | LSI ~40 kHz |
| Actual CK_SPRE | 40,000 / 32,768 = **1.22 Hz** | 40,000 / 40,000 = **1.0 Hz** |
| "5-second" wakeup | ~4.1 seconds (too fast) | ~5.0 seconds (correct) |

### Explanation
The RTC generates a 1 Hz clock (CK_SPRE) by dividing the input clock by `(AsynchPrediv+1) x (SynchPrediv+1)`. When the divider (32,768) does not match the actual LSI frequency (~40,000 Hz), each RTC "second" becomes shorter than a real second. Changing the divider to 40,000 aligns the RTC timekeeping with the actual LSI frequency.

### Code Change (`MX_RTC_Init` in `main.c`)
```c
// Before
hrtc.Init.AsynchPrediv = 127;
hrtc.Init.SynchPrediv = 255;

// After
hrtc.Init.AsynchPrediv = 124;
hrtc.Init.SynchPrediv = 319;
```

> **Note:** LSI accuracy is +/-20% (32~60 kHz typical 40 kHz). The actual wakeup interval may still deviate slightly. Fine-tuning requires measuring the real interval and adjusting the prescaler accordingly.

---

## 2. GPIO Analog Mode Before STOP (Leakage Current Reduction)

### Problem
During STOP mode, unused GPIO pins configured as digital input keep their Schmitt triggers active, causing unnecessary leakage current (~1 uA per pin).

### Solution
Added `GPIO_SetAnalogForStop()` — sets all non-essential GPIOs to analog mode before entering STOP:

| Port | Pins set to Analog | Pins preserved |
|------|-------------------|----------------|
| GPIOA | PA0-PA12, PA15 | PA13/PA14 (SWD debug) |
| GPIOB | All (PB0-PB15) | — |
| GPIOC | All except PC13 | PC13 (B1 button EXTI wake-up) |
| GPIOD | All | — |
| GPIOF | All | — |

### Expected Improvement
Estimated ~5-15 uA reduction in STOP mode current.

---

## 3. GPIO Restore After STOP Wake-up

### Problem
After setting GPIOs to analog for STOP, peripherals (ePaper SPI, control pins) must be restored before use.

### Solution
Added `GPIO_RestoreAfterStop()` — called immediately after STOP wake-up, before `SystemClock_Config_HSI()`:

| Pin(s) | Restored Config | Purpose |
|--------|----------------|---------|
| PC5, PC6, PC8 | Output Push-Pull | EPD_RST, EPD_DC, EPD_CS |
| PC9 | Input Pull-Up | EPD_BUSY |
| PA5 | Output Push-Pull | LD2 LED |
| PB13, PB15 | AF5 Push-Pull | SPI2 SCK, MOSI |

UART (PA2/PA3) is restored by `MX_USART2_UART_Init()` which is called before each UART transmission in the main loop.

### Call Order After Wake-up
```
STOP wake-up
  -> GPIO_RestoreAfterStop()   // restore pins first
  -> SystemClock_Config_HSI()  // then configure clock + SPI
  -> HAL_ResumeTick()
```
