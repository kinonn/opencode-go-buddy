package main

import (
	"bytes"
	"encoding/json"
	"time"
)

type MeterState struct {
	Percent  int       `json:"percent"`
	ResetsAt time.Time `json:"resets_at"`
}

type GoState struct {
	Rolling MeterState `json:"rolling"`
	Weekly  MeterState `json:"weekly"`
	Monthly MeterState `json:"monthly"`
}

type BillingState struct {
	PeriodStart    time.Time `json:"period_start"`
	PeriodReset    time.Time `json:"period_reset"`
	CostMicroCents uint64    `json:"cost_micro_cents"`
	Requests       uint64    `json:"requests"`
	Tokens         uint64    `json:"tokens"`
}

type APIKeyUsage struct {
	Name           string  `json:"name"`
	SharePercent   int     `json:"share_percent"`
	CostMicroCents uint64  `json:"cost_micro_cents"`
	CostUSD        float64 `json:"cost_usd"`
	Tokens         uint64  `json:"tokens"`
}

// State is the canonical, normalized data published on the retained state
// topic. Sections are only present once their source has produced data.
type State struct {
	Go      *GoState       `json:"go,omitempty"`
	Billing *BillingState  `json:"billing,omitempty"`
	APIKeys *[]APIKeyUsage `json:"api_keys,omitempty"`
}

func (s State) Empty() bool {
	return s.Go == nil && s.Billing == nil && s.APIKeys == nil
}

func (s State) JSON() ([]byte, error) {
	return json.Marshal(s)
}

type SourceState string

const (
	SourceOK    SourceState = "ok"
	SourceStale SourceState = "stale"
	SourceAuth  SourceState = "auth"
)

type SourceStatus struct {
	State SourceState `json:"state"`
	Code  int         `json:"code"`
}

type Status struct {
	Go    SourceStatus `json:"go"`
	Stats SourceStatus `json:"stats"`
	Keys  SourceStatus `json:"keys"`
}

func (s Status) JSON() ([]byte, error) {
	return json.Marshal(s)
}

func sourceAvailability(s SourceStatus) string {
	if s.State == SourceOK {
		return "online"
	}
	return "offline"
}

// ChangeTracker publishes a payload only when it differs from the last one.
type ChangeTracker struct {
	have bool
	last []byte
}

func (t *ChangeTracker) Update(payload []byte) bool {
	if len(payload) == 0 {
		return false
	}
	if t.have && bytes.Equal(t.last, payload) {
		return false
	}
	t.have = true
	t.last = append(t.last[:0], payload...)
	return true
}

func (t *ChangeTracker) Reset() {
	t.have = false
	t.last = nil
}
