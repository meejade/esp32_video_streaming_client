/************************************************************************************************************
Module:       stimulation_task.h

Revision:     2.0

Description:  Stimulation task which generates control signal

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
#ifndef IMU_TASK
#define IMU_TASK


/******************************************************************************
 PUBLIC FUNCTION DECLARATIONS
 *****************************************************************************/
#ifdef __cplusplus
extern "C" {
#endif

void imu_createtask(); // Create the stimulation task

#ifdef __cplusplus
}
#endif

#endif /* IMU_TASK */