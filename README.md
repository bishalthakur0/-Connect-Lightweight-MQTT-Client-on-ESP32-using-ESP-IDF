# µConnect – Lightweight MQTT Client on ESP32 using ESP-IDF

**Version**: 1.0
**Owner**: Bishal Thakur

## 1. Project Summary
µConnect is a lightweight embedded MQTT client written in pure C using ESP-IDF, without Arduino libraries. It enables an ESP32 device to collect sensor data, format it into structured packets, and publish it to a cloud MQTT broker (HiveMQ/AWS IoT/ThingsBoard) in real-time. The client also handles WiFi connectivity, reconnection logic, and QoS-based reliable messaging.

This project demonstrates embedded C, networking, protocol handling, RTOS concepts, and low-level debugging — perfectly aligned with device development roles.

## 2. Objectives
| Goal | Success Criteria |
| :-------------------------------- | :--------------------------------------------------- |
| Implement MQTT communication using C & ESP-IDF | Device publishes messages to MQTT broker |
| Use FreeRTOS multitasking | Separate tasks for WiFi, sensor reading, MQTT publish |
| Ensure reliable data transfer | Auto-reconnect on WiFi/MQTT drops |
| Show embedded efficiency | Static memory use, low CPU usage, minimal heap |

## 3. System Features

### 3.1 WiFi Connectivity Module
*   Connect to WiFi using ESP-IDF `esp_wifi.h`
*   Store SSID & password in NVS storage
*   Auto reconnect on WiFi failure
*   Events: `WIFI_EVENT_STA_START`, `WIFI_EVENT_STA_DISCONNECTED`, `IP_EVENT_STA_GOT_IP`
*   **Success**: Device stays online even after router reset.

### 3.2 MQTT Client Module (Pure ESP-IDF)
*   Uses ESP-IDF `esp-mqtt` library in C
*   Publishes sensor data at fixed interval (e.g., every 2 seconds)
*   Topic format: `/device/<device_id>/sensor/temp`
*   QoS level: 0 or 1
*   JSON structure: `{ "temp": 24.7, "humidity": 62, "device": "ESP32_01" }`
*   **Success**: Broker shows live messages.

### 3.3 Sensor Interface Module
*   Sensor: DHT11, DHT22, or LM35
*   Read raw sensor bits
*   Convert to calibrated values
*   Error handling for checksum failures
*   **Success**: Accurate values printed every cycle.

### 3.4 FreeRTOS Task Scheduler
| Task | Priority | Interval |
| :---------------- | :------- | :----------- |
| WiFi manager | High | Event-based |
| Sensor read task | Medium | Every 2 sec |
| MQTT publish | Medium | Every 2 sec |
| Watchdog | Low | Every 10 sec |
*   **Demonstrates real-time embedded design.**

### 3.5 Local Buffering (Optional)
*   If MQTT broker offline → store last N messages in RAM
*   Flush backlog when reconnected
*   **Real-world production feature.**

### 3.6 Debug Logging
*   Uses ESP-IDF logging system
*   Log MQTT events, failures, reconnect attempts
*   Memory & heap usage printed
*   **Recruiters love this.**

## 4. System Architecture
`[Sensors] → [Sensor Driver C code] → [FreeRTOS Queue] → [MQTT Publish Task]`
`                    ↑                                       ↓`
`               [WiFi Module] ← Events/Reconnect logic ← [MQTT Client]`

## 5. Hardware Requirements
| Component | Purpose |
| :---------------- | :-------------------------- |
| ESP32 Devkit | CPU + WiFi + Flash |
| DHT11 / DHT22 | Temperature/Humidity Sensor |
| USB Cable | Programming + Serial logs |
| 3.3V power supply | Device powering |

## 6. Software Requirements
*   ESP-IDF Framework
*   GCC Toolchain
*   Mosquitto / HiveMQ Broker
*   MQTT Dashboard (Node-RED / ThingsBoard)
*   VS Code / ESP-IDF Extension

## 7. Non-Functional Requirements
| Category | Requirement |
| :--------- | :------------------------------------ |
| Performance | ≤ 5% CPU usage |
| Memory | ≤ 70 KB RAM usage |
| Network | Reconnect in < 3 seconds |
| Reliability | No crash for 24 hours continuous publish |
| Security | MQTT username/password, optional TLS |

## 8. Test Scenarios
| Test Case | Expected Output |
| :-------------------- | :-------------------------------- |
| WiFi available | Device connects and publishes |
| WiFi lost | Auto reconnect |
| MQTT broker down | Queue data and retry |
| Wrong MQTT password | Log and retry |
| Sensor removed | Error message but device runs |

## 9. Deliverables
*   ✔ C Source Code (ESP-IDF)
*   ✔ README with setup commands
*   ✔ Serial logs screenshots
*   ✔ Cloud dashboard screenshot
*   ✔ Flow diagram
*   ✔ GitHub repository

## 10. Resume Description
Developed a pure-C MQTT client on ESP32 using ESP-IDF. Implemented WiFi event handlers, FreeRTOS tasks, sensor drivers, JSON encoding, and QoS-based publishing to HiveMQ broker. Added auto-reconnect, logging, and local buffering. Demonstrated embedded networking, memory-efficient C code, and real-time task scheduling.