idf_component_register(
    SRCS "main.c"
         "mic_runtime.c"
         "mic_transport_usb.c"
         "mic_ui.c"
    INCLUDE_DIRS "."
    REQUIRES bsp mic_protocol esp_driver_usb_serial_jtag
)
