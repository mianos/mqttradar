#pragma once

#include <memory>
#include <vector>

#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "esp_timer.h"

#include "RadarSensor.h"      // ldradar component: RadarSensor / EventProc / Value / Range
#include "Ld2450Decoder.h"    // mianesp component: the shared frame decoder

// HLK-LD2450 multi-target tracking radar driver.
//
// Unlike the LD1125 (ASCII "test mode" protocol at 115200), the LD2450 streams
// a fixed binary frame at 256000 baud: header AA FF 03 00, then 3 targets * 8
// bytes (x, y, speed, resolution, little-endian, sign in bit 15), then the
// trailer 55 CC. The byte-level state machine lives in mianesp
// (components/ld2450) so this device and the doorbell decode it identically;
// this class only owns the UART and turns frames into Range values (metres,
// km/h).
//
// The application owns UART configuration and driver install (see
// setupRadarUart in main.cpp) — this class only parses the byte stream, to
// match the ldradar component's LD1125 convention.
class LD2450 : public RadarSensor {
    uart_port_t uartPort;
    Ld2450Decoder decoder;
    uint32_t lastFrameUs = 0;

public:
    explicit LD2450(EventProc* event_processor, uart_port_t uart_port_in)
        : RadarSensor(event_processor), uartPort(uart_port_in) {}

    // Link health: a decoder that stops returning frames is a dead radar or a
    // pulled wire, which otherwise looks exactly like an empty room.
    uint32_t frames() const { return decoder.frames(); }
    uint32_t badFrames() const { return decoder.badFrames(); }
    uint32_t implausible() const { return decoder.implausible(); }
    uint32_t msSinceFrame() const {
        if (lastFrameUs == 0) return 0;
        const uint32_t nowUs = (uint32_t)(esp_timer_get_time() & 0xFFFFFFFF);
        return (nowUs - lastFrameUs) / 1000;
    }

    std::vector<std::unique_ptr<Value>> get_decoded_radar_data() override {
        uint8_t data[1024];
        int length = 0;

        std::vector<std::unique_ptr<Value>> valuesList;
        while (true) {
            if ((length = uart_read_bytes(uartPort, data, sizeof(data), 2 / portTICK_PERIOD_MS)) == 0) {
                break;
            }
            for (int i = 0; i < length; ++i) {
                std::vector<Ld2450Target> targets;
                if (decoder.feed(data[i], targets)) {
                    lastFrameUs = (uint32_t)(esp_timer_get_time() & 0xFFFFFFFF);
                    for (const auto& t : targets) {
                        valuesList.push_back(std::unique_ptr<Value>(
                            new Range(t.x, t.y, t.speedKmh, t.reference)));
                    }
                    return valuesList;
                }
            }
        }
        return valuesList;
    }
};
