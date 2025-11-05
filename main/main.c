#include <stdio.h>
#include "esp_log.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/err.h"
#include "lwip/sys.h"
#include "mqtt_client.h"
#include "dht11.h"
#include "cJSON.h"
#include "freertos/semphr.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_task_wdt.h"

static DHT11_data_t dht11_last_data;
static SemaphoreHandle_t dht11_data_mutex;

// Structure for buffered MQTT messages
typedef struct {
    char topic[100];
    char payload[200];
    int qos;
} mqtt_buffered_message_t;

// Queue for buffered MQTT messages
static QueueHandle_t mqtt_buffer_queue;

#define EXAMPLE_ESP_WIFI_SSID      "YOUR_SSID"
#define EXAMPLE_ESP_WIFI_PASS      "YOUR_PASSWORD"
#define NVS_NAMESPACE "storage"

static const char *TAG = "WIFI_NVS";

// Function to save WiFi credentials to NVS
void save_wifi_credentials(const char *ssid, const char *password)
{
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &my_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Error (%s) opening NVS handle!", esp_err_to_name(err));
    } else {
        nvs_set_str(my_handle, "ssid", ssid);
        nvs_set_str(my_handle, "password", password);
        nvs_commit(my_handle);
        nvs_close(my_handle);
        ESP_LOGI(TAG, "WiFi credentials saved to NVS");
    }
}

// Function to load WiFi credentials from NVS
bool load_wifi_credentials(char *ssid, size_t ssid_len, char *password, size_t password_len)
{
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &my_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Error (%s) opening NVS handle!", esp_err_to_name(err));
        return false;
    }

    size_t required_size;
    err = nvs_get_str(my_handle, "ssid", NULL, &required_size);
    if (err == ESP_OK && required_size <= ssid_len) {
        nvs_get_str(my_handle, "ssid", ssid, &required_size);
    } else {
        nvs_close(my_handle);
        return false;
    }

    err = nvs_get_str(my_handle, "password", NULL, &required_size);
    if (err == ESP_OK && required_size <= password_len) {
        nvs_get_str(my_handle, "password", password, &required_size);
    } else {
        nvs_close(my_handle);
        return false;
    }

    nvs_close(my_handle);
    ESP_LOGI(TAG, "WiFi credentials loaded from NVS");
    return true;
}

static void event_handler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        ESP_LOGI("WiFi", "Wi-Fi disconnected, trying to reconnect...");
        esp_wifi_connect();
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI("WiFi", "Got IP address:" IPSTR, IP2STR(&event->ip_info.ip));
    }
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data) {
    ESP_LOGD(TAG, "Event dispatched from event loop base=%s, event_id=%" PRIi32, base, event_id);
    esp_mqtt_event_handle_t event = event_data;
    esp_mqtt_client_handle_t client = event->client;
    int msg_id;
    switch ((esp_mqtt_event_id_t)event_id) {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "MQTT_EVENT_CONNECTED");
            // Flush buffered messages
            mqtt_buffered_message_t buffered_msg;
            while (xQueueReceive(mqtt_buffer_queue, &buffered_msg, 0) == pdTRUE) {
                esp_mqtt_client_publish(client, buffered_msg.topic, buffered_msg.payload, 0, buffered_msg.qos, 0);
                ESP_LOGI(TAG, "Flushed buffered message: %s -> %s", buffered_msg.topic, buffered_msg.payload);
            }
            msg_id = esp_mqtt_client_publish(client, "/topic/qos1", "data_3", 0, 1, 0);
            ESP_LOGI(TAG, "sent publish successful, msg_id=%d", msg_id);

            msg_id = esp_mqtt_client_subscribe(client, "/topic/qos0", 0);
            ESP_LOGI(TAG, "sent subscribe successful, msg_id=%d", msg_id);

            msg_id = esp_mqtt_client_subscribe(client, "/topic/qos1", 1);
            ESP_LOGI(TAG, "sent subscribe successful, msg_id=%d", msg_id);

            msg_id = esp_mqtt_client_unsubscribe(client, "/topic/qos1");
            ESP_LOGI(TAG, "sent unsubscribe successful, msg_id=%d", msg_id);
            break;
        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "MQTT_EVENT_DISCONNECTED");
            break;

        case MQTT_EVENT_SUBSCRIBED:
            ESP_LOGI(TAG, "MQTT_EVENT_SUBSCRIBED, msg_id=%" PRIi32, event->msg_id);
            msg_id = esp_mqtt_client_publish(client, "/topic/qos0", "data", 0, 0, 0);
            ESP_LOGI(TAG, "sent publish successful, msg_id=%d", msg_id);
            break;
        case MQTT_EVENT_UNSUBSCRIBED:
            ESP_LOGI(TAG, "MQTT_EVENT_UNSUBSCRIBED, msg_id=%" PRIi32, event->msg_id);
            break;
        case MQTT_EVENT_PUBLISHED:
            ESP_LOGI(TAG, "MQTT_EVENT_PUBLISHED, msg_id=%" PRIi32, event->msg_id);
            break;
        case MQTT_EVENT_DATA:
            ESP_LOGI(TAG, "MQTT_EVENT_DATA");
            printf("TOPIC=%.*s\r\n", event->topic_len, event->topic);
            printf("DATA=%.*s\r\n", event->data_len, event->data);
            break;
        case MQTT_EVENT_ERROR:
            ESP_LOGI(TAG, "MQTT_EVENT_ERROR");
            if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
                ESP_LOGI(TAG, "Last error code reported from esp-tls: 0x%x", event->error_handle->esp_tls_last_esp_err);
                ESP_LOGI(TAG, "Last error code reported from mbedtls: 0x%x", event->error_handle->esp_tls_stack_err);
                ESP_LOGI(TAG, "Last error code reported from freertos: 0x%x", event->error_handle->esp_tls_cert_verify_flags);
            }
            break;
        default:
            ESP_LOGI(TAG, "Other event id:%d", event->event_id);
            break;
    }
}

static esp_mqtt_client_handle_t client = NULL;

void app_main(void)
{
    //Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    dht11_data_mutex = xSemaphoreCreateMutex();
    mqtt_buffer_queue = xQueueCreate(10, sizeof(mqtt_buffered_message_t)); // Buffer up to 10 messages

    ESP_LOGI("MAIN", "Hello, µConnect!");

    //Initialize TCP/IP stack
    ESP_ERROR_CHECK(esp_netif_init());

    //Create default event loop
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    //Create default WiFi station
    esp_netif_create_default_wifi_sta();

    //Initialize WiFi
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    //Set WiFi mode to station
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));

    //Register event handler
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL));

    char ssid[32];
    char password[64];

    if (!load_wifi_credentials(ssid, sizeof(ssid), password, sizeof(password))) {
        ESP_LOGW(TAG, "No WiFi credentials found in NVS. Using default.");
        strcpy(ssid, EXAMPLE_ESP_WIFI_SSID);
        strcpy(password, EXAMPLE_ESP_WIFI_PASS);
        save_wifi_credentials(ssid, password);
    }

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = "", // Will be set from NVS or default
            .password = "", // Will be set from NVS or default
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg = {
                .capable = true,
                .required = false
            },
        },
    };
    strcpy((char*)wifi_config.sta.ssid, ssid);
    strcpy((char*)wifi_config.sta.password, password);

    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));

    //Start WiFi
    ESP_ERROR_CHECK(esp_wifi_start());

    xTaskCreate(&wifi_manager_task, "wifi_manager_task", 4096, NULL, 5, NULL);

    dht11_init();
    xTaskCreate(&sensor_read_task, "sensor_read_task", 4096, NULL, 5, NULL);

    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = "mqtt://mqtt.eclipseprojects.io:1883", // Placeholder
        .credentials.username = "", // Placeholder
        .credentials.password = "", // Placeholder
    };

    client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, mqtt_event_handler, client);
    esp_mqtt_client_start(client);

    xTaskCreate(&mqtt_publish_task, "mqtt_publish_task", 4096, NULL, 5, client);
    xTaskCreate(&log_memory_task, "log_memory_task", 4096, NULL, 5, NULL);
    xTaskCreate(&watchdog_task, "watchdog_task", 2048, NULL, 1, NULL);
}

void watchdog_task(void *pvParameters)
{
    esp_task_wdt_add(NULL);
    for(;;)
    {
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(5000)); // Reset watchdog every 5 seconds
    }
}

void log_memory_task(void *pvParameters)
{
    for(;;)
    {
        ESP_LOGI("MEMORY", "Free heap: %d bytes, Minimum free heap: %d bytes", esp_get_free_heap_size(), esp_get_minimum_free_heap_size());
        vTaskDelay(pdMS_TO_TICKS(10000)); // Log every 10 seconds
    }
}

void wifi_manager_task(void *pvParameters)
{
    for(;;)
    {
        // WiFi management logic will go here
        vTaskDelay(pdMS_TO_TICKS(5000)); // Delay for 5 seconds
    }
}

void sensor_read_task(void *pvParameters)
{
    for(;;)
    {
        DHT11_data_t data = dht11_read_data();
        if (data.status == DHT11_OK) {
            ESP_LOGI("DHT11", "Humidity: %d.%d%%, Temperature: %d.%dC",
                     data.humidity_int, data.humidity_dec, data.temperature_int, data.temperature_dec);
            if (xSemaphoreTake(dht11_data_mutex, portMAX_DELAY) == pdTRUE) {
                dht11_last_data = data;
                xSemaphoreGive(dht11_data_mutex);
            }
        } else {
            ESP_LOGE("DHT11", "Error reading DHT11 sensor: %d", data.status);
        }
        vTaskDelay(pdMS_TO_TICKS(2000)); // Read every 2 seconds
    }
}

void mqtt_publish_task(void *pvParameters)
{
    esp_mqtt_client_handle_t client = (esp_mqtt_client_handle_t) pvParameters;
    char topic[100];
    char payload[200];
    const char *device_id = "ESP32_01"; // Example device ID

    for(;;)
    {
        if (xSemaphoreTake(dht11_data_mutex, portMAX_DELAY) == pdTRUE) {
            if (dht11_last_data.status == DHT11_OK) {
                cJSON *root = cJSON_CreateObject();
                cJSON_AddNumberToObject(root, "temp", (double)dht11_last_data.temperature_int + (double)dht11_last_data.temperature_dec / 10.0);
                cJSON_AddNumberToObject(root, "humidity", (double)dht11_last_data.humidity_int + (double)dht11_last_data.humidity_dec / 10.0);
                cJSON_AddStringToObject(root, "device", device_id);
                char *json_str = cJSON_Print(root);

                snprintf(topic, sizeof(topic), "/device/%s/sensor/temp", device_id);

                if (esp_mqtt_client_is_connected(client)) {
                    esp_mqtt_client_publish(client, topic, json_str, 0, 1, 0); // QoS 1
                    ESP_LOGI("MQTT_PUBLISH", "Published: %s -> %s", topic, json_str);
                } else {
                    mqtt_buffered_message_t msg;
                    strncpy(msg.topic, topic, sizeof(msg.topic) - 1);
                    msg.topic[sizeof(msg.topic) - 1] = '\0';
                    strncpy(msg.payload, json_str, sizeof(msg.payload) - 1);
                    msg.payload[sizeof(msg.payload) - 1] = '\0';
                    msg.qos = 1;
                    if (xQueueSend(mqtt_buffer_queue, &msg, 0) == pdPASS) {
                        ESP_LOGW("MQTT_PUBLISH", "MQTT client not connected, buffered message: %s -> %s", msg.topic, msg.payload);
                    } else {
                        ESP_LOGE("MQTT_PUBLISH", "MQTT buffer full, message dropped: %s -> %s", msg.topic, msg.payload);
                    }
                }

                cJSON_Delete(root);
                cJSON_Free(json_str);
            } else {
                ESP_LOGE("MQTT_PUBLISH", "Cannot publish, DHT11 data not OK: %d", dht11_last_data.status);
            }
            xSemaphoreGive(dht11_data_mutex);
        }
        vTaskDelay(pdMS_TO_TICKS(2000)); // Publish every 2 seconds
    }
}