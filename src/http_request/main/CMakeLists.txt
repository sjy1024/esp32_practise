idf_component_register(SRCS "http_request_example_main.c" "ring_buf.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES espressif__cjson esp_wifi nvs_flash esp_event lwip protocol_examples_common)
