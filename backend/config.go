package main

import (
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"strconv"
	"strings"
	"time"
)

const (
	MinPollIntervalS = 10
	MaxPollIntervalS = 3600
)

// Settings are the runtime controls persisted in the retained <base>/config
// topic and editable from Home Assistant.
type Settings struct {
	GoPollIntervalS      int    `json:"go_poll_interval_s"`
	ConsolePollIntervalS int    `json:"console_poll_interval_s"`
	PauseStart           string `json:"pause_start"`
	PauseEnd             string `json:"pause_end"`
}

func DefaultSettings() Settings {
	return Settings{
		GoPollIntervalS:      60,
		ConsolePollIntervalS: 300,
		PauseStart:           "00:00:00",
		PauseEnd:             "09:00:00",
	}
}

func (s Settings) JSON() ([]byte, error) {
	return json.Marshal(s)
}

// PausedAt reports whether the local wall clock in loc falls in [PauseStart,
// PauseEnd). Cross-midnight windows are supported; equal start/end disables
// the pause.
func (s Settings) PausedAt(t time.Time, loc *time.Location) bool {
	start, err := clockSeconds(s.PauseStart)
	if err != nil {
		return false
	}
	end, err := clockSeconds(s.PauseEnd)
	if err != nil {
		return false
	}
	if start == end {
		return false
	}
	local := t.In(loc)
	now := local.Hour()*3600 + local.Minute()*60 + local.Second()
	if start < end {
		return now >= start && now < end
	}
	return now >= start || now < end
}

func clockSeconds(text string) (int, error) {
	parts := strings.Split(text, ":")
	if len(parts) != 2 && len(parts) != 3 {
		return 0, fmt.Errorf("invalid time %q", text)
	}
	values := [3]int{}
	for i, part := range parts {
		if len(part) < 1 || len(part) > 2 {
			return 0, fmt.Errorf("invalid time %q", text)
		}
		for j := 0; j < len(part); j++ {
			if part[j] < '0' || part[j] > '9' {
				return 0, fmt.Errorf("invalid time %q", text)
			}
		}
		n, err := strconv.Atoi(part)
		if err != nil {
			return 0, fmt.Errorf("invalid time %q", text)
		}
		values[i] = n
	}
	hour, minute, second := values[0], values[1], values[2]
	if hour > 23 || minute > 59 || second > 59 {
		return 0, fmt.Errorf("invalid time %q", text)
	}
	return hour*3600 + minute*60 + second, nil
}

func normalizeClock(text string) (string, error) {
	sec, err := clockSeconds(text)
	if err != nil {
		return "", err
	}
	return fmt.Sprintf("%02d:%02d:%02d", sec/3600, (sec%3600)/60, sec%60), nil
}

func validateInterval(name string, seconds int) error {
	if seconds < MinPollIntervalS || seconds > MaxPollIntervalS {
		return fmt.Errorf("%s must be between %d and %d seconds", name, MinPollIntervalS, MaxPollIntervalS)
	}
	return nil
}

func parseIntervalEnv(name, text string) (int, error) {
	text = strings.TrimSpace(text)
	seconds := 0
	if d, err := time.ParseDuration(text); err == nil {
		if d%time.Second != 0 {
			return 0, fmt.Errorf("%s must be a whole number of seconds", name)
		}
		seconds = int(d / time.Second)
	} else if n, convErr := strconv.Atoi(text); convErr == nil {
		seconds = n
	} else {
		return 0, fmt.Errorf("%s is not a valid interval", name)
	}
	if err := validateInterval(name, seconds); err != nil {
		return 0, err
	}
	return seconds, nil
}

// ParseConfigPatch applies a JSON object containing any subset of the config
// fields on top of base. Unknown fields and invalid values are rejected without
// mutating base.
func ParseConfigPatch(payload []byte, base Settings) (Settings, error) {
	var raw struct {
		GoPollIntervalS      *int    `json:"go_poll_interval_s"`
		ConsolePollIntervalS *int    `json:"console_poll_interval_s"`
		PauseStart           *string `json:"pause_start"`
		PauseEnd             *string `json:"pause_end"`
	}
	dec := json.NewDecoder(bytes.NewReader(payload))
	dec.DisallowUnknownFields()
	if err := dec.Decode(&raw); err != nil {
		return base, err
	}
	var trailing any
	if err := dec.Decode(&trailing); err != io.EOF {
		if err == nil {
			return base, errors.New("trailing JSON data")
		}
		return base, err
	}

	out := base
	changed := false
	if raw.GoPollIntervalS != nil {
		if err := validateInterval("go_poll_interval_s", *raw.GoPollIntervalS); err != nil {
			return base, err
		}
		out.GoPollIntervalS = *raw.GoPollIntervalS
		changed = true
	}
	if raw.ConsolePollIntervalS != nil {
		if err := validateInterval("console_poll_interval_s", *raw.ConsolePollIntervalS); err != nil {
			return base, err
		}
		out.ConsolePollIntervalS = *raw.ConsolePollIntervalS
		changed = true
	}
	if raw.PauseStart != nil {
		clock, err := normalizeClock(*raw.PauseStart)
		if err != nil {
			return base, err
		}
		out.PauseStart = clock
		changed = true
	}
	if raw.PauseEnd != nil {
		clock, err := normalizeClock(*raw.PauseEnd)
		if err != nil {
			return base, err
		}
		out.PauseEnd = clock
		changed = true
	}
	if !changed {
		return base, errors.New("config patch has no fields")
	}
	return out, nil
}

func DefaultSettingsFromEnv(getenv func(string) string) (Settings, error) {
	s := DefaultSettings()
	if v := strings.TrimSpace(getenv("GO_POLL_INTERVAL")); v != "" {
		seconds, err := parseIntervalEnv("GO_POLL_INTERVAL", v)
		if err != nil {
			return DefaultSettings(), err
		}
		s.GoPollIntervalS = seconds
	}
	if v := strings.TrimSpace(getenv("CONSOLE_POLL_INTERVAL")); v != "" {
		seconds, err := parseIntervalEnv("CONSOLE_POLL_INTERVAL", v)
		if err != nil {
			return DefaultSettings(), err
		}
		s.ConsolePollIntervalS = seconds
	}
	if v := strings.TrimSpace(getenv("PAUSE_START")); v != "" {
		clock, err := normalizeClock(v)
		if err != nil {
			return DefaultSettings(), errors.New("PAUSE_START is not a valid HH:MM time")
		}
		s.PauseStart = clock
	}
	if v := strings.TrimSpace(getenv("PAUSE_END")); v != "" {
		clock, err := normalizeClock(v)
		if err != nil {
			return DefaultSettings(), errors.New("PAUSE_END is not a valid HH:MM time")
		}
		s.PauseEnd = clock
	}
	return s, nil
}
