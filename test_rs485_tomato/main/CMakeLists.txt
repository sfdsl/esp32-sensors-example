idf_component_register(
    SRCS "uart_rs485_sensor.c" "uart.c" "oled_display.c" "wifi_provision.c"
         "mqtt/mqtt_task.cc" "mqtt/simple_wifi_sta.cc"
    INCLUDE_DIRS "." "mqtt"
)