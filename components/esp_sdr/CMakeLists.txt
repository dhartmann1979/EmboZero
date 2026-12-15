# ESP-SDR capture for the ESP32-S3's own 2.4 GHz receiver (see esp_sdr.c).
idf_component_register(
    SRCS "esp_sdr.c"
    INCLUDE_DIRS "."
    REQUIRES furi furi_hal wifi esp_wifi esp_timer heap esp_system soc
    WHOLE_ARCHIVE
)
