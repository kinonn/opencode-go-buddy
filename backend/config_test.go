package main

import (
	"encoding/json"
	"testing"
	"time"
)

func TestDefaultSettingsJSON(t *testing.T) {
	s := DefaultSettings()
	got, err := s.JSON()
	if err != nil {
		t.Fatalf("JSON: %v", err)
	}
	want := `{"go_poll_interval_s":60,"console_poll_interval_s":300,"pause_start":"00:00:00","pause_end":"09:00:00"}`
	if string(got) != want {
		t.Fatalf("config JSON = %s, want %s", got, want)
	}
}

func TestPausedAtLocalTimezone(t *testing.T) {
	loc := time.FixedZone("UTC+8", 8*3600)
	s := DefaultSettings()
	cases := []struct {
		name string
		at   time.Time
		want bool
	}{
		{"local midnight", time.Date(2026, 12, 20, 0, 0, 0, 0, loc), true},
		{"before end", time.Date(2026, 12, 20, 8, 59, 59, 0, loc), true},
		{"at end", time.Date(2026, 12, 20, 9, 0, 0, 0, loc), false},
		{"midday", time.Date(2026, 12, 20, 12, 0, 0, 0, loc), false},
		{"utc instant local midnight", time.Date(2026, 12, 19, 16, 0, 0, 0, time.UTC), true},
		{"utc instant local 9am", time.Date(2026, 12, 20, 1, 0, 0, 0, time.UTC), false},
	}
	for _, tc := range cases {
		if got := s.PausedAt(tc.at, loc); got != tc.want {
			t.Errorf("%s: PausedAt = %v, want %v", tc.name, got, tc.want)
		}
	}
}

func TestPausedAtCrossMidnightAndDisabled(t *testing.T) {
	loc := time.UTC
	s := Settings{GoPollIntervalS: 60, ConsolePollIntervalS: 300, PauseStart: "23:00:00", PauseEnd: "07:00:00"}
	for _, tc := range []struct {
		hour, minute int
		want         bool
	}{
		{22, 59, false}, {23, 0, true}, {2, 0, true}, {6, 59, true}, {7, 0, false}, {12, 0, false},
	} {
		at := time.Date(2026, 12, 20, tc.hour, tc.minute, 0, 0, loc)
		if got := s.PausedAt(at, loc); got != tc.want {
			t.Errorf("%02d:%02d: PausedAt = %v, want %v", tc.hour, tc.minute, got, tc.want)
		}
	}
	disabled := Settings{GoPollIntervalS: 60, ConsolePollIntervalS: 300, PauseStart: "08:00:00", PauseEnd: "08:00:00"}
	for _, hour := range []int{0, 8, 12, 23} {
		if disabled.PausedAt(time.Date(2026, 12, 20, hour, 0, 0, 0, loc), loc) {
			t.Errorf("equal start/end should disable pause; hour %d paused", hour)
		}
	}
}

func TestParseConfigPatch(t *testing.T) {
	base := DefaultSettings()
	got, err := ParseConfigPatch([]byte(`{"go_poll_interval_s":30,"console_poll_interval_s":120,"pause_start":"23:30","pause_end":"7:15"}`), base)
	if err != nil {
		t.Fatalf("ParseConfigPatch: %v", err)
	}
	if got.GoPollIntervalS != 30 || got.ConsolePollIntervalS != 120 {
		t.Fatalf("intervals = %d/%d", got.GoPollIntervalS, got.ConsolePollIntervalS)
	}
	if got.PauseStart != "23:30:00" || got.PauseEnd != "07:15:00" {
		t.Fatalf("pause = %q/%q", got.PauseStart, got.PauseEnd)
	}

	partial, err := ParseConfigPatch([]byte(`{"pause_end":"06:00:00"}`), base)
	if err != nil {
		t.Fatalf("partial: %v", err)
	}
	if partial.GoPollIntervalS != 60 || partial.ConsolePollIntervalS != 300 || partial.PauseStart != "00:00:00" || partial.PauseEnd != "06:00:00" {
		t.Fatalf("partial result = %+v", partial)
	}

	bad := []string{
		`{}`,
		`{"unknown":1}`,
		`{"go_poll_interval_s":9}`,
		`{"go_poll_interval_s":3601}`,
		`{"console_poll_interval_s":9}`,
		`{"console_poll_interval_s":3601}`,
		`{"go_poll_interval_s":30.5}`,
		`{"go_poll_interval_s":"30"}`,
		`{"go_poll_interval_s":30,"pause_start":"bad"}`,
		`{"pause_start":"24:00"}`,
		`{"pause_start":"12:60"}`,
		`{"pause_start":123}`,
		`not json`,
		`[]`,
	}
	for _, payload := range bad {
		if _, err := ParseConfigPatch([]byte(payload), base); err == nil {
			t.Errorf("expected error for %s", payload)
		}
	}
	if base.PauseEnd != "09:00:00" || base.GoPollIntervalS != 60 {
		t.Fatalf("base mutated: %+v", base)
	}
}

func TestDefaultSettingsFromEnv(t *testing.T) {
	empty := func(string) string { return "" }
	s, err := DefaultSettingsFromEnv(empty)
	if err != nil {
		t.Fatalf("defaults: %v", err)
	}
	if s != DefaultSettings() {
		t.Fatalf("defaults = %+v", s)
	}
	env := map[string]string{
		"GO_POLL_INTERVAL":      "45s",
		"CONSOLE_POLL_INTERVAL": "600",
		"PAUSE_START":           "22:30",
		"PAUSE_END":             "6:15",
	}
	s, err = DefaultSettingsFromEnv(func(k string) string { return env[k] })
	if err != nil {
		t.Fatalf("env: %v", err)
	}
	if s.GoPollIntervalS != 45 || s.ConsolePollIntervalS != 600 || s.PauseStart != "22:30:00" || s.PauseEnd != "06:15:00" {
		t.Fatalf("env settings = %+v", s)
	}
	env["GO_POLL_INTERVAL"] = "0s"
	if _, err := DefaultSettingsFromEnv(func(k string) string { return env[k] }); err == nil {
		t.Fatal("expected invalid env interval error")
	}
}

func TestConfigJSONRoundTripPatch(t *testing.T) {
	s := Settings{GoPollIntervalS: 30, ConsolePollIntervalS: 120, PauseStart: "23:30:00", PauseEnd: "07:15:00"}
	raw, err := s.JSON()
	if err != nil {
		t.Fatal(err)
	}
	var payload map[string]any
	if err := json.Unmarshal(raw, &payload); err != nil {
		t.Fatal(err)
	}
	back, err := ParseConfigPatch(raw, DefaultSettings())
	if err != nil {
		t.Fatal(err)
	}
	if back != s {
		t.Fatalf("roundtrip = %+v, want %+v", back, s)
	}
}
