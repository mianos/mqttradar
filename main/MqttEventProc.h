#pragma once
#include <string>
#include "Events.h"
#include "Settings.h"
#include "MqttClient.h"
#include "JsonWrapper.h"
#include "esp_timer.h"
#include "esp_log.h"

class MqttEventProc : public EventProc {
public:
    MqttEventProc(Settings& settings_in, MqttClient& mqtt_in)
        : settings(settings_in), mqtt(mqtt_in), lastPresenceMs(0) {}

    void Detected(Value* value_ptr) override {
        if (!presenceDue()) return;
        JsonWrapper doc;
        doc.AddItem("event", std::string("detected"));
        if (value_ptr) {
            value_ptr->toJson(doc);
        }
        doc.AddTime();
        publishLogged(topicRadar(), doc.ToString());
    }

    void Cleared() override {
        if (!presenceDue()) return;
        JsonWrapper doc;
        doc.AddItem("event", std::string("cleared"));
        doc.AddTime();
        publishLogged(topicRadar(), doc.ToString());
    }

    // Tracking disabled per request
    void TrackingUpdate(Value* /*value_ptr*/) override {
        return;
    }

    void PresenceUpdate(Value* value_ptr) override {
        if (!presenceDue()) return;
        JsonWrapper doc;
        doc.AddItem("event", std::string("presence"));
        if (value_ptr) {
            value_ptr->toJson(doc);
        }
        doc.AddTime();
        publishLogged(topicRadar(), doc.ToString());
    }

private:
    Settings& settings;
    MqttClient& mqtt;
    uint32_t lastPresenceMs;

    // A flickering target can produce detected/cleared/presence events every
    // frame. All three share one interval so the broker and the ESP-MQTT
    // outbox are not flooded; <= 0 disables presence events on this device.
    bool presenceDue() {
        const int periodSec = settings.presencePeriodSec;
        if (periodSec <= 0) return false;
        const uint32_t nowMs = static_cast<uint32_t>(esp_timer_get_time() / 1000);
        const uint32_t requiredMs = static_cast<uint32_t>(periodSec) * 1000U;
        if (lastPresenceMs != 0 && (nowMs - lastPresenceMs) < requiredMs) return false;
        lastPresenceMs = nowMs;
        return true;
    }

    static constexpr const char* TAG = "MqttEventProc";

    std::string topicRadar() const {
        return "tele/" + settings.sensorName + "/radar";
    }

    void publishLogged(const std::string& topic, const std::string& payload) {
        ESP_LOGI(TAG, "publish %s %s", topic.c_str(), payload.c_str());
        mqtt.publish(topic, payload);
    }
};
