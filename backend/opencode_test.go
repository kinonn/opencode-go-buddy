package main

import (
	"context"
	"encoding/json"
	"math"
	"net/http"
	"net/http/httptest"
	"testing"
	"time"
)

func TestOneMonthBeforeUTCAndPeriodQueryDates(t *testing.T) {
	parse := func(s string) time.Time {
		t.Helper()
		v, err := time.Parse(time.RFC3339, s)
		if err != nil {
			t.Fatal(err)
		}
		return v
	}
	cases := []struct {
		reset  string
		expect string
	}{
		{"2027-01-09T00:00:00Z", "2026-12-09T00:00:00Z"},
		{"2027-03-31T23:59:59Z", "2027-02-28T23:59:59Z"},
		{"2027-01-31T00:00:00Z", "2026-12-31T00:00:00Z"},
		{"2028-03-31T12:00:00Z", "2028-02-29T12:00:00Z"},
		{"2027-05-31T12:00:00Z", "2027-04-30T12:00:00Z"},
	}
	for _, tc := range cases {
		got := OneMonthBeforeUTC(parse(tc.reset))
		want := parse(tc.expect)
		if !got.Equal(want) {
			t.Errorf("OneMonthBeforeUTC(%s) = %s, want %s", tc.reset, got.Format(time.RFC3339), tc.expect)
		}
	}

	start := parse("2026-12-09T00:00:00Z")
	reset := parse("2027-01-09T00:00:00Z")
	from, to := PeriodQueryDates(start, reset, parse("2026-12-19T12:00:00Z"))
	if from != "2026-12-09" || to != "2026-12-19" {
		t.Fatalf("mid-period dates = %s..%s", from, to)
	}
	from, to = PeriodQueryDates(start, reset, parse("2027-01-09T05:00:00Z"))
	if from != "2026-12-09" || to != "2027-01-08" {
		t.Fatalf("reset-day dates = %s..%s", from, to)
	}
	from, to = PeriodQueryDates(start, reset, parse("2027-01-10T00:00:00Z"))
	if from != "2026-12-09" || to != "2027-01-08" {
		t.Fatalf("after-reset dates = %s..%s", from, to)
	}
}

func TestFetchGoUsageNormalizationAndErrors(t *testing.T) {
	mux := http.NewServeMux()
	mux.HandleFunc("/inference/go/v1/usage", func(w http.ResponseWriter, r *http.Request) {
		if r.Header.Get("Authorization") != "Bearer go-key" {
			w.WriteHeader(401)
			return
		}
		w.Header().Set("Content-Type", "application/json")
		_, _ = w.Write([]byte(`{"usage":{
			"rolling":{"status":"ok","percent":3,"resetsAt":"2026-12-19T12:00:00.000Z"},
			"weekly":{"status":"rate-limited","percent":37,"resetsAt":"2026-12-21T00:00:00Z"},
			"monthly":{"status":"weird","percent":150.9,"resetsAt":"2027-01-09T00:00:00Z"}}}`))
	})
	srv := httptest.NewServer(mux)
	defer srv.Close()
	client := &OpenCodeClient{BaseURL: srv.URL, GoKey: "go-key", ConsoleKey: "console-key", HTTP: srv.Client()}
	got, srcErr := client.FetchGoUsage(context.Background())
	if srcErr != nil {
		t.Fatalf("FetchGoUsage: %v", srcErr)
	}
	if got.Rolling.Percent != 3 || got.Weekly.Percent != 100 || got.Monthly.Percent != 100 {
		t.Fatalf("percents = %d/%d/%d", got.Rolling.Percent, got.Weekly.Percent, got.Monthly.Percent)
	}
	if got.Rolling.ResetsAt.Format(time.RFC3339) != "2026-12-19T12:00:00Z" {
		t.Fatalf("rolling reset = %s", got.Rolling.ResetsAt)
	}
	if !got.Monthly.ResetsAt.Equal(time.Date(2027, 1, 9, 0, 0, 0, 0, time.UTC)) {
		t.Fatalf("monthly reset = %s", got.Monthly.ResetsAt)
	}

	bad := &OpenCodeClient{BaseURL: srv.URL, GoKey: "wrong", ConsoleKey: "c", HTTP: srv.Client()}
	_, srcErr = bad.FetchGoUsage(context.Background())
	if srcErr == nil || !srcErr.Auth || srcErr.Code != 401 {
		t.Fatalf("expected auth 401, got %#v", srcErr)
	}
}

func TestFetchGoUsageMalformed(t *testing.T) {
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		_, _ = w.Write([]byte(`{"usage":{"rolling":{"status":"ok","percent":1}}}`))
	}))
	defer srv.Close()
	client := &OpenCodeClient{BaseURL: srv.URL, GoKey: "g", ConsoleKey: "c", HTTP: srv.Client()}
	if _, srcErr := client.FetchGoUsage(context.Background()); srcErr == nil || srcErr.Auth {
		t.Fatalf("expected transient parse error, got %#v", srcErr)
	}
}

func TestFetchIdentity(t *testing.T) {
	mux := http.NewServeMux()
	mux.HandleFunc("/console/api/v2/me", func(w http.ResponseWriter, r *http.Request) {
		switch r.Header.Get("Authorization") {
		case "Bearer personal":
			_, _ = w.Write([]byte(`{"workspace":{"id":"wrk_1"},"credential":{"kind":"personal_key","user":{"id":"acc_1"}}}`))
		case "Bearer service":
			_, _ = w.Write([]byte(`{"workspace":{"id":"wrk_1"},"credential":{"kind":"service_key","service_account":{"id":"svcacct_1"}}}`))
		case "Bearer nope":
			w.WriteHeader(401)
		default:
			w.WriteHeader(500)
		}
	})
	srv := httptest.NewServer(mux)
	defer srv.Close()
	base := &OpenCodeClient{BaseURL: srv.URL, GoKey: "g", ConsoleKey: "personal", HTTP: srv.Client()}
	id, srcErr := base.FetchIdentity(context.Background())
	if srcErr != nil || id.UserID != "acc_1" || id.WorkspaceID != "wrk_1" {
		t.Fatalf("personal identity = %+v err %#v", id, srcErr)
	}
	svc := *base
	svc.ConsoleKey = "service"
	if _, srcErr := svc.FetchIdentity(context.Background()); srcErr == nil || !srcErr.Auth || srcErr.Code != 0 {
		t.Fatalf("service identity err = %#v", srcErr)
	}
	nope := *base
	nope.ConsoleKey = "nope"
	if _, srcErr := nope.FetchIdentity(context.Background()); srcErr == nil || !srcErr.Auth || srcErr.Code != 401 {
		t.Fatalf("401 identity err = %#v", srcErr)
	}
	down := *base
	down.ConsoleKey = "other"
	if _, srcErr := down.FetchIdentity(context.Background()); srcErr == nil || srcErr.Auth || srcErr.Code != 500 {
		t.Fatalf("500 identity err = %#v", srcErr)
	}
}

func TestFetchUsageSummary(t *testing.T) {
	mux := http.NewServeMux()
	mux.HandleFunc("/console/api/usage/summary", func(w http.ResponseWriter, r *http.Request) {
		if r.Header.Get("Authorization") != "Bearer console-key" || r.Header.Get("x-org-id") != "wrk_1" {
			w.WriteHeader(403)
			return
		}
		q := r.URL.Query()
		if q.Get("range") != "30d" || q.Get("from") != "2026-12-09" || q.Get("to") != "2026-12-19" ||
			q.Get("userId") != "acc_1" || q.Get("includeLegacyKeys") != "true" {
			t.Errorf("unexpected query: %s", r.URL.RawQuery)
		}
		_, _ = w.Write([]byte(`{"totalRequests":"4321","totalCostMicroCents":1234000000,
			"totalInputTokens":789,"totalOutputTokens":112,"totalCacheReadTokens":5678000,
			"totalCacheWrite5mTokens":0,"totalCacheWrite1hTokens":0,
			"services":[{"service":"inference","totalRequests":1,"totalCostMicroCents":2}]}`))
	})
	srv := httptest.NewServer(mux)
	defer srv.Close()
	client := &OpenCodeClient{BaseURL: srv.URL, GoKey: "g", ConsoleKey: "console-key", HTTP: srv.Client()}
	got, srcErr := client.FetchUsageSummary(context.Background(), "2026-12-09", "2026-12-19", "acc_1", "wrk_1")
	if srcErr != nil {
		t.Fatalf("FetchUsageSummary: %v", srcErr)
	}
	if got.Requests != 4321 || got.CostMicroCents != 1234000000 || got.Tokens != 5678901 {
		t.Fatalf("summary = %+v", got)
	}

	bad := *client
	bad.ConsoleKey = "wrong"
	if _, srcErr := bad.FetchUsageSummary(context.Background(), "2026-12-09", "2026-12-19", "acc_1", "wrk_1"); srcErr == nil || !srcErr.Auth || srcErr.Code != 403 {
		t.Fatalf("expected auth 403, got %#v", srcErr)
	}
}

func TestFetchUsageSummaryInvalid(t *testing.T) {
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		_, _ = w.Write([]byte(`{"totalRequests":1}`))
	}))
	defer srv.Close()
	client := &OpenCodeClient{BaseURL: srv.URL, GoKey: "g", ConsoleKey: "c", HTTP: srv.Client()}
	if _, srcErr := client.FetchUsageSummary(context.Background(), "2026-12-09", "2026-12-19", "acc_1", "wrk_1"); srcErr == nil || srcErr.Auth {
		t.Fatalf("expected transient invalid summary, got %#v", srcErr)
	}
}

func TestFetchAPIKeysNormalization(t *testing.T) {
	mux := http.NewServeMux()
	mux.HandleFunc("/console/api/usage/keys", func(w http.ResponseWriter, r *http.Request) {
		if r.Header.Get("x-org-id") != "wrk_1" {
			w.WriteHeader(403)
			return
		}
		q := r.URL.Query()
		if q.Get("range") != "30d" || q.Get("from") != "2026-12-09" || q.Get("to") != "2026-12-19" {
			t.Errorf("unexpected keys query: %s", r.URL.RawQuery)
		}
		if q.Has("includeLegacyKeys") || q.Has("userId") {
			t.Errorf("keys query should be workspace-wide without legacy flag: %s", r.URL.RawQuery)
		}
		_, _ = w.Write([]byte(`[
			{"keyId":"key_1","name":"Dev Laptop","serviceAccountName":"team: coding agents","totalCostMicroCents":1000000000,"totalTokens":50000000,"totalRequests":10},
			{"keyId":"key_2","name":null,"serviceAccountName":"ops: ci agent","totalCostMicroCents":"100000000","totalTokens":"5000000"},
			{"keyId":"key_3","name":"Idle","totalCostMicroCents":0,"totalTokens":0},
			{"keyId":"key_4","name":"QA Runner","totalCostMicroCents":300000000,"totalTokens":30000000},
			{"keyId":"key_5","name":"Tablet","totalCostMicroCents":200000000,"totalTokens":15000000},
			{"keyId":"key_6","name":"","serviceAccountName":null,"totalCostMicroCents":400000000}
		]`))
	})
	srv := httptest.NewServer(mux)
	defer srv.Close()
	client := &OpenCodeClient{BaseURL: srv.URL, GoKey: "g", ConsoleKey: "c", HTTP: srv.Client()}
	got, srcErr := client.FetchAPIKeys(context.Background(), "2026-12-09", "2026-12-19", "wrk_1")
	if srcErr != nil {
		t.Fatalf("FetchAPIKeys: %v", srcErr)
	}
	// Total positive cost = $10 + $1 + $3 + $2 + $4 = $20.
	if len(got) != 5 {
		t.Fatalf("len = %d, keys=%+v", len(got), got)
	}
	wantNames := []string{"Dev Laptop", "Removed key", "QA Runner", "Tablet", "ops: ci agent"}
	wantShares := []int{50, 20, 15, 10, 5}
	for i := range wantNames {
		if got[i].Name != wantNames[i] {
			t.Errorf("key[%d].name = %q, want %q", i, got[i].Name, wantNames[i])
		}
		if got[i].SharePercent != wantShares[i] {
			t.Errorf("key[%d].share = %d, want %d", i, got[i].SharePercent, wantShares[i])
		}
	}
	if math.Abs(got[0].CostUSD-10) > 1e-9 || math.Abs(got[4].CostUSD-1) > 1e-9 {
		t.Errorf("cost usd = %v / %v", got[0].CostUSD, got[4].CostUSD)
	}
	wantTokens := []uint64{50000000, 0, 30000000, 15000000, 5000000}
	for i := range wantTokens {
		if got[i].Tokens != wantTokens[i] {
			t.Errorf("key[%d].tokens = %d, want %d", i, got[i].Tokens, wantTokens[i])
		}
	}

	var tokenOnlySrv *httptest.Server
	tokenOnlySrv = httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		_, _ = w.Write([]byte(`[
			{"name":"Paid Key","totalCostMicroCents":100000000,"totalTokens":0},
			{"name":"Free Key","totalCostMicroCents":0,"totalTokens":2500000},
			{"name":"Unused","totalCostMicroCents":0}
		]`))
	}))
	defer tokenOnlySrv.Close()
	tokenOnlyClient := &OpenCodeClient{BaseURL: tokenOnlySrv.URL, GoKey: "g", ConsoleKey: "c", HTTP: tokenOnlySrv.Client()}
	tokenOnly, srcErr := tokenOnlyClient.FetchAPIKeys(context.Background(), "2026-12-09", "2026-12-19", "wrk_1")
	if srcErr != nil || len(tokenOnly) != 2 {
		t.Fatalf("token-only keys = %+v err %#v", tokenOnly, srcErr)
	}
	if tokenOnly[0].Name != "Paid Key" || tokenOnly[0].SharePercent != 100 || tokenOnly[0].Tokens != 0 {
		t.Errorf("paid key = %+v", tokenOnly[0])
	}
	if tokenOnly[1].Name != "Free Key" || tokenOnly[1].SharePercent != 0 || tokenOnly[1].Tokens != 2500000 {
		t.Errorf("free key = %+v", tokenOnly[1])
	}

	emptySrv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		_, _ = w.Write([]byte(`[]`))
	}))
	defer emptySrv.Close()
	emptyClient := &OpenCodeClient{BaseURL: emptySrv.URL, GoKey: "g", ConsoleKey: "c", HTTP: emptySrv.Client()}
	empty, srcErr := emptyClient.FetchAPIKeys(context.Background(), "2026-12-09", "2026-12-19", "wrk_1")
	if srcErr != nil || empty == nil || len(empty) != 0 {
		t.Fatalf("empty keys = %#v err %#v", empty, srcErr)
	}
	raw, _ := json.Marshal(empty)
	if string(raw) != `[]` {
		t.Fatalf("empty keys JSON = %s", raw)
	}
}

func TestFetchAPIKeysMalformed(t *testing.T) {
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		_, _ = w.Write([]byte(`[{"name":"x"}]`))
	}))
	defer srv.Close()
	client := &OpenCodeClient{BaseURL: srv.URL, GoKey: "g", ConsoleKey: "c", HTTP: srv.Client()}
	if _, srcErr := client.FetchAPIKeys(context.Background(), "2026-12-09", "2026-12-19", "wrk_1"); srcErr == nil || srcErr.Auth {
		t.Fatalf("expected transient invalid key entry, got %#v", srcErr)
	}
}
