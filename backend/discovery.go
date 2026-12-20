package main

import "encoding/json"

type DiscoveryMessage struct {
	Topic   string
	Payload []byte
}

type DiscoveryConfig struct {
	Prefix     string
	BaseTopic  string
	NodeID     string
	DeviceName string
	Version    string
}

func (c DiscoveryConfig) availability(source string) []map[string]any {
	topics := []string{c.BaseTopic + "/availability"}
	if source != "" {
		topics = append(topics, c.BaseTopic+"/availability/"+source)
	}
	out := make([]map[string]any, 0, len(topics))
	for _, topic := range topics {
		out = append(out, map[string]any{
			"topic":                 topic,
			"payload_available":     "online",
			"payload_not_available": "offline",
		})
	}
	return out
}

func (c DiscoveryConfig) basePayload(name, objectID, availabilitySource string) map[string]any {
	return map[string]any{
		"name":              name,
		"unique_id":         c.NodeID + "_" + objectID,
		"availability":      c.availability(availabilitySource),
		"availability_mode": "all",
		"device": map[string]any{
			"identifiers":  []string{c.NodeID},
			"name":         c.DeviceName,
			"manufacturer": "opencode-go-buddy",
			"model":        "MQTT backend",
			"sw_version":   c.Version,
		},
		"origin": map[string]any{
			"name":       "opencode-go-buddy",
			"sw_version": c.Version,
		},
	}
}

func (c DiscoveryConfig) message(component, objectID string, payload map[string]any) DiscoveryMessage {
	payload["platform"] = component
	raw, err := json.Marshal(payload)
	if err != nil {
		// Payloads are plain maps/strings/numbers; marshal cannot fail.
		panic(err)
	}
	return DiscoveryMessage{
		Topic:   c.Prefix + "/" + component + "/" + c.NodeID + "/" + objectID + "/config",
		Payload: raw,
	}
}

func (c DiscoveryConfig) sensor(objectID, name, availabilitySource string, extra map[string]any) DiscoveryMessage {
	payload := c.basePayload(name, objectID, availabilitySource)
	payload["state_topic"] = c.BaseTopic + "/state"
	for k, v := range extra {
		payload[k] = v
	}
	return c.message("sensor", objectID, payload)
}

func (c DiscoveryConfig) number(objectID, name, field, unit string) DiscoveryMessage {
	payload := c.basePayload(name, objectID, "")
	payload["state_topic"] = c.BaseTopic + "/config"
	payload["command_topic"] = c.BaseTopic + "/config/set"
	payload["value_template"] = "{{ value_json." + field + " }}"
	payload["command_template"] = `{"` + field + `": {{ value | int }}}`
	payload["min"] = MinPollIntervalS
	payload["max"] = MaxPollIntervalS
	payload["step"] = 1
	payload["unit_of_measurement"] = unit
	payload["mode"] = "box"
	payload["icon"] = "mdi:timer-outline"
	return c.message("number", objectID, payload)
}

func (c DiscoveryConfig) timeEntity(objectID, name, field, icon string) DiscoveryMessage {
	payload := c.basePayload(name, objectID, "")
	payload["state_topic"] = c.BaseTopic + "/config"
	payload["command_topic"] = c.BaseTopic + "/config/set"
	payload["value_template"] = "{{ value_json." + field + " }}"
	payload["command_template"] = `{"` + field + `": "{{ value.isoformat() }}"}`
	payload["icon"] = icon
	return c.message("time", objectID, payload)
}

// Messages returns the retained Home Assistant MQTT Discovery configs for all
// fixed sensors, the API-key breakdown sensor and the runtime controls.
func (c DiscoveryConfig) Messages() []DiscoveryMessage {
	// Keep explicit order for stable discovery output.
	msgs := []DiscoveryMessage{
		c.sensor("go_5h_usage", "Go 5-hour Usage", "go", map[string]any{
			"value_template":      "{{ value_json.go.rolling.percent }}",
			"unit_of_measurement": "%",
			"state_class":         "measurement",
			"icon":                "mdi:gauge",
		}),
		c.sensor("go_weekly_usage", "Go Weekly Usage", "go", map[string]any{
			"value_template":      "{{ value_json.go.weekly.percent }}",
			"unit_of_measurement": "%",
			"state_class":         "measurement",
			"icon":                "mdi:gauge",
		}),
		c.sensor("go_monthly_usage", "Go Monthly Usage", "go", map[string]any{
			"value_template":      "{{ value_json.go.monthly.percent }}",
			"unit_of_measurement": "%",
			"state_class":         "measurement",
			"icon":                "mdi:gauge",
		}),
		c.sensor("go_5h_reset", "Go 5-hour Reset", "go", map[string]any{
			"value_template": "{{ value_json.go.rolling.resets_at }}",
			"device_class":   "timestamp",
		}),
		c.sensor("go_weekly_reset", "Go Weekly Reset", "go", map[string]any{
			"value_template": "{{ value_json.go.weekly.resets_at }}",
			"device_class":   "timestamp",
		}),
		c.sensor("go_monthly_reset", "Go Monthly Reset", "go", map[string]any{
			"value_template": "{{ value_json.go.monthly.resets_at }}",
			"device_class":   "timestamp",
		}),
		c.sensor("billing_cost", "Go Billing Period Cost", "billing", map[string]any{
			"value_template":      "{{ value_json.billing.cost_micro_cents | float(0) / 100000000 }}",
			"unit_of_measurement": "USD",
			"device_class":        "monetary",
			"state_class":         "total_increasing",
			"icon":                "mdi:currency-usd",
		}),
		c.sensor("billing_requests", "Go Billing Period Requests", "billing", map[string]any{
			"value_template": "{{ value_json.billing.requests }}",
			"state_class":    "total_increasing",
			"icon":           "mdi:counter",
		}),
		c.sensor("billing_tokens", "Go Billing Period Tokens", "billing", map[string]any{
			"value_template": "{{ value_json.billing.tokens }}",
			"state_class":    "total_increasing",
			"icon":           "mdi:counter",
		}),
		c.sensor("billing_period_start", "Go Billing Period Start", "billing", map[string]any{
			"value_template": "{{ value_json.billing.period_start }}",
			"device_class":   "timestamp",
		}),
		c.sensor("billing_period_reset", "Go Billing Period Reset", "billing", map[string]any{
			"value_template": "{{ value_json.billing.period_reset }}",
			"device_class":   "timestamp",
		}),
		c.sensor("api_keys", "Go API Key Usage Share", "keys", map[string]any{
			"value_template":           `{% set keys = value_json.api_keys | default([]) %}{{ keys[0].share_percent if keys else 0 }}`,
			"json_attributes_topic":    c.BaseTopic + "/state",
			"json_attributes_template": `{% set keys = value_json.api_keys | default([]) %}{"top_key": {{ (keys[0].name if keys else "") | tojson }}, "keys": {{ keys | tojson }}}`,
			"unit_of_measurement":      "%",
			"state_class":              "measurement",
			"icon":                     "mdi:key-variant",
		}),
		c.number("go_poll_interval", "Go Poll Interval", "go_poll_interval_s", "s"),
		c.number("console_poll_interval", "Console Poll Interval", "console_poll_interval_s", "s"),
		c.timeEntity("pause_start", "Polling Pause Start", "pause_start", "mdi:clock-start"),
		c.timeEntity("pause_end", "Polling Pause End", "pause_end", "mdi:clock-end"),
	}
	return msgs
}
