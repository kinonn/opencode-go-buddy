package main

import (
	"strings"
	"testing"
	"time"
)

func TestStateJSONAndChangeTracker(t *testing.T) {
	empty := State{}
	if !empty.Empty() {
		t.Fatal("zero state should be empty")
	}
	if _, err := empty.JSON(); err != nil {
		t.Fatal(err)
	}
	raw, err := empty.JSON()
	if err != nil || string(raw) != `{}` {
		t.Fatalf("empty JSON = %s err %v", raw, err)
	}

	goState := GoState{
		Rolling: MeterState{Percent: 3, ResetsAt: time.Date(2026, 12, 19, 12, 0, 0, 0, time.UTC)},
		Weekly:  MeterState{Percent: 4, ResetsAt: time.Date(2026, 12, 21, 0, 0, 0, 0, time.UTC)},
		Monthly: MeterState{Percent: 2, ResetsAt: time.Date(2027, 1, 9, 0, 0, 0, 0, time.UTC)},
	}
	st := State{Go: &goState}
	raw, err = st.JSON()
	if err != nil {
		t.Fatal(err)
	}
	if strings.Contains(string(raw), `"billing"`) || strings.Contains(string(raw), `"api_keys"`) {
		t.Fatalf("partial state leaked empty sections: %s", raw)
	}
	if !strings.Contains(string(raw), `"rolling":{"percent":3,"resets_at":"2026-12-19T12:00:00Z"}`) {
		t.Fatalf("unexpected go JSON: %s", raw)
	}

	tracker := ChangeTracker{}
	if tracker.Update(nil) {
		t.Fatal("empty payload should not publish")
	}
	if !tracker.Update(raw) {
		t.Fatal("first non-empty payload should publish")
	}
	if tracker.Update(raw) {
		t.Fatal("identical payload should not publish")
	}
	goState.Rolling.Percent = 4
	raw2, _ := st.JSON()
	if !tracker.Update(raw2) {
		t.Fatal("changed payload should publish")
	}
}

func TestStateFullJSON(t *testing.T) {
	goState := GoState{
		Rolling: MeterState{Percent: 3, ResetsAt: time.Date(2026, 12, 19, 12, 0, 0, 0, time.UTC)},
		Weekly:  MeterState{Percent: 4, ResetsAt: time.Date(2026, 12, 21, 0, 0, 0, 0, time.UTC)},
		Monthly: MeterState{Percent: 2, ResetsAt: time.Date(2027, 1, 9, 0, 0, 0, 0, time.UTC)},
	}
	billing := BillingState{
		PeriodStart:    time.Date(2026, 12, 9, 0, 0, 0, 0, time.UTC),
		PeriodReset:    time.Date(2027, 1, 9, 0, 0, 0, 0, time.UTC),
		CostMicroCents: 1234000000,
		Requests:       4321,
		Tokens:         5678901,
	}
	keys := []APIKeyUsage{{Name: "Dev Laptop", SharePercent: 50, CostMicroCents: 1000000000, CostUSD: 10, Tokens: 50000000}}
	st := State{Go: &goState, Billing: &billing, APIKeys: &keys}
	raw, err := st.JSON()
	if err != nil {
		t.Fatal(err)
	}
	for _, want := range []string{
		`"period_start":"2026-12-09T00:00:00Z"`,
		`"period_reset":"2027-01-09T00:00:00Z"`,
		`"cost_micro_cents":1234000000`,
		`"requests":4321`,
		`"tokens":5678901`,
		`"api_keys":[{"name":"Dev Laptop","share_percent":50,"cost_micro_cents":1000000000,"cost_usd":10,"tokens":50000000}]`,
	} {
		if !strings.Contains(string(raw), want) {
			t.Errorf("state JSON missing %s: %s", want, raw)
		}
	}
}

func TestStatusJSONAndAvailability(t *testing.T) {
	st := Status{
		Go:    SourceStatus{State: SourceOK},
		Stats: SourceStatus{State: SourceStale},
		Keys:  SourceStatus{State: SourceAuth, Code: 403},
	}
	raw, err := st.JSON()
	if err != nil {
		t.Fatal(err)
	}
	want := `{"go":{"state":"ok","code":0},"stats":{"state":"stale","code":0},"keys":{"state":"auth","code":403}}`
	if string(raw) != want {
		t.Fatalf("status JSON = %s, want %s", raw, want)
	}
	if sourceAvailability(st.Go) != "online" || sourceAvailability(st.Stats) != "offline" || sourceAvailability(st.Keys) != "offline" {
		t.Fatal("unexpected availability payloads")
	}
}
