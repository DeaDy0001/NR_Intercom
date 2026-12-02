idf_component_register(
    SRCS "main.c" "display.c" "gfx.c" "fonts.c" "input.c" "battery.c" "ui.c"
         "../../display-common/link.c" "../../display-common/ota.c"
    INCLUDE_DIRS "." "../../display-common"
    PRIV_REQUIRES esp_lcd esp_driver_spi esp_driver_gpio esp_driver_pcnt esp_driver_uart console esp_app_format esp_wifi esp_netif esp_event esp_https_ota app_update esp_http_client esp_adc
                  nvs_flash esp_timer esp_psram
)
