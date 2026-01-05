/************************************************************************************************************
Module:       dac_driver.c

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
 INCLUDE SECTIONS
 *****************************************************************************/
// C Standard Libraries
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>

// ESP-IDF
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "sdkconfig.h"

// Customized
#include "dac_driver.h"



/******************************************************************************
 DEFINES
 *****************************************************************************/
#  define DAC_HOST SPI2_HOST
#  define PIN_NUM_MISO 3// Original 13
#  define PIN_NUM_MOSI 2// Original 11
#  define PIN_NUM_CLK  1// Original 12
#  define PIN_NUM_CS   0// Original 10



/******************************************************************************
 STATIC VARIABLES
 *****************************************************************************/
static uint8_t EnableVariable; // This variable is to store the code written into the DAC register
static spi_device_handle_t spi_dac;
static spi_transaction_t   spi_dac_transaction;
static uint8_t             spi_dac_transmitBuffer[2];



/******************************************************************************
 PRIVATE FUNCTION PROTOTYPES
 *****************************************************************************/
static void DAC_SPI_Transfer();



/******************************************************************************
 PUBLIC FUNCTION DEFINITIONS
 *****************************************************************************/
/**
@Function:
  DAC_Init()
@Input Parameters:
  ---
@Output Parameters:
  ---
@Description:
  Initialize the DAC chip
@Notes:
  ---
@Author, Date:
  Van Than, August/2018
**/
void DAC_Init(void)
{
    // --------- Variables
    esp_err_t ret;

    // --------- Initialize SPI bus
    spi_bus_config_t SpiBusConfig =
    {
        .miso_io_num = PIN_NUM_MISO,
        .mosi_io_num = PIN_NUM_MOSI,
        .sclk_io_num = PIN_NUM_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 32
    };
	//.flags = ?,
	//.isr_cpu_id = ?,
	//.intr_flags = ?
    //.data0_io_num  = -1,
    //.data1_io_num  = -1,
    //.data2_io_num  = -1,
    //.data3_io_num  = -1,
    //.data4_io_num  = -1,
    //.data5_io_num  = -1,
    //.data6_io_num  = -1,
    //.data7_io_num  = -1,
    ret = spi_bus_initialize(DAC_HOST, &SpiBusConfig, SPI_DMA_CH_AUTO); //Initialize the SPI bus
    ESP_ERROR_CHECK(ret);

    // --------- Add an SPI device
    spi_device_interface_config_t SpiDeviceInterfaceConfig =
    {
		.command_bits = 0,
		.address_bits = 0,
		.dummy_bits   = 0,
		.mode         = 0,
		.clock_source = SPI_CLK_SRC_DEFAULT,
		.duty_cycle_pos = 0,
		.cs_ena_pretrans  = 0,
		.cs_ena_posttrans = 0,
		.clock_speed_hz = (1*1000*1000),
		.input_delay_ns = 0,
		.spics_io_num   = PIN_NUM_CS,
		.queue_size = 1
    };
	//.flags = SPI_DEVICE_HALFDUPLEX | SPI_DEVICE_POSITIVE_CS,
	//.pre_cb  = DAC_CS_LOW,
	//.post_cb = DAC_CS_HIGH,
    ret = spi_bus_add_device(DAC_HOST, &SpiDeviceInterfaceConfig, &spi_dac); //Attach the DAC to the SPI bus
    ESP_ERROR_CHECK(ret);

    // --------- Configure the SPI transaction
    memset(&spi_dac_transaction, 0, sizeof(spi_dac_transaction));
    spi_dac_transaction.length    = 16;
    spi_dac_transaction.tx_buffer = (void *)&spi_dac_transmitBuffer[0];
	//.user  = (void*)0,
	//.rxlength = 9,
	//.rx_buffer = NULL,
	//.cmd   = ?
	//.addr  = ?,
	//.rx_data = ?,
	//.tx_data = ?,
	//.flags = SPI_TRANS_MODE_OCT,

    // --------- GPIO relating to DAC
    gpio_set_level(GPIO_LDAC, 1);

    // --------- Set the initial state of all 4 channels to high-impedance in power-down mode
    DAC_Set_Floating_All();

    // --------- Write initial data of zeros to all the channel
    DAC_Reset_Value();
}

/**
@Function:
  void DAC_Set_Floating_All()
@Input Parameters:
  ---
@Output Parameters:
  ---
@Description:
  Set all channels to floating mode
@Notes:
  0x70 = 0b01110000 => Write to the control register
  0x40 = 0b01000000 => All channels are set as power-down three-stated
@Author, Date:
  Van Than, August/2018
**/
void DAC_Set_Floating_All()
{
    // -------- Set all channels to high-impedance
    EnableVariable            = 0x40; // This code will set all the channel to power-down with high-impedance
    spi_dac_transmitBuffer[0] = 0x70; // This code allow us to write into the control register
    spi_dac_transmitBuffer[1] = EnableVariable;
    DAC_SPI_Transfer();

    // -------- Transfer NOP command to finish the control, read the data sheet for more information
    spi_dac_transmitBuffer[0] = 0x00;
    spi_dac_transmitBuffer[1] = 0x00;
    DAC_SPI_Transfer();
}

/**
@Function:
  void DAC_Set_Value(uint8_t channel, uint16_t value)
@Input Parameters:
  ---
@Output Parameters:
  ---
@Description:
  Set DAC value for certain channels
@Notes:
  ---
@Author, Date:
  Van Than, August/2018
**/
void DAC_Set_Value(uint8_t channel, uint16_t value)
{
    uint16_t Temval;
    Temval = 0x0FFF & value; // Take the least 12 bits

    switch(channel)
    {
    case 1:
        Temval = Temval|0x1000;
        spi_dac_transmitBuffer[0] = Temval>>8;
        spi_dac_transmitBuffer[1] = Temval & 0xFF;
        DAC_SPI_Transfer();
        break;

    case 2:
        Temval = Temval|0x2000;
        spi_dac_transmitBuffer[0] = Temval>>8;
        spi_dac_transmitBuffer[1] = Temval & 0xFF;
        DAC_SPI_Transfer();
        break;

    case 3:
        Temval = Temval|0x3000;
        spi_dac_transmitBuffer[0] = Temval>>8;
        spi_dac_transmitBuffer[1] = Temval & 0xFF;
        DAC_SPI_Transfer();
        break;

    case 4:
        Temval = Temval|0x4000;
        spi_dac_transmitBuffer[0] = Temval>>8;
        spi_dac_transmitBuffer[1] = Temval & 0xFF;
        DAC_SPI_Transfer();
        break;

    default:
        break;
    }
}


/**
@Function:
  void DAC_Set_PowerUp(uint8_t channel_mapping)
@Input Parameters:
  ---
@Output Parameters:
  ---
@Description:
  Set power up for channels inside the mapping
@Notes:
  ---
@Author, Date:
  Van Than, August/2018
**/
void DAC_Set_PowerUp(uint8_t channel_mapping)
{
    // -------- Prepare data to write into the control register
    EnableVariable  = 0x40;
    channel_mapping = EnableVariable | channel_mapping; // Set the power-down mode as high impedance

    // -------- Power up the specific channels by writing into the control register
    spi_dac_transmitBuffer[0] = 0x70;
    spi_dac_transmitBuffer[1] = channel_mapping;
    DAC_SPI_Transfer();

    // -------- Transfer NOP command to finish the control, read the data sheet for more information
    spi_dac_transmitBuffer[0] = 0x00;
    spi_dac_transmitBuffer[1] = 0x00;
    DAC_SPI_Transfer();
}

/**
@Function:
  void DAC_Reset_Value(void)
@Input Parameters:
  ---
@Output Parameters:
  ---
@Description:
  Write initial data to all the channel
@Notes:
  0x50 = 0b01010000 => Write to all register with the value written value be 0, i.e., 4 last bits of 0x50 and all 8 bits of 0x00
@Author, Date:
  Van Than, August/2018
**/
void DAC_Reset_Value(void)
{
    spi_dac_transmitBuffer[0] = 0x50;
    spi_dac_transmitBuffer[1] = 0x00;
    DAC_SPI_Transfer();
}



/******************************************************************************
 PRIVATE FUNCTION DEFINITIONS
 *****************************************************************************/
/**
@Function:
  static void DAC_SPI_Transfer()
@Input Parameters:
  ---
@Output Parameters:
  ---
@Description:
  Transfer data to SPI
@Notes:
	In our backpack, the CLR pin is always high allowing the the DAC registers are updated when LDAC is low
    The backpack will be powered up with LDAC is set as high. In this case, you can write into the input registers but the value will not be transferred
    to the DAC registers, or the output signals will not be generated.
    That is why herein we first disable the LDAC then we write to the input registers then we pull down LDAC to get the written data transferred to DAC registers
    and then we get the output signal generated.
@Author, Date:
  Van Than, August/2018
  HuuDuoc, Jan/2024
**/
static void DAC_SPI_Transfer()
{
	gpio_set_level(GPIO_LDAC, 1); // Disable the output to be changed

	esp_err_t ret;
    ret = spi_device_polling_transmit(spi_dac, &spi_dac_transaction); // The transaction
	spi_device_polling_transmit(spi_dac, &spi_dac_transaction);
    ESP_ERROR_CHECK(ret);

    gpio_set_level(GPIO_LDAC, 0); // Enable the DAC to start the stimulation
}
