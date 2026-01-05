/************************************************************************************************************
Module:       dac_driver.h

Revision:     2.0

Description:  Driver for DAC AD5504

Notes:        ---

History:
Date          Name      Changes
-----------   ----      -------------------------------------------------------------------------------------
AUG/2018      VT        Van Than began coding    (VT = Van Than)
MAR/2023      HD        Huu Duoc cleans the code by adding comments and add more functions
JAN/2024      HD        Modify its for ESP32-S3

COPYRIGHT © 2022  HUU DUOC.  ALL RIGHTS RESERVED.

THIS SOURCE IS HUU DUOC PROPRIETARY AND CONFIDENTIAL!  NO PART OF THIS
SOURCE MAY BE DISCLOSED IN ANY MANNER TO A THIRD PARTY WITHOUT PRIOR WRITTEN
CONSENT OF HUU DUOC.
************************************************************************************************************/
/******************************************************************************
 MACROS
 *****************************************************************************/
#ifndef _DAC_DRIVER_H_
#define _DAC_DRIVER_H_

#ifdef __cplusplus
extern "C" {
#endif

/******************************************************************************
 DEFINES
 *****************************************************************************/
#define DAC_CONVERSION 136.5333
#define GPIO_LDAC GPIO_NUM_14



/******************************************************************************
 PUBLIC FUNCTION PROTOTYPES
 *****************************************************************************/
void DAC_Init(void); // Initialize the DAC chip
void DAC_Set_Value(uint8_t channel, uint16_t value); // Set value for a specific channel
void DAC_Set_Floating_All(void); // Set all channels to floating status
void DAC_Set_PowerUp(uint8_t channel_mapping); // Power up specific channels while keeping the rest being power down with high impedance
void DAC_Reset_Value(void); // Reset all channel to zeros

#ifdef __cplusplus
}
#endif


#endif /* _DAC_DRIVER_H_ */
