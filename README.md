# STM32 Low-Power ePaper Temperature Sensor

A low-power temperature monitoring system built with the STM32F303RE. The
microcontroller periodically reads its internal temperature sensor, displays
the result on a Waveshare 1.02-inch ePaper module, and enters STOP mode between
updates to reduce energy consumption.

## Project Overview

The system uses the RTC wake-up timer to wake the MCU approximately every five
seconds. After waking, it reads the internal temperature sensor through ADC,
prints the value over UART, updates the ePaper display with a partial refresh,
and returns to STOP mode.

The firmware keeps the ePaper framebuffer in RAM while sleeping, allowing
partial refreshes without performing an expensive full-screen refresh after
every wake-up.

## Hardware

| Component | Description |
| --- | --- |
| Development board | NUCLEO-F303RE |
| MCU | STM32F303RET6 (ARM Cortex-M4) |
| Display | Waveshare 1.02-inch ePaper, 80 x 128, SPI |
| Sensor | STM32 internal temperature sensor via ADC |
| Debug output | USART2 at 115200 baud |

## Low-Power Design

- Uses STM32 STOP mode between temperature updates.
- Wakes periodically through the RTC wake-up timer.
- Runs from the 8 MHz HSI after STOP-mode wake-up instead of restarting the
  72 MHz PLL.
- Reduces ePaper driver delays and uses partial refresh.
- Preserves RAM so the previous ePaper framebuffer remains available.
- The user button clears the display and shuts the system down; a second press
  wakes and resets the system.

Switching the wake-up clock from the 72 MHz PLL to the 8 MHz HSI reduced active
current from about 30 mA to approximately 8-10 mA in the project measurements.

## Measurement Result

`data.csv` holds 50,000 current samples over 10 seconds (one every 0.2 ms),
covering two complete wake-up and ePaper update cycles.

| Phase | Time | Mean current | Share of one cycle's charge |
| --- | ---: | ---: | ---: |
| Awake: read temperature, update ePaper | 2.295 s | 7.72 mA | 99% |
| Asleep: STOP mode | 2.908 s | 0.062 mA | 1% |
| Whole cycle | 5.203 s | 3.44 mA | 100% |

Minimum 0.0499 mA, maximum 8.2216 mA. The plain mean of all samples is
3.57 mA, but 10 seconds is not a whole number of cycles, so the per-cycle
figure of 3.44 mA is the one to use.

Almost all of the charge goes to the 2.3 seconds spent awake. Updating less
often lowers the average far more than a lower sleep current would
(calculated from the figures above, not measured):

| Update interval | Mean current | Sleep share |
| --- | ---: | ---: |
| 5.2 s (measured) | 3.44 mA | 1% |
| 30 s | 0.65 mA | 9% |
| 60 s | 0.36 mA | 17% |
| 5 min | 0.12 mA | 51% |
| 10 min | 0.09 mA | 68% |

The wake-up timer is set to 5 seconds and the measured period is 5.203 s,
which puts this board's LSI at about 38.4 kHz (nominal 40 kHz).

![Time-current measurement](STM32_epaper.png)

Recompute every number above with:

```sh
python3 analyze.py data.csv
```

## Open Question

The measured STOP current of 62 uA is several times the datasheet's typical
figure for the chip alone (DS10362: 7.26 uA on VDD plus 2.25 uA on VDDA). The
difference has not been tracked down.

## Write-up

- 中文：<https://kelvinwang.info/zh-hant/blog/stm32-low-power-epaper-sensor/>
- English: <https://kelvinwang.info/en/blog/stm32-low-power-epaper-sensor/>

## Repository Contents

- `temporture_sensor_epaper/`: STM32CubeIDE firmware project
- `data.csv`: time-current measurement data (`time_s`, `current_mA`)
- `analyze.py`: recomputes the figures in this README from `data.csv`
- `STM32_epaper.png`: plotted measurement result
- `report/REPORT.tex`, `report/REPORT.pdf`: final project report
- `REPORT.md`: Markdown version of the report
- `20260609_revise_list.md`: changes made on 2026-06-09 (RTC prescaler, GPIO analog mode)

## Documentation

For implementation details, pin assignments, clock configuration, power
optimization steps, and design trade-offs, see [`REPORT.md`](REPORT.md) or
[`report/REPORT.pdf`](report/REPORT.pdf).

## License

The project's own code, data and report are released under the
[MIT License](LICENSE). Third-party files keep their original licences, stated
in each file's header: the STM32 HAL and CMSIS device files (STMicroelectronics,
BSD-3-Clause), CMSIS core headers (ARM, BSD-3-Clause), and the ePaper driver,
paint library and fonts (Waveshare, MIT; fonts by STMicroelectronics,
BSD-3-Clause).
