idf_component_register(
    SRCS
        "main.c"
        "wifi_mgr.c"
        "nx_telnet.c"
        "web_server.c"
        "knob_8421.c"
        "gps_nmea.c"
    INCLUDE_DIRS "."
    EMBED_TXTFILES "index.html"
    REQUIRES esp_wifi esp_netif esp_event nvs_flash esp_http_server esp_http_client lwip json esp_driver_gpio esp_driver_uart esp_timer esp_hw_support esp_pm
)
