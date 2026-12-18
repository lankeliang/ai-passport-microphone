#pragma once

#include "esp_err.h"

// Initialise the USB Serial/JTAG driver and its idle audio task. The audio BSP
// must already be open with 16 kHz / 16-bit / mono before this is called.
esp_err_t mic_transport_usb_start(void);
