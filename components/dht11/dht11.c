#include <stdio.h>
#include "esp_log.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "dht11.h"

static const char *TAG = "DHT11";

#define DHT11_PIN GPIO_NUM_4 // Example GPIO pin, change as needed

void dht11_init()
{
    gpio_reset_pin(DHT11_PIN);
}

DHT11_data_t dht11_read_data()
{
    DHT11_data_t data = {0, 0, 0, 0, 0, DHT11_CRC_ERROR};
    uint8_t dht_data[5] = {0, 0, 0, 0, 0};
    uint8_t last_state = 1;
    uint8_t counter = 0;
    uint8_t j = 0, i;

    // Send start signal
    gpio_set_direction(DHT11_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(DHT11_PIN, 0);
    ets_delay_us(18000);
    gpio_set_level(DHT11_PIN, 1);
    ets_delay_us(40);
    gpio_set_direction(DHT11_PIN, GPIO_MODE_INPUT);

    // Acknowledge signal
    for (i = 0; i < 85; i++) {
        counter = 0;
        while (gpio_get_level(DHT11_PIN) == last_state) {
            counter++;
            ets_delay_us(1);
            if (counter == 255) break;
        }
        last_state = gpio_get_level(DHT11_PIN);
        if (counter == 255) break;

        // Ignore first 3 transitions
        if ((i >= 4) && (i % 2 == 0)) {
            dht_data[j / 8] <<= 1;
            if (counter > 16) {
                dht_data[j / 8] |= 1;
            }
            j++;
        }
    }

    if (j >= 40 && dht_data[4] == ((dht_data[0] + dht_data[1] + dht_data[2] + dht_data[3]) & 0xFF)) {
        data.humidity_int = dht_data[0];
        data.humidity_dec = dht_data[1];
        data.temperature_int = dht_data[2];
        data.temperature_dec = dht_data[3];
        data.status = DHT11_OK;
    } else {
        data.status = DHT11_CRC_ERROR;
    }

    return data;
}