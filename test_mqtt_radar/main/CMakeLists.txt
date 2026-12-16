idf_component_register(SRCS "sensor/uart2.cc" 
                           "main.c" 
                           "mqtt/simple_wifi_sta.cc" 
                           "mqtt/mqtt_task.cc"
                    INCLUDE_DIRS "."
                                 "sensor"
                                 "mqtt")