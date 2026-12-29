/*
 * EPD.c
 *
 *  Created on: 2026?5?26?
 *      Author: kelvi
 */



#include "EPD.h"

extern SPI_HandleTypeDef hspi2;
#define EPD_SPI_HANDLE hspi2

/* Full refresh LUT from Waveshare 1.02inch e-Paper driver */
static const uint8_t LUT_W_FULL[42] = {
    0x60, 0x5A, 0x5A, 0x00, 0x00, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const uint8_t LUT_B_FULL[42] = {
    0x90, 0x5A, 0x5A, 0x00, 0x00, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

/* Partial refresh LUT */
static const uint8_t LUT_W_PART[42] = {
    0x60, 0x01, 0x01, 0x00, 0x00, 0x01,
    0x80, 0x1F, 0x00, 0x00, 0x00, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const uint8_t LUT_B_PART[42] = {
    0x90, 0x01, 0x01, 0x00, 0x00, 0x01,
    0x40, 0x1F, 0x00, 0x00, 0x00, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

/* =========================
 *  Low-level functions
 * ========================= */

static void EPD_SendCommand(uint8_t command)
{
    HAL_GPIO_WritePin(EPD_DC_PORT, EPD_DC_PIN, GPIO_PIN_RESET);  // Command
    HAL_GPIO_WritePin(EPD_CS_PORT, EPD_CS_PIN, GPIO_PIN_RESET);

    HAL_SPI_Transmit(&EPD_SPI_HANDLE, &command, 1, HAL_MAX_DELAY);

    HAL_GPIO_WritePin(EPD_CS_PORT, EPD_CS_PIN, GPIO_PIN_SET);
}

static void EPD_SendData(uint8_t data)
{
    HAL_GPIO_WritePin(EPD_DC_PORT, EPD_DC_PIN, GPIO_PIN_SET);    // Data
    HAL_GPIO_WritePin(EPD_CS_PORT, EPD_CS_PIN, GPIO_PIN_RESET);

    HAL_SPI_Transmit(&EPD_SPI_HANDLE, &data, 1, HAL_MAX_DELAY);

    HAL_GPIO_WritePin(EPD_CS_PORT, EPD_CS_PIN, GPIO_PIN_SET);
}

static void EPD_SendRepeatedData(uint8_t data, uint16_t length)
{
    for (uint16_t i = 0; i < length; i++)
    {
        EPD_SendData(data);
    }
}

static void EPD_SendBuffer(const uint8_t *buffer, uint16_t length)
{
    for (uint16_t i = 0; i < length; i++)
    {
        EPD_SendData(buffer[i]);
    }
}

static void EPD_Reset(void)
{
    HAL_GPIO_WritePin(EPD_RST_PORT, EPD_RST_PIN, GPIO_PIN_SET);
    HAL_Delay(20);

    HAL_GPIO_WritePin(EPD_RST_PORT, EPD_RST_PIN, GPIO_PIN_RESET);
    HAL_Delay(2);

    HAL_GPIO_WritePin(EPD_RST_PORT, EPD_RST_PIN, GPIO_PIN_SET);
    HAL_Delay(20);
}

static void EPD_WaitUntilIdle(void)
{
    /*
     * Waveshare 1.02 driver:
     * BUSY = 0 means busy
     * BUSY = 1 means idle
     */
    do
    {
        EPD_SendCommand(0x71);
    }
    while (HAL_GPIO_ReadPin(EPD_BUSY_PORT, EPD_BUSY_PIN) == GPIO_PIN_RESET);

    HAL_Delay(400);
}

static void EPD_SetFullRefreshLUT(void)
{
    EPD_SendCommand(0x23);
    for (uint8_t i = 0; i < 42; i++)
    {
        EPD_SendData(LUT_W_FULL[i]);
    }

    EPD_SendCommand(0x24);
    for (uint8_t i = 0; i < 42; i++)
    {
        EPD_SendData(LUT_B_FULL[i]);
    }
}

static void EPD_SetPartialRefreshLUT(void)
{
    EPD_SendCommand(0x23);
    for (uint8_t i = 0; i < 42; i++)
    {
        EPD_SendData(LUT_W_PART[i]);
    }

    EPD_SendCommand(0x24);
    for (uint8_t i = 0; i < 42; i++)
    {
        EPD_SendData(LUT_B_PART[i]);
    }
}

static void EPD_TurnOnDisplay(void)
{
    EPD_SendCommand(0x12);   // Display refresh
    HAL_Delay(10);
    EPD_WaitUntilIdle();
}

/* =========================
 *  Public functions
 * ========================= */

void EPD_Init(void)
{
    HAL_GPIO_WritePin(EPD_CS_PORT, EPD_CS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(EPD_DC_PORT, EPD_DC_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(EPD_RST_PORT, EPD_RST_PIN, GPIO_PIN_SET);

    EPD_Reset();

    EPD_SendCommand(0xD2);
    EPD_SendData(0x3F);

    EPD_SendCommand(0x00);
    EPD_SendData(0x6F);

    EPD_SendCommand(0x01);   // Power setting
    EPD_SendData(0x03);
    EPD_SendData(0x00);
    EPD_SendData(0x2B);
    EPD_SendData(0x2B);

    EPD_SendCommand(0x06);   // Charge pump
    EPD_SendData(0x3F);

    EPD_SendCommand(0x2A);
    EPD_SendData(0x00);
    EPD_SendData(0x00);

    EPD_SendCommand(0x30);   // Clock frequency
    EPD_SendData(0x17);

    EPD_SendCommand(0x50);   // VCOM and data interval
    EPD_SendData(0x57);

    EPD_SendCommand(0x60);
    EPD_SendData(0x22);

    EPD_SendCommand(0x61);   // Resolution setting: 80 x 128
    EPD_SendData(0x50);
    EPD_SendData(0x80);

    EPD_SendCommand(0x82);   // VCOM DC
    EPD_SendData(0x12);

    EPD_SendCommand(0xE3);   // Power saving
    EPD_SendData(0x33);

    EPD_SetFullRefreshLUT();

    EPD_SendCommand(0x04);   // Power on
    EPD_WaitUntilIdle();
}

void EPD_ClearWhite(void)
{
    EPD_SendCommand(0x10);   // Old image data
    EPD_SendRepeatedData(0x00, EPD_BUF_SIZE);

    EPD_SendCommand(0x13);   // New image data
    EPD_SendRepeatedData(0xFF, EPD_BUF_SIZE);

    EPD_TurnOnDisplay();
}

void EPD_ClearBlack(void)
{
    EPD_DisplayColor(EPD_COLOR_BLACK);
}

void EPD_DisplayColor(uint8_t color)
{
    EPD_SendCommand(0x10);   // Old image data
    EPD_SendRepeatedData(0xFF, EPD_BUF_SIZE);

    EPD_SendCommand(0x13);   // New image data
    EPD_SendRepeatedData(color, EPD_BUF_SIZE);

    EPD_TurnOnDisplay();
}

void EPD_Display(const uint8_t *image)
{
    if (image == 0)
    {
        return;
    }

    EPD_SendCommand(0x10);   // Old image data
    EPD_SendRepeatedData(0xFF, EPD_BUF_SIZE);

    EPD_SendCommand(0x13);   // New image data
    EPD_SendBuffer(image, EPD_BUF_SIZE);

    EPD_TurnOnDisplay();
}

void EPD_PartInit(void)
{
    EPD_Reset();

    EPD_SendCommand(0xD2);
    EPD_SendData(0x3F);

    EPD_SendCommand(0x00);
    EPD_SendData(0x6F);

    EPD_SendCommand(0x01);   // Power setting
    EPD_SendData(0x03);
    EPD_SendData(0x00);
    EPD_SendData(0x2B);
    EPD_SendData(0x2B);

    EPD_SendCommand(0x06);   // Charge pump
    EPD_SendData(0x3F);

    EPD_SendCommand(0x2A);
    EPD_SendData(0x00);
    EPD_SendData(0x00);

    EPD_SendCommand(0x30);   // Clock frequency
    EPD_SendData(0x17);

    EPD_SendCommand(0x50);   // VCOM and data interval
    EPD_SendData(0xF2);      // 0xF2 for partial mode

    EPD_SendCommand(0x60);
    EPD_SendData(0x22);

    EPD_SendCommand(0x82);   // VCOM DC
    EPD_SendData(0x12);

    EPD_SendCommand(0xE3);   // Power saving
    EPD_SendData(0x33);

    EPD_SetPartialRefreshLUT();

    EPD_SendCommand(0x04);   // Power on
    EPD_WaitUntilIdle();
}

void EPD_DisplayPartial(const uint8_t *old_image, const uint8_t *new_image)
{
    if (old_image == 0 || new_image == 0)
    {
        return;
    }

    /* Enter partial mode and set window */
    EPD_SendCommand(0x91);
    EPD_SendCommand(0x90);
    EPD_SendData(0);      // x-start
    EPD_SendData(79);     // x-end
    EPD_SendData(0);      // y-start
    EPD_SendData(127);    // y-end
    EPD_SendData(0x00);

    /* Old image data */
    EPD_SendCommand(0x10);
    EPD_SendBuffer(old_image, EPD_BUF_SIZE);

    /* New image data */
    EPD_SendCommand(0x13);
    EPD_SendBuffer(new_image, EPD_BUF_SIZE);

    EPD_TurnOnDisplay();
}

void EPD_Sleep(void)
{
    EPD_SendCommand(0x50);
    EPD_SendData(0xF7);

    EPD_SendCommand(0x02);   // Power off
    EPD_WaitUntilIdle();

    EPD_SendCommand(0x07);   // Deep sleep
    EPD_SendData(0xA5);

    HAL_Delay(100);

    HAL_GPIO_WritePin(EPD_RST_PORT, EPD_RST_PIN, GPIO_PIN_RESET);
}

void EPD_Test_BlackWhite(void)
{
    EPD_Init();

    EPD_ClearWhite();
    HAL_Delay(100);

    EPD_ClearBlack();
    HAL_Delay(100);

    EPD_ClearWhite();
    HAL_Delay(100);

    EPD_Sleep();
}
