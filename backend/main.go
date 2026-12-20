package main

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"log/slog"
	"net"
	"net/http"
	"net/url"
	"os"
	"os/signal"
	"strings"
	"sync"
	"syscall"
	"time"
	_ "time/tzdata"

	mqtt "github.com/eclipse/paho.mqtt.golang"
)

const backendVersion = "2.0.0"

type AppConfig struct {
	OpenCodeURL     string
	GoKey           string
	ConsoleKey      string
	MQTTURL         string
	MQTTClientID    string
	BaseTopic       string
	DiscoveryPrefix string
	NodeID          string
	DeviceName      string
	ListenAddr      string
	Location        *time.Location
	InitialSettings Settings
}

func loadLocationFromEnv(getenv func(string) string) (*time.Location, error) {
	tz := strings.TrimSpace(getenv("TZ"))
	if tz == "" {
		return time.Local, nil
	}
	if tz == "UTC" {
		return time.UTC, nil
	}
	loc, err := time.LoadLocation(tz)
	if err != nil {
		return nil, fmt.Errorf("TZ is not a valid IANA timezone: %s", tz)
	}
	return loc, nil
}

func envOr(getenv func(string) string, key, fallback string) string {
	if v := strings.TrimSpace(getenv(key)); v != "" {
		return v
	}
	return fallback
}

func normalizeTopicName(name, text string) (string, error) {
	cleaned := strings.Trim(strings.TrimSpace(text), "/")
	if cleaned == "" {
		return "", fmt.Errorf("%s is required", name)
	}
	if len(cleaned) > 128 {
		return "", fmt.Errorf("%s must be 128 characters or fewer", name)
	}
	for i := 0; i < len(cleaned); i++ {
		c := cleaned[i]
		allowed := (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
			(c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == '/'
		if !allowed {
			return "", fmt.Errorf("%s contains invalid characters", name)
		}
	}
	return cleaned, nil
}

func normalizeBrokerURL(raw string) (string, error) {
	raw = strings.TrimSpace(raw)
	if raw == "" {
		return "", errors.New("MQTT_URL is required")
	}
	if !strings.Contains(raw, "://") {
		raw = "tcp://" + raw
	}
	u, err := url.Parse(raw)
	if err != nil || u.Host == "" {
		return "", errors.New("MQTT_URL is not a valid broker URL")
	}
	switch strings.ToLower(u.Scheme) {
	case "tcp", "mqtt", "ssl", "tls", "mqtts", "ws", "wss":
	default:
		return "", errors.New("MQTT_URL scheme is not supported")
	}
	return u.String(), nil
}

func safeBrokerLabel(raw string) string {
	u, err := url.Parse(raw)
	if err != nil {
		return "broker"
	}
	u.User = nil
	return u.String()
}

func loadAppConfig(getenv func(string) string) (AppConfig, error) {
	cfg := AppConfig{
		OpenCodeURL:  strings.TrimRight(envOr(getenv, "OPENCODE_BASE_URL", defaultOpenCodeBaseURL), "/"),
		GoKey:        strings.TrimSpace(getenv("GO_KEY")),
		ConsoleKey:   strings.TrimSpace(getenv("CONSOLE_KEY")),
		MQTTClientID: envOr(getenv, "MQTT_CLIENT_ID", "opencode-go-buddy-backend"),
		DeviceName:   envOr(getenv, "DEVICE_NAME", "OpenCode Go Buddy"),
		ListenAddr:   envOr(getenv, "LISTEN_ADDR", ":8080"),
	}
	if cfg.GoKey == "" {
		return AppConfig{}, errors.New("GO_KEY is required")
	}
	if cfg.ConsoleKey == "" {
		return AppConfig{}, errors.New("CONSOLE_KEY is required")
	}
	broker, err := normalizeBrokerURL(envOr(getenv, "MQTT_URL", "tcp://127.0.0.1:1883"))
	if err != nil {
		return AppConfig{}, err
	}
	cfg.MQTTURL = broker
	baseTopic, err := normalizeTopicName("MQTT_BASE_TOPIC", envOr(getenv, "MQTT_BASE_TOPIC", "opencode-go-buddy"))
	if err != nil {
		return AppConfig{}, err
	}
	cfg.BaseTopic = baseTopic
	discoveryPrefix, err := normalizeTopicName("MQTT_DISCOVERY_PREFIX", envOr(getenv, "MQTT_DISCOVERY_PREFIX", "homeassistant"))
	if err != nil {
		return AppConfig{}, err
	}
	cfg.DiscoveryPrefix = discoveryPrefix
	nodeID, err := normalizeTopicName("MQTT_NODE_ID", envOr(getenv, "MQTT_NODE_ID", "opencode_go_buddy"))
	if err != nil {
		return AppConfig{}, err
	}
	if strings.Contains(nodeID, "/") {
		return AppConfig{}, errors.New("MQTT_NODE_ID must not contain '/'")
	}
	cfg.NodeID = nodeID
	if strings.Contains(cfg.MQTTClientID, "\n") || strings.Contains(cfg.MQTTClientID, "\r") {
		return AppConfig{}, errors.New("MQTT_CLIENT_ID is invalid")
	}
	settings, err := DefaultSettingsFromEnv(getenv)
	if err != nil {
		return AppConfig{}, err
	}
	location, err := loadLocationFromEnv(getenv)
	if err != nil {
		return AppConfig{}, err
	}
	cfg.Location = location
	cfg.InitialSettings = settings
	return cfg, nil
}

type sourceIndex int

const (
	srcGo sourceIndex = iota
	srcStats
	srcKeys
	sourceCount
)

var sourceAvailabilityKeys = [sourceCount]string{"go", "billing", "keys"}

func validSourceState(state SourceState) bool {
	return state == SourceOK || state == SourceStale || state == SourceAuth
}

// Service owns the data shared with the health endpoint and MQTT publishing.
type Service struct {
	cfg      AppConfig
	log      *slog.Logger
	opencode *OpenCodeClient

	mu            sync.Mutex
	settings      Settings
	state         State
	status        Status
	lastAttempt   [sourceCount]time.Time
	lastSuccess   [sourceCount]time.Time
	mqttConnected bool
	paused        bool
}

func newService(cfg AppConfig, log *slog.Logger) *Service {
	s := &Service{
		cfg:      cfg,
		log:      log,
		opencode: &OpenCodeClient{BaseURL: cfg.OpenCodeURL, GoKey: cfg.GoKey, ConsoleKey: cfg.ConsoleKey},
		settings: cfg.InitialSettings,
		status: Status{
			Go:    SourceStatus{State: SourceStale},
			Stats: SourceStatus{State: SourceStale},
			Keys:  SourceStatus{State: SourceStale},
		},
	}
	s.paused = s.settings.PausedAt(time.Now(), s.cfg.Location)
	return s
}

func (s *Service) Settings() Settings {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.settings
}

func (s *Service) SettingsJSON() []byte {
	s.mu.Lock()
	defer s.mu.Unlock()
	raw, _ := s.settings.JSON()
	return raw
}

func (s *Service) setSettings(next Settings) {
	s.mu.Lock()
	s.settings = next
	s.mu.Unlock()
}

func (s *Service) StatusSnapshot() Status {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.status
}

func (s *Service) StatusJSON() []byte {
	s.mu.Lock()
	defer s.mu.Unlock()
	raw, _ := s.status.JSON()
	return raw
}

func (s *Service) stateJSON() ([]byte, bool) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.state.Empty() {
		return nil, true
	}
	raw, _ := s.state.JSON()
	return raw, false
}

func (s *Service) goStateCopy() *GoState {
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.state.Go == nil {
		return nil
	}
	cp := *s.state.Go
	return &cp
}

func (s *Service) applyLoadedState(state State, status Status, haveStatus bool) {
	s.mu.Lock()
	defer s.mu.Unlock()
	s.state = state
	if haveStatus {
		s.status = status
		return
	}
	inferred := Status{
		Go:    SourceStatus{State: SourceStale},
		Stats: SourceStatus{State: SourceStale},
		Keys:  SourceStatus{State: SourceStale},
	}
	if state.Go != nil {
		inferred.Go = SourceStatus{State: SourceOK}
	}
	if state.Billing != nil {
		inferred.Stats = SourceStatus{State: SourceOK}
	}
	if state.APIKeys != nil {
		inferred.Keys = SourceStatus{State: SourceOK}
	}
	s.status = inferred
}

func (s *Service) markAttempt(src sourceIndex, at time.Time) {
	s.mu.Lock()
	s.lastAttempt[src] = at
	s.mu.Unlock()
}

func (s *Service) statusFieldLocked(src sourceIndex) *SourceStatus {
	switch src {
	case srcGo:
		return &s.status.Go
	case srcStats:
		return &s.status.Stats
	default:
		return &s.status.Keys
	}
}

func (s *Service) applyGoSuccess(goState *GoState, at time.Time) {
	s.mu.Lock()
	s.state.Go = goState
	s.status.Go = SourceStatus{State: SourceOK}
	s.lastSuccess[srcGo] = at
	s.mu.Unlock()
}

func (s *Service) applyBillingSuccess(billing *BillingState, at time.Time) {
	s.mu.Lock()
	s.state.Billing = billing
	s.status.Stats = SourceStatus{State: SourceOK}
	s.lastSuccess[srcStats] = at
	s.mu.Unlock()
}

func (s *Service) applyKeysSuccess(keys []APIKeyUsage, at time.Time) {
	copied := make([]APIKeyUsage, len(keys))
	copy(copied, keys)
	s.mu.Lock()
	s.state.APIKeys = &copied
	s.status.Keys = SourceStatus{State: SourceOK}
	s.lastSuccess[srcKeys] = at
	s.mu.Unlock()
}

func (s *Service) applySourceFailure(src sourceIndex, next SourceStatus) {
	s.mu.Lock()
	defer s.mu.Unlock()
	field := s.statusFieldLocked(src)
	// A transient retry does not clear an existing auth failure.
	if next.State == SourceStale && field.State == SourceAuth {
		return
	}
	*field = next
}

func (s *Service) setMQTTConnected(connected bool) {
	s.mu.Lock()
	s.mqttConnected = connected
	s.mu.Unlock()
}

func (s *Service) setPaused(paused bool) {
	s.mu.Lock()
	s.paused = paused
	s.mu.Unlock()
}

type HealthSource struct {
	State       SourceState `json:"state"`
	Code        int         `json:"code"`
	LastAttempt string      `json:"last_attempt,omitempty"`
	LastSuccess string      `json:"last_success,omitempty"`
}

type HealthSources struct {
	Go    HealthSource `json:"go"`
	Stats HealthSource `json:"stats"`
	Keys  HealthSource `json:"keys"`
}

type HealthResponse struct {
	Status        string        `json:"status"`
	MQTTConnected bool          `json:"mqtt_connected"`
	Paused        bool          `json:"paused"`
	Sources       HealthSources `json:"sources"`
}

func (s *Service) health() HealthResponse {
	s.mu.Lock()
	defer s.mu.Unlock()
	makeSource := func(src sourceIndex, status SourceStatus) HealthSource {
		h := HealthSource{State: status.State, Code: status.Code}
		if !s.lastAttempt[src].IsZero() {
			h.LastAttempt = s.lastAttempt[src].UTC().Format(time.RFC3339)
		}
		if !s.lastSuccess[src].IsZero() {
			h.LastSuccess = s.lastSuccess[src].UTC().Format(time.RFC3339)
		}
		return h
	}
	status := "ok"
	if !s.mqttConnected {
		status = "degraded"
	}
	return HealthResponse{
		Status:        status,
		MQTTConnected: s.mqttConnected,
		Paused:        s.paused,
		Sources: HealthSources{
			Go:    makeSource(srcGo, s.status.Go),
			Stats: makeSource(srcStats, s.status.Stats),
			Keys:  makeSource(srcKeys, s.status.Keys),
		},
	}
}

func (s *Service) healthHandler(w http.ResponseWriter, r *http.Request) {
	if r.URL.Path != "/healthz" {
		http.NotFound(w, r)
		return
	}
	if r.Method != http.MethodGet {
		w.WriteHeader(http.StatusMethodNotAllowed)
		return
	}
	h := s.health()
	w.Header().Set("Content-Type", "application/json")
	if !h.MQTTConnected {
		w.WriteHeader(http.StatusServiceUnavailable)
	}
	_ = json.NewEncoder(w).Encode(h)
}

type runner struct {
	svc      *Service
	log      *slog.Logger
	opencode *OpenCodeClient
	cfg      AppConfig
	client   mqtt.Client

	configTopic    string
	configSetTopic string
	stateTopic     string
	statusTopic    string
	availTopic     string

	configCmdCh chan []byte
	lostCh      chan struct{}

	nextGoAt       time.Time
	nextConsoleAt  time.Time
	pauseInit      bool
	wasPaused      bool
	loadedRetained bool
	connectedFlag  bool
	retryAt        time.Time
	identity       *Identity

	stateTracker  ChangeTracker
	statusTracker ChangeTracker
	availLast     map[string]string
}

func newRunner(svc *Service, log *slog.Logger) *runner {
	cfg := svc.cfg
	r := &runner{
		svc:            svc,
		log:            log,
		opencode:       svc.opencode,
		cfg:            cfg,
		configTopic:    cfg.BaseTopic + "/config",
		configSetTopic: cfg.BaseTopic + "/config/set",
		stateTopic:     cfg.BaseTopic + "/state",
		statusTopic:    cfg.BaseTopic + "/status",
		availTopic:     cfg.BaseTopic + "/availability",
		configCmdCh:    make(chan []byte, 16),
		lostCh:         make(chan struct{}, 1),
		nextGoAt:       time.Now(),
		nextConsoleAt:  time.Now(),
		availLast:      make(map[string]string),
	}
	opts := mqtt.NewClientOptions()
	opts.AddBroker(cfg.MQTTURL)
	opts.SetClientID(cfg.MQTTClientID)
	opts.SetAutoReconnect(false)
	opts.SetConnectRetry(false)
	opts.SetCleanSession(true)
	opts.SetConnectTimeout(10 * time.Second)
	opts.SetKeepAlive(15 * time.Second)
	opts.SetPingTimeout(5 * time.Second)
	opts.SetWriteTimeout(5 * time.Second)
	opts.SetOrderMatters(true)
	opts.SetWill(r.availTopic, "offline", 1, true)
	opts.SetConnectionLostHandler(func(_ mqtt.Client, err error) {
		log.Warn("mqtt connection lost", "error", err.Error())
		select {
		case r.lostCh <- struct{}{}:
		default:
		}
	})
	r.client = mqtt.NewClient(opts)
	return r
}

func (r *runner) publishRetained(topic string, payload []byte) error {
	if r.client == nil || !r.client.IsConnected() {
		return errors.New("mqtt disconnected")
	}
	token := r.client.Publish(topic, 1, true, payload)
	if !token.WaitTimeout(3 * time.Second) {
		return errors.New("mqtt publish timeout")
	}
	return token.Error()
}

func (r *runner) connect() error {
	token := r.client.Connect()
	if !token.WaitTimeout(12 * time.Second) {
		return errors.New("connect timeout")
	}
	return token.Error()
}

func (r *runner) resetTimer(t *time.Timer, d time.Duration) {
	if !t.Stop() {
		select {
		case <-t.C:
		default:
		}
	}
	t.Reset(d)
}

// loadRetained briefly subscribes to config/state/status to pick up retained
// values before this process starts polling or overwrites retained topics.
func (r *runner) loadRetained(ctx context.Context) {
	type retainedMsg struct {
		topic   string
		payload []byte
	}
	ch := make(chan retainedMsg, 8)
	topics := map[string]byte{
		r.configTopic: 1,
		r.stateTopic:  1,
		r.statusTopic: 1,
	}
	callback := func(_ mqtt.Client, msg mqtt.Message) {
		payload := append([]byte(nil), msg.Payload()...)
		select {
		case ch <- retainedMsg{topic: msg.Topic(), payload: payload}:
		default:
		}
	}
	token := r.client.SubscribeMultiple(topics, callback)
	if !token.WaitTimeout(5*time.Second) || token.Error() != nil {
		r.log.Warn("retained topics subscribe failed; using environment defaults")
		return
	}

	var (
		configRaw  []byte
		state      State
		haveState  bool
		status     Status
		haveStatus bool
		configOK   bool
	)
	deadline := time.NewTimer(1500 * time.Millisecond)
	idle := time.NewTimer(500 * time.Millisecond)
	defer deadline.Stop()
	defer idle.Stop()
collect:
	for {
		select {
		case <-ctx.Done():
			break collect
		case msg := <-ch:
			switch msg.topic {
			case r.configTopic:
				if len(msg.payload) > 0 {
					configRaw = msg.payload
					configOK = true
				}
			case r.stateTopic:
				if len(msg.payload) == 0 {
					continue
				}
				var parsed State
				if err := json.Unmarshal(msg.payload, &parsed); err != nil {
					r.log.Warn("retained state ignored", "error", err.Error())
					continue
				}
				if parsed.Empty() {
					continue
				}
				state = parsed
				haveState = true
			case r.statusTopic:
				if len(msg.payload) == 0 {
					continue
				}
				var parsed Status
				if err := json.Unmarshal(msg.payload, &parsed); err != nil ||
					!validSourceState(parsed.Go.State) || !validSourceState(parsed.Stats.State) || !validSourceState(parsed.Keys.State) {
					r.log.Warn("retained status ignored")
					continue
				}
				status = parsed
				haveStatus = true
			}
			r.resetTimer(idle, 300*time.Millisecond)
		case <-idle.C:
			break collect
		case <-deadline.C:
			break collect
		}
	}
	if unsub := r.client.Unsubscribe(r.configTopic, r.stateTopic, r.statusTopic); !unsub.WaitTimeout(2*time.Second) || unsub.Error() != nil {
		r.log.Warn("retained topics unsubscribe failed")
	}

	if configOK {
		if parsed, err := ParseConfigPatch(configRaw, r.cfg.InitialSettings); err == nil {
			r.svc.setSettings(parsed)
			r.log.Info("retained config loaded", "go_poll_interval_s", parsed.GoPollIntervalS,
				"console_poll_interval_s", parsed.ConsolePollIntervalS,
				"pause_start", parsed.PauseStart, "pause_end", parsed.PauseEnd)
		} else {
			r.log.Warn("retained config ignored", "error", err.Error())
		}
	}
	if haveState || haveStatus {
		r.svc.applyLoadedState(state, status, haveStatus)
	}
}

func (r *runner) resyncAfterConnect() {
	r.stateTracker.Reset()
	r.statusTracker.Reset()
	r.availLast = make(map[string]string)

	if token := r.client.Subscribe(r.configSetTopic, 1, func(_ mqtt.Client, msg mqtt.Message) {
		payload := append([]byte(nil), msg.Payload()...)
		select {
		case r.configCmdCh <- payload:
		default:
			r.log.Warn("config command queue full; command dropped")
		}
	}); !token.WaitTimeout(3*time.Second) || token.Error() != nil {
		r.log.Warn("config command subscribe failed")
	}

	discovery := DiscoveryConfig{
		Prefix:     r.cfg.DiscoveryPrefix,
		BaseTopic:  r.cfg.BaseTopic,
		NodeID:     r.cfg.NodeID,
		DeviceName: r.cfg.DeviceName,
		Version:    backendVersion,
	}
	for _, msg := range discovery.Messages() {
		if err := r.publishRetained(msg.Topic, msg.Payload); err != nil {
			r.log.Warn("discovery publish failed", "topic", msg.Topic, "error", err.Error())
		}
	}

	configRaw := r.svc.SettingsJSON()
	if err := r.publishRetained(r.configTopic, configRaw); err != nil {
		r.log.Warn("config publish failed", "error", err.Error())
	}

	statusRaw := r.svc.StatusJSON()
	if err := r.publishRetained(r.statusTopic, statusRaw); err != nil {
		r.log.Warn("status publish failed", "error", err.Error())
	} else {
		r.statusTracker.Update(statusRaw)
	}

	if stateRaw, empty := r.svc.stateJSON(); !empty {
		if err := r.publishRetained(r.stateTopic, stateRaw); err != nil {
			r.log.Warn("state publish failed", "error", err.Error())
		} else {
			r.stateTracker.Update(stateRaw)
		}
	}

	r.publishSourceAvailabilityIfChanged()

	if err := r.publishRetained(r.availTopic, []byte("online")); err != nil {
		r.log.Warn("availability publish failed", "error", err.Error())
	}
	r.log.Info("mqtt ready", "base_topic", r.cfg.BaseTopic)
}

func (r *runner) publishConfigSnapshot() {
	if err := r.publishRetained(r.configTopic, r.svc.SettingsJSON()); err != nil {
		r.log.Warn("config publish failed", "error", err.Error())
	}
}

func (r *runner) publishStateIfChanged() {
	if !r.client.IsConnected() {
		return
	}
	raw, empty := r.svc.stateJSON()
	if empty {
		return
	}
	if !r.stateTracker.Update(raw) {
		return
	}
	if err := r.publishRetained(r.stateTopic, raw); err != nil {
		r.stateTracker.Reset()
		r.log.Warn("state publish failed", "error", err.Error())
	}
}

func (r *runner) publishStatusIfChanged() {
	if !r.client.IsConnected() {
		return
	}
	raw := r.svc.StatusJSON()
	if !r.statusTracker.Update(raw) {
		return
	}
	if err := r.publishRetained(r.statusTopic, raw); err != nil {
		r.statusTracker.Reset()
		r.log.Warn("status publish failed", "error", err.Error())
	}
}

func (r *runner) publishSourceAvailabilityIfChanged() {
	if !r.client.IsConnected() {
		return
	}
	status := r.svc.StatusSnapshot()
	statuses := [sourceCount]SourceStatus{status.Go, status.Stats, status.Keys}
	for i := sourceIndex(0); i < sourceCount; i++ {
		topic := r.cfg.BaseTopic + "/availability/" + sourceAvailabilityKeys[i]
		desired := sourceAvailability(statuses[i])
		if r.availLast[topic] == desired {
			continue
		}
		if err := r.publishRetained(topic, []byte(desired)); err != nil {
			r.log.Warn("source availability publish failed", "topic", topic, "error", err.Error())
			continue
		}
		r.availLast[topic] = desired
	}
}

func (r *runner) afterUpdate() {
	r.publishStateIfChanged()
	r.publishStatusIfChanged()
	r.publishSourceAvailabilityIfChanged()
}

func statusFromError(srcErr *SourceError) SourceStatus {
	if srcErr != nil && srcErr.Auth {
		return SourceStatus{State: SourceAuth, Code: srcErr.Code}
	}
	return SourceStatus{State: SourceStale}
}

func (r *runner) logPollFailure(source string, srcErr *SourceError) {
	if srcErr == nil {
		return
	}
	result := "transient"
	if srcErr.Auth {
		result = "auth"
	}
	attrs := []any{"source", source, "result", result}
	if srcErr.Code != 0 {
		attrs = append(attrs, "code", srcErr.Code)
	}
	if srcErr.Err != nil {
		attrs = append(attrs, "error", srcErr.Err.Error())
	}
	r.log.Warn("opencode poll failed", attrs...)
}

func (r *runner) pollGo(ctx context.Context) {
	r.svc.markAttempt(srcGo, time.Now().UTC())
	reqCtx, cancel := context.WithTimeout(ctx, 20*time.Second)
	usage, srcErr := r.opencode.FetchGoUsage(reqCtx)
	cancel()
	if srcErr != nil {
		r.svc.applySourceFailure(srcGo, statusFromError(srcErr))
		r.logPollFailure("go", srcErr)
		r.afterUpdate()
		return
	}
	goState := &GoState{
		Rolling: MeterState{Percent: usage.Rolling.Percent, ResetsAt: usage.Rolling.ResetsAt.UTC()},
		Weekly:  MeterState{Percent: usage.Weekly.Percent, ResetsAt: usage.Weekly.ResetsAt.UTC()},
		Monthly: MeterState{Percent: usage.Monthly.Percent, ResetsAt: usage.Monthly.ResetsAt.UTC()},
	}
	r.svc.applyGoSuccess(goState, time.Now().UTC())
	r.log.Info("opencode poll ok", "source", "go")
	r.afterUpdate()
}

// pollConsole fetches identity (once), billing-period stats and API-key usage.
// A non-zero return value asks the scheduler to retry sooner.
func (r *runner) pollConsole(ctx context.Context, now time.Time) time.Duration {
	goState := r.svc.goStateCopy()
	if goState == nil {
		// The Go monthly reset anchors the billing period; retry once Go data exists.
		return 5 * time.Second
	}
	attemptAt := now.UTC()
	r.svc.markAttempt(srcStats, attemptAt)
	r.svc.markAttempt(srcKeys, attemptAt)

	if r.identity == nil {
		reqCtx, cancel := context.WithTimeout(ctx, 20*time.Second)
		identity, srcErr := r.opencode.FetchIdentity(reqCtx)
		cancel()
		if srcErr != nil {
			status := statusFromError(srcErr)
			r.svc.applySourceFailure(srcStats, status)
			r.svc.applySourceFailure(srcKeys, status)
			r.logPollFailure("identity", srcErr)
			r.afterUpdate()
			return 0
		}
		r.identity = &identity
		r.log.Info("opencode identity ok")
	}
	identity := r.identity

	reset := goState.Monthly.ResetsAt
	start := OneMonthBeforeUTC(reset)
	from, to := PeriodQueryDates(start, reset, now.UTC())

	reqCtx, cancel := context.WithTimeout(ctx, 20*time.Second)
	stats, statsErr := r.opencode.FetchUsageSummary(reqCtx, from, to, identity.UserID, identity.WorkspaceID)
	cancel()
	if statsErr == nil {
		billing := &BillingState{
			PeriodStart:    start.UTC(),
			PeriodReset:    reset.UTC(),
			CostMicroCents: stats.CostMicroCents,
			Requests:       stats.Requests,
			Tokens:         stats.Tokens,
		}
		r.svc.applyBillingSuccess(billing, time.Now().UTC())
		r.log.Info("opencode poll ok", "source", "stats", "from", from, "to", to)
	} else {
		r.svc.applySourceFailure(srcStats, statusFromError(statsErr))
		r.logPollFailure("stats", statsErr)
	}

	reqCtx, cancel = context.WithTimeout(ctx, 20*time.Second)
	keys, keysErr := r.opencode.FetchAPIKeys(reqCtx, from, to, identity.WorkspaceID)
	cancel()
	if keysErr == nil {
		if keys == nil {
			keys = make([]APIKeyUsage, 0)
		}
		r.svc.applyKeysSuccess(keys, time.Now().UTC())
		r.log.Info("opencode poll ok", "source", "keys", "count", len(keys))
	} else {
		r.svc.applySourceFailure(srcKeys, statusFromError(keysErr))
		r.logPollFailure("keys", keysErr)
	}
	r.afterUpdate()
	return 0
}

func (r *runner) maybePoll(ctx context.Context) {
	now := time.Now()
	settings := r.svc.Settings()
	paused := settings.PausedAt(now, r.cfg.Location)
	r.svc.setPaused(paused)
	if !r.pauseInit {
		r.pauseInit = true
		r.wasPaused = paused
		if paused {
			r.log.Info("polling paused", "pause_start", settings.PauseStart, "pause_end", settings.PauseEnd)
		}
	} else if r.wasPaused && !paused {
		r.log.Info("polling resumed; polling immediately")
		r.nextGoAt = now
		r.nextConsoleAt = now
	} else if !r.wasPaused && paused {
		r.log.Info("polling paused", "pause_start", settings.PauseStart, "pause_end", settings.PauseEnd)
	}
	r.wasPaused = paused
	if paused {
		return
	}

	if !r.nextGoAt.IsZero() && !now.Before(r.nextGoAt) {
		r.pollGo(ctx)
		settings = r.svc.Settings()
		r.nextGoAt = time.Now().Add(time.Duration(settings.GoPollIntervalS) * time.Second)
	}
	now = time.Now()
	if !r.nextConsoleAt.IsZero() && !now.Before(r.nextConsoleAt) {
		retryIn := r.pollConsole(ctx, now)
		settings = r.svc.Settings()
		if retryIn > 0 {
			r.nextConsoleAt = time.Now().Add(retryIn)
		} else {
			r.nextConsoleAt = time.Now().Add(time.Duration(settings.ConsolePollIntervalS) * time.Second)
		}
	}
}

func (r *runner) handleConfigCommand(payload []byte, now time.Time) {
	current := r.svc.Settings()
	next, err := ParseConfigPatch(payload, current)
	if err != nil {
		r.log.Warn("config rejected", "error", err.Error())
		r.publishConfigSnapshot()
		return
	}
	if next == current {
		r.publishConfigSnapshot()
		return
	}
	r.svc.setSettings(next)
	r.log.Info("config updated", "go_poll_interval_s", next.GoPollIntervalS,
		"console_poll_interval_s", next.ConsolePollIntervalS,
		"pause_start", next.PauseStart, "pause_end", next.PauseEnd)
	if next.GoPollIntervalS != current.GoPollIntervalS {
		r.nextGoAt = now
	}
	if next.ConsolePollIntervalS != current.ConsolePollIntervalS {
		r.nextConsoleAt = now
	}
	r.publishConfigSnapshot()
}

func (r *runner) ensureMQTT(ctx context.Context) {
	connected := r.client.IsConnected()
	if !connected && r.connectedFlag {
		r.connectedFlag = false
		r.svc.setMQTTConnected(false)
		r.log.Warn("mqtt disconnected")
		r.retryAt = time.Time{}
	}
	if connected {
		if !r.connectedFlag {
			r.connectedFlag = true
			r.svc.setMQTTConnected(true)
		}
		return
	}
	if time.Now().Before(r.retryAt) {
		return
	}
	if err := r.connect(); err != nil {
		r.svc.setMQTTConnected(false)
		r.retryAt = time.Now().Add(5 * time.Second)
		r.log.Warn("mqtt connect failed", "broker", safeBrokerLabel(r.cfg.MQTTURL), "error", err.Error(), "retry_in_s", 5)
		return
	}
	r.connectedFlag = true
	r.svc.setMQTTConnected(true)
	r.log.Info("mqtt connected", "broker", safeBrokerLabel(r.cfg.MQTTURL))
	if !r.loadedRetained {
		r.loadRetained(ctx)
		r.loadedRetained = true
	}
	r.resyncAfterConnect()
}

func (r *runner) shutdown() {
	if r.client.IsConnected() {
		token := r.client.Publish(r.availTopic, 1, true, []byte("offline"))
		if token.WaitTimeout(2 * time.Second) {
			_ = token.Error()
		}
		r.client.Disconnect(250)
	}
	r.svc.setMQTTConnected(false)
}

func (r *runner) run(ctx context.Context) error {
	defer r.shutdown()
	ticker := time.NewTicker(250 * time.Millisecond)
	defer ticker.Stop()
	for {
		if ctx.Err() != nil {
			return nil
		}
		r.ensureMQTT(ctx)
		r.maybePoll(ctx)
		select {
		case <-ctx.Done():
			return nil
		case payload := <-r.configCmdCh:
			r.handleConfigCommand(payload, time.Now())
		case <-r.lostCh:
		case <-ticker.C:
		}
	}
}

func main() {
	log := slog.New(slog.NewJSONHandler(os.Stdout, &slog.HandlerOptions{Level: slog.LevelInfo}))
	cfg, err := loadAppConfig(os.Getenv)
	if err != nil {
		log.Error("configuration error", "error", err.Error())
		os.Exit(1)
	}
	svc := newService(cfg, log)
	r := newRunner(svc, log)

	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()

	ln, err := net.Listen("tcp", cfg.ListenAddr)
	if err != nil {
		log.Error("health server listen failed", "listen_addr", cfg.ListenAddr, "error", err.Error())
		os.Exit(1)
	}
	server := &http.Server{Handler: http.HandlerFunc(svc.healthHandler)}
	go func() {
		if err := server.Serve(ln); err != nil && !errors.Is(err, http.ErrServerClosed) {
			log.Error("health server stopped", "error", err.Error())
		}
	}()

	settings := svc.Settings()
	log.Info("starting opencode-go-buddy backend", "version", backendVersion,
		"base_topic", cfg.BaseTopic, "discovery_prefix", cfg.DiscoveryPrefix,
		"mqtt_broker", safeBrokerLabel(cfg.MQTTURL), "listen_addr", cfg.ListenAddr,
		"timezone", cfg.Location.String(),
		"go_poll_interval_s", settings.GoPollIntervalS, "console_poll_interval_s", settings.ConsolePollIntervalS,
		"pause_start", settings.PauseStart, "pause_end", settings.PauseEnd)
	if err := r.run(ctx); err != nil {
		log.Error("service stopped", "error", err.Error())
		os.Exit(1)
	}
	shutdownCtx, cancel := context.WithTimeout(context.Background(), 3*time.Second)
	_ = server.Shutdown(shutdownCtx)
	cancel()
	_ = ln.Close()
	log.Info("stopped")
}
