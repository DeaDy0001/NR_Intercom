idf_component_register(
    SRCS "main.c" "settings.c" "wm8960.c" "aic3204.c" "codec.c" "hw.c" "audio.c" "net.c" "roam.c" "rtp.c"
         "nettest.c" "buttons.c" "keymap.c" "led.c" "console_cmds.c" "link.c" "com.c" "ota.c" "jscan.c" "power.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_i2c esp_driver_i2s esp_driver_gpio esp_driver_rmt esp_driver_uart esp_driver_usb_serial_jtag esp_http_client json esp_app_format app_update
                  esp_wifi wpa_supplicant esp_netif esp_event nvs_flash console esp_timer lwip opus
)
