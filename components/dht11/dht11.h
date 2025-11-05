#ifndef DHT11_H_
#define DHT11_H_

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    DHT11_OK,
    DHT11_CRC_ERROR,
    DHT11_TIMEOUT_ERROR
} DHT11_Status_t;

typedef struct {
    uint8_t humidity_int;
    uint8_t humidity_dec;
    uint8_t temperature_int;
    uint8_t temperature_dec;
    uint8_t checksum;
    DHT11_Status_t status;
} DHT11_data_t;

void dht11_init();
DHT11_data_t dht11_read_data();

#endif /* DHT11_H_ */