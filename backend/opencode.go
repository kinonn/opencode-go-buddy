package main

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"math"
	"math/big"
	"net/http"
	"net/url"
	"sort"
	"strconv"
	"strings"
	"time"
)

const (
	defaultOpenCodeBaseURL = "https://opencode.ai"
	maxOpenCodeBodyBytes   = 4 << 20
)

type Meter struct {
	Percent  int
	ResetsAt time.Time
}

type GoUsage struct {
	Rolling Meter
	Weekly  Meter
	Monthly Meter
}

type Identity struct {
	UserID      string
	WorkspaceID string
	PersonalKey bool
}

type UsageStats struct {
	CostMicroCents uint64
	Requests       uint64
	Tokens         uint64
}

type SourceError struct {
	Auth bool
	Code int
	Err  error
}

func (e *SourceError) Error() string {
	if e == nil {
		return ""
	}
	if e.Err != nil {
		return e.Err.Error()
	}
	if e.Auth {
		if e.Code != 0 {
			return fmt.Sprintf("authentication error (HTTP %d)", e.Code)
		}
		return "authentication error"
	}
	if e.Code != 0 {
		return fmt.Sprintf("HTTP %d", e.Code)
	}
	return "transient error"
}

func transientError(err error) *SourceError {
	if err == nil {
		err = errors.New("invalid response")
	}
	return &SourceError{Err: err}
}

type OpenCodeClient struct {
	BaseURL    string
	GoKey      string
	ConsoleKey string
	HTTP       *http.Client
}

func (c *OpenCodeClient) httpClient() *http.Client {
	var base *http.Client
	if c.HTTP != nil {
		base = c.HTTP
	} else {
		base = &http.Client{Timeout: 20 * time.Second}
	}
	if base.CheckRedirect != nil {
		return base
	}
	// Never follow redirects; the request is built directly against OpenCode.
	copied := *base
	copied.CheckRedirect = func(*http.Request, []*http.Request) error {
		return http.ErrUseLastResponse
	}
	return &copied
}

func (c *OpenCodeClient) get(ctx context.Context, pathAndQuery, bearer, orgID string) ([]byte, *SourceError) {
	base := strings.TrimRight(c.BaseURL, "/")
	if base == "" {
		base = defaultOpenCodeBaseURL
	}
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, base+pathAndQuery, nil)
	if err != nil {
		return nil, transientError(err)
	}
	req.Header.Set("Accept", "application/json")
	req.Header.Set("User-Agent", "GoBuddy/1.0")
	req.Header.Set("Authorization", "Bearer "+bearer)
	if orgID != "" {
		req.Header.Set("x-org-id", orgID)
	}
	resp, err := c.httpClient().Do(req)
	if err != nil {
		return nil, transientError(err)
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusOK {
		return nil, &SourceError{
			Auth: resp.StatusCode == http.StatusUnauthorized || resp.StatusCode == http.StatusForbidden,
			Code: resp.StatusCode,
		}
	}
	body, err := io.ReadAll(io.LimitReader(resp.Body, maxOpenCodeBodyBytes+1))
	if err != nil {
		return nil, transientError(err)
	}
	if len(body) > maxOpenCodeBodyBytes {
		return nil, transientError(errors.New("response body too large"))
	}
	return body, nil
}

type rawGoMeter struct {
	Status   *string  `json:"status"`
	Percent  *float64 `json:"percent"`
	ResetsAt *string  `json:"resetsAt"`
}

func normalizeMeter(raw *rawGoMeter) (Meter, bool) {
	if raw == nil || raw.Percent == nil || raw.ResetsAt == nil {
		return Meter{}, false
	}
	percent := *raw.Percent
	if math.IsNaN(percent) || math.IsInf(percent, 0) {
		return Meter{}, false
	}
	limited := raw.Status != nil && *raw.Status == "rate-limited"
	shown := 100
	if !limited {
		switch {
		case percent <= 0:
			shown = 0
		case percent >= 100:
			shown = 100
		default:
			shown = int(percent)
		}
	}
	resets, err := time.Parse(time.RFC3339Nano, *raw.ResetsAt)
	if err != nil {
		return Meter{}, false
	}
	return Meter{Percent: shown, ResetsAt: resets.UTC()}, true
}

func (c *OpenCodeClient) FetchGoUsage(ctx context.Context) (GoUsage, *SourceError) {
	var out GoUsage
	body, srcErr := c.get(ctx, "/inference/go/v1/usage", c.GoKey, "")
	if srcErr != nil {
		return out, srcErr
	}
	var raw struct {
		Usage *struct {
			Rolling *rawGoMeter `json:"rolling"`
			Weekly  *rawGoMeter `json:"weekly"`
			Monthly *rawGoMeter `json:"monthly"`
		} `json:"usage"`
	}
	if err := json.Unmarshal(body, &raw); err != nil || raw.Usage == nil {
		return out, transientError(err)
	}
	rolling, okRolling := normalizeMeter(raw.Usage.Rolling)
	weekly, okWeekly := normalizeMeter(raw.Usage.Weekly)
	monthly, okMonthly := normalizeMeter(raw.Usage.Monthly)
	if !okRolling || !okWeekly || !okMonthly {
		return out, transientError(nil)
	}
	out.Rolling = rolling
	out.Weekly = weekly
	out.Monthly = monthly
	return out, nil
}

func (c *OpenCodeClient) FetchIdentity(ctx context.Context) (Identity, *SourceError) {
	var out Identity
	body, srcErr := c.get(ctx, "/console/api/v2/me", c.ConsoleKey, "")
	if srcErr != nil {
		return out, srcErr
	}
	var raw struct {
		Workspace *struct {
			ID *string `json:"id"`
		} `json:"workspace"`
		Credential *struct {
			Kind *string `json:"kind"`
			User *struct {
				ID *string `json:"id"`
			} `json:"user"`
		} `json:"credential"`
	}
	if err := json.Unmarshal(body, &raw); err != nil || raw.Credential == nil || raw.Credential.Kind == nil {
		return Identity{}, transientError(err)
	}
	if *raw.Credential.Kind != "personal_key" {
		return Identity{}, &SourceError{Auth: true, Code: 0}
	}
	if raw.Workspace == nil || raw.Workspace.ID == nil || *raw.Workspace.ID == "" ||
		raw.Credential.User == nil || raw.Credential.User.ID == nil || *raw.Credential.User.ID == "" {
		return Identity{}, transientError(nil)
	}
	out.UserID = *raw.Credential.User.ID
	out.WorkspaceID = *raw.Workspace.ID
	out.PersonalKey = true
	return out, nil
}

// jsonUint accepts unsigned decimal JSON integers and decimal strings.
type jsonUint uint64

func (u *jsonUint) UnmarshalJSON(data []byte) error {
	text := strings.TrimSpace(string(data))
	if len(text) > 0 && text[0] == '"' {
		var s string
		if err := json.Unmarshal(data, &s); err != nil {
			return err
		}
		text = s
	}
	if text == "" {
		return errors.New("empty integer")
	}
	for i := 0; i < len(text); i++ {
		if text[i] < '0' || text[i] > '9' {
			return errors.New("invalid unsigned integer")
		}
	}
	value, err := strconv.ParseUint(text, 10, 64)
	if err != nil {
		return err
	}
	*u = jsonUint(value)
	return nil
}

func (c *OpenCodeClient) FetchUsageSummary(ctx context.Context, from, to, userID, workspaceID string) (UsageStats, *SourceError) {
	var out UsageStats
	query := url.Values{}
	query.Set("range", "30d")
	query.Set("from", from)
	query.Set("to", to)
	query.Set("userId", userID)
	query.Set("includeLegacyKeys", "true")
	body, srcErr := c.get(ctx, "/console/api/usage/summary?"+query.Encode(), c.ConsoleKey, workspaceID)
	if srcErr != nil {
		return out, srcErr
	}
	var raw struct {
		TotalRequests       *jsonUint `json:"totalRequests"`
		TotalCostMicroCents *jsonUint `json:"totalCostMicroCents"`
		TotalInputTokens    *jsonUint `json:"totalInputTokens"`
		TotalOutputTokens   *jsonUint `json:"totalOutputTokens"`
		TotalCacheRead      *jsonUint `json:"totalCacheReadTokens"`
		TotalCacheWrite5m   *jsonUint `json:"totalCacheWrite5mTokens"`
		TotalCacheWrite1h   *jsonUint `json:"totalCacheWrite1hTokens"`
	}
	if err := json.Unmarshal(body, &raw); err != nil {
		return out, transientError(err)
	}
	if raw.TotalRequests == nil || raw.TotalCostMicroCents == nil {
		return out, transientError(nil)
	}
	out.Requests = uint64(*raw.TotalRequests)
	out.CostMicroCents = uint64(*raw.TotalCostMicroCents)
	tokenFields := []*jsonUint{
		raw.TotalInputTokens, raw.TotalOutputTokens, raw.TotalCacheRead,
		raw.TotalCacheWrite5m, raw.TotalCacheWrite1h,
	}
	var tokens uint64
	for _, field := range tokenFields {
		if field == nil {
			continue
		}
		part := uint64(*field)
		if tokens > math.MaxUint64-part {
			return UsageStats{}, transientError(nil)
		}
		tokens += part
	}
	out.Tokens = tokens
	return out, nil
}

func (c *OpenCodeClient) FetchAPIKeys(ctx context.Context, from, to, workspaceID string) ([]APIKeyUsage, *SourceError) {
	query := url.Values{}
	query.Set("range", "30d")
	query.Set("from", from)
	query.Set("to", to)
	body, srcErr := c.get(ctx, "/console/api/usage/keys?"+query.Encode(), c.ConsoleKey, workspaceID)
	if srcErr != nil {
		return nil, srcErr
	}
	trimmed := bytes.TrimSpace(body)
	if len(trimmed) == 0 || trimmed[0] != '[' {
		return nil, transientError(nil)
	}
	var rawEntries []*struct {
		Name                *string   `json:"name"`
		ServiceAccountName  *string   `json:"serviceAccountName"`
		TotalCostMicroCents *jsonUint `json:"totalCostMicroCents"`
		TotalTokens         *jsonUint `json:"totalTokens"`
	}
	if err := json.Unmarshal(trimmed, &rawEntries); err != nil {
		return nil, transientError(err)
	}

	type keyUsage struct {
		name   string
		cost   uint64
		tokens uint64
	}
	positive := make([]keyUsage, 0, len(rawEntries))
	total := new(big.Int)
	for _, raw := range rawEntries {
		if raw == nil || raw.TotalCostMicroCents == nil {
			return nil, transientError(nil)
		}
		cost := uint64(*raw.TotalCostMicroCents)
		var tokens uint64
		if raw.TotalTokens != nil {
			tokens = uint64(*raw.TotalTokens)
		}
		if cost == 0 && tokens == 0 {
			continue
		}
		name := ""
		if raw.Name != nil && *raw.Name != "" {
			name = *raw.Name
		} else if raw.ServiceAccountName != nil && *raw.ServiceAccountName != "" {
			name = *raw.ServiceAccountName
		} else {
			name = "Removed key"
		}
		positive = append(positive, keyUsage{name: name, cost: cost, tokens: tokens})
		if cost > 0 {
			total.Add(total, new(big.Int).SetUint64(cost))
		}
	}
	sort.Slice(positive, func(i, j int) bool {
		if positive[i].cost != positive[j].cost {
			return positive[i].cost > positive[j].cost
		}
		return positive[i].name < positive[j].name
	})

	out := make([]APIKeyUsage, 0, len(positive))
	for _, item := range positive {
		out = append(out, APIKeyUsage{
			Name:           item.name,
			SharePercent:   roundedShare(item.cost, total),
			CostMicroCents: item.cost,
			CostUSD:        float64(item.cost) / 100000000.0,
			Tokens:         item.tokens,
		})
	}
	return out, nil
}

func roundedShare(cost uint64, total *big.Int) int {
	if total == nil || total.Sign() <= 0 {
		return 0
	}
	// floor((2*cost*100 + total) / (2*total)) == round-half-up(cost*100/total).
	num := new(big.Int).Mul(new(big.Int).SetUint64(cost), big.NewInt(200))
	num.Add(num, total)
	den := new(big.Int).Mul(total, big.NewInt(2))
	q := new(big.Int).Quo(num, den)
	if !q.IsInt64() || q.Int64() < 0 {
		return 0
	}
	if q.Int64() > 100 {
		return 100
	}
	return int(q.Int64())
}

// OneMonthBeforeUTC returns the same UTC time-of-day one calendar month
// earlier, clamping the day to the previous month's length.
func OneMonthBeforeUTC(t time.Time) time.Time {
	t = t.UTC()
	year, month, day := t.Date()
	previousMonth := time.Date(year, month-1, 1, 0, 0, 0, 0, time.UTC)
	lastDay := previousMonth.AddDate(0, 1, -1).Day()
	if day > lastDay {
		day = lastDay
	}
	return time.Date(previousMonth.Year(), previousMonth.Month(), day,
		t.Hour(), t.Minute(), t.Second(), t.Nanosecond(), time.UTC)
}

// PeriodQueryDates returns the inclusive UTC date range for the current Go
// billing period: period start through min(today, day before reset).
func PeriodQueryDates(startsAt, resetsAt, now time.Time) (string, string) {
	from := startsAt.UTC().Format("2006-01-02")
	resetDay := resetsAt.UTC().Add(-24 * time.Hour).Format("2006-01-02")
	today := now.UTC().Format("2006-01-02")
	if today < resetDay {
		return from, today
	}
	return from, resetDay
}
