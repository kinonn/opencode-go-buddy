package main

import (
	"encoding/json"
	"strings"
	"testing"
)

func TestDiscoveryMessages(t *testing.T) {
	cfg := DiscoveryConfig{
		Prefix:     "homeassistant",
		BaseTopic:  "opencode-go-buddy",
		NodeID:     "opencode_go_buddy",
		DeviceName: "OpenCode Go Buddy",
		Version:    "test",
	}
	msgs := cfg.Messages()
	byTopic := make(map[string]map[string]any)
	for _, msg := range msgs {
		var payload map[string]any
		if err := json.Unmarshal(msg.Payload, &payload); err != nil {
			t.Fatalf("invalid JSON for %s: %v", msg.Topic, err)
		}
		byTopic[msg.Topic] = payload
	}
	if len(msgs) != 16 {
		t.Fatalf("messages = %d, want 16", len(msgs))
	}

	goUsage := byTopic["homeassistant/sensor/opencode_go_buddy/go_5h_usage/config"]
	if goUsage == nil {
		t.Fatal("missing go_5h_usage discovery config")
	}
	if goUsage["state_topic"] != "opencode-go-buddy/state" || goUsage["value_template"] != "{{ value_json.go.rolling.percent }}" ||
		goUsage["unit_of_measurement"] != "%" || goUsage["unique_id"] != "opencode_go_buddy_go_5h_usage" {
		t.Fatalf("go_5h_usage payload = %#v", goUsage)
	}
	availability, ok := goUsage["availability"].([]any)
	if !ok || len(availability) != 2 {
		t.Fatalf("availability = %#v", goUsage["availability"])
	}

	reset := byTopic["homeassistant/sensor/opencode_go_buddy/go_monthly_reset/config"]
	if reset == nil || reset["device_class"] != "timestamp" || reset["value_template"] != "{{ value_json.go.monthly.resets_at }}" {
		t.Fatalf("go_monthly_reset = %#v", reset)
	}

	billingCost := byTopic["homeassistant/sensor/opencode_go_buddy/billing_cost/config"]
	if billingCost == nil || billingCost["unit_of_measurement"] != "USD" || billingCost["device_class"] != "monetary" {
		t.Fatalf("billing_cost = %#v", billingCost)
	}
	if !strings.Contains(billingCost["value_template"].(string), "cost_micro_cents") {
		t.Fatalf("billing_cost template = %v", billingCost["value_template"])
	}

	keys := byTopic["homeassistant/sensor/opencode_go_buddy/api_keys/config"]
	if keys == nil || keys["unit_of_measurement"] != "%" {
		t.Fatalf("api_keys config = %#v", keys)
	}
	if keys["json_attributes_topic"] != "opencode-go-buddy/state" || !strings.Contains(keys["json_attributes_template"].(string), "keys") {
		t.Fatalf("api_keys attrs = %#v", keys)
	}

	goInterval := byTopic["homeassistant/number/opencode_go_buddy/go_poll_interval/config"]
	if goInterval == nil || goInterval["command_topic"] != "opencode-go-buddy/config/set" ||
		goInterval["state_topic"] != "opencode-go-buddy/config" || goInterval["min"] != float64(10) ||
		goInterval["max"] != float64(3600) || goInterval["unit_of_measurement"] != "s" {
		t.Fatalf("go_poll_interval = %#v", goInterval)
	}
	if !strings.Contains(goInterval["command_template"].(string), "go_poll_interval_s") {
		t.Fatalf("go_poll_interval command template = %v", goInterval["command_template"])
	}

	pauseStart := byTopic["homeassistant/time/opencode_go_buddy/pause_start/config"]
	if pauseStart == nil || pauseStart["command_topic"] != "opencode-go-buddy/config/set" ||
		pauseStart["state_topic"] != "opencode-go-buddy/config" ||
		!strings.Contains(pauseStart["command_template"].(string), "pause_start") {
		t.Fatalf("pause_start = %#v", pauseStart)
	}

	device, ok := goUsage["device"].(map[string]any)
	if !ok || device["name"] != "OpenCode Go Buddy" {
		t.Fatalf("device = %#v", goUsage["device"])
	}
	origin, ok := goUsage["origin"].(map[string]any)
	if !ok || origin["name"] != "opencode-go-buddy" {
		t.Fatalf("origin = %#v", goUsage["origin"])
	}
}
