#ifndef __EPD_H__
#define __EPD_H__

#include "DEV_Config.h"

/* =========================
 *  Public functions
 * ========================= */
void EPD_Init(void);
void EPD_PartInit(void);
void EPD_ClearWhite(void);
void EPD_ClearBlack(void);
void EPD_Display(const uint8_t *image);
void EPD_DisplayPartial(const uint8_t *old_image, const uint8_t *new_image);
void EPD_DisplayColor(uint8_t color);
void EPD_Sleep(void);

#endif
