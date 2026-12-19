# Local live-API probe for OpenCode Go Buddy.
# Reads keys from $env:GO_KEY and $env:CONSOLE_KEY; never prints them.
# Run:  powershell -NoProfile -ExecutionPolicy Bypass -File tools\probe.ps1
$ErrorActionPreference = 'Continue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$goKey = $env:GO_KEY
$consoleKey = $env:CONSOLE_KEY
if ([string]::IsNullOrWhiteSpace($goKey) -or [string]::IsNullOrWhiteSpace($consoleKey)) {
    Write-Host 'Missing GO_KEY and/or CONSOLE_KEY environment variables.'
    Write-Host 'Set them in this shell first (do not paste keys into chat):'
    Write-Host '  $env:GO_KEY="..."; $env:CONSOLE_KEY="..."'
    exit 2
}

function Invoke-Capture {
    param([string]$Uri, [hashtable]$Headers, [string]$Accept = 'application/json')
    $h = @{}
    if ($null -ne $Headers) { foreach ($k in $Headers.Keys) { $h[$k] = $Headers[$k] } }
    $h['Accept'] = $Accept
    try {
        $r = Invoke-WebRequest -UseBasicParsing -Method Get -Uri $Uri -Headers $h -ErrorAction Stop
        return [pscustomobject]@{ Status = [int]$r.StatusCode; Body = $r.Content }
    } catch {
        $resp = $_.Exception.Response
        if ($null -ne $resp) {
            $code = [int]$resp.StatusCode
            $body = ''
            try { if ($null -ne $_.ErrorDetails -and $null -ne $_.ErrorDetails.Message) { $body = [string]$_.ErrorDetails.Message } } catch { }
            if ([string]::IsNullOrEmpty($body)) {
                try {
                    $stream = $resp.GetResponseStream()
                    if ($null -ne $stream) {
                        $reader = New-Object System.IO.StreamReader($stream)
                        $body = $reader.ReadToEnd()
                    }
                } catch { }
            }
            return [pscustomobject]@{ Status = $code; Body = $body }
        }
        return [pscustomobject]@{ Status = -1; Body = $_.Exception.Message }
    }
}

function Body-Text {
    param($Body)
    if ($Body -is [byte[]]) { return [Text.Encoding]::UTF8.GetString($Body) }
    if ($null -eq $Body) { return '' }
    return [string]$Body
}

function To-Num {
    param($Value)
    if ($null -eq $Value -or [string]::IsNullOrWhiteSpace([string]$Value)) { return [int64]0 }
    return [int64]$Value
}

Write-Host '== [1] Go usage =='
$go = Invoke-Capture -Uri 'https://opencode.ai/inference/go/v1/usage' -Headers @{ Authorization = "Bearer $goKey" }
Write-Host ("HTTP " + $go.Status)
if ($go.Status -eq 200) {
    try {
        $u = (Body-Text $go.Body) | ConvertFrom-Json
        foreach ($name in @('rolling', 'weekly', 'monthly')) {
            $m = $u.usage.$name
            Write-Host ("  {0,-8} status={1} percent={2} resetsAt={3}" -f $name, $m.status, $m.percent, $m.resetsAt)
        }
    } catch {
        Write-Host ("  parse error: " + $_.Exception.Message)
    }
}

Write-Host ''
Write-Host '== [2] Console identity (/api/v2/me) =='
$me = Invoke-Capture -Uri 'https://opencode.ai/console/api/v2/me' -Headers @{ Authorization = "Bearer $consoleKey" }
Write-Host ("HTTP " + $me.Status)
$userId = $null
$workspaceId = $null
if ($me.Status -eq 200) {
    try {
        $m = (Body-Text $me.Body) | ConvertFrom-Json
        $kind = [string]$m.credential.kind
        if ($null -ne $m.credential.user) { $userId = [string]$m.credential.user.id }
        if ($null -ne $m.workspace) { $workspaceId = [string]$m.workspace.id }
        Write-Host ("  credential.kind = " + $kind)
        Write-Host ("  workspace.id = " + $workspaceId)
        Write-Host ("  user.id = " + $userId)
        $scopes = @()
        if ($null -ne $m.scopes) { $scopes = @($m.scopes) }
        Write-Host ("  scopes = " + (($scopes | ForEach-Object { [string]$_ }) -join ', '))
    } catch {
        Write-Host ("  parse error: " + $_.Exception.Message)
    }
}

Write-Host ''
Write-Host '== [3] Usage export (current + previous UTC month) =='
if (-not [string]::IsNullOrEmpty($userId)) {
    $enc = [uri]::EscapeDataString($userId)
    $url = "https://opencode.ai/console/api/v2/usage/export?range=90d&user_id=$enc"
    $ex = Invoke-Capture -Uri $url -Headers @{ Authorization = "Bearer $consoleKey" } -Accept 'text/csv'
    Write-Host ("HTTP " + $ex.Status)
    if ($ex.Status -eq 200) {
        try {
            $csv = Body-Text $ex.Body
            $rows = @($csv | ConvertFrom-Csv)
            $now = [DateTime]::UtcNow
            $monthStart = $now.ToString('yyyy-MM-01')
            $prevStart = $now.AddMonths(-1).ToString('yyyy-MM-01')
            [int64]$curReq = 0; [int64]$curTok = 0; [double]$curCost = 0.0; $curRows = 0
            [int64]$prevReq = 0; [int64]$prevTok = 0; [double]$prevCost = 0.0; $prevRows = 0
            foreach ($row in $rows) {
                $day = [string]$row.day
                if ([string]::IsNullOrEmpty($day)) { continue }
                $req = To-Num $row.requests
                $tok = (To-Num $row.input_tokens) + (To-Num $row.output_tokens) + (To-Num $row.cache_read_tokens) + (To-Num $row.cache_write_5m_tokens) + (To-Num $row.cache_write_1h_tokens)
                $cost = (To-Num $row.cost_micro_cents) / 100000000.0
                if ($day -ge $monthStart) {
                    $curReq += $req; $curTok += $tok; $curCost += $cost; $curRows++
                } elseif ($day -ge $prevStart -and $day -lt $monthStart) {
                    $prevReq += $req; $prevTok += $tok; $prevCost += $cost; $prevRows++
                }
            }
            Write-Host ("  month-to-date since {0} UTC: rows={1} requests={2} tokens={3} cost=`${4:N2}" -f $monthStart, $curRows, $curReq, $curTok, $curCost)
            Write-Host ("  previous UTC month: rows={0} requests={1} tokens={2} cost=`${3:N2}" -f $prevRows, $prevReq, $prevTok, $prevCost)
        } catch {
            Write-Host ("  parse error: " + $_.Exception.Message)
        }
    }
} else {
    Write-Host 'Skipped (no user id from /api/v2/me).'
}

Write-Host ''
Write-Host '== [4] Console current budgets (internal endpoint) =='
$cbHeaders = @{ Authorization = "Bearer $consoleKey" }
if (-not [string]::IsNullOrEmpty($workspaceId)) { $cbHeaders['x-org-id'] = $workspaceId }
$cb = Invoke-Capture -Uri 'https://opencode.ai/console/api/policies/current-budgets' -Headers $cbHeaders
Write-Host ("HTTP " + $cb.Status)
if ($cb.Status -eq 200) {
    try {
        $parsed = (Body-Text $cb.Body) | ConvertFrom-Json
        $items = @()
        if ($null -ne $parsed) { $items = @($parsed) }
        if ($items.Count -eq 0) { Write-Host '  (empty array)' }
        foreach ($b in $items) {
            Write-Host ("  limitDollars={0} spentDollars={1} resetsAt={2} coverage={3} per={4} shared={5}" -f $b.limitDollars, $b.spentDollars, $b.resetsAt, $b.coverage, $b.per, $b.shared)
        }
    } catch {
        Write-Host ("  parse error: " + $_.Exception.Message)
    }
}

Write-Host ''
Write-Host '== [5] Member budgets (public v2 endpoint, deprecated) =='
$mb = Invoke-Capture -Uri 'https://opencode.ai/console/api/v2/budgets/members' -Headers @{ Authorization = "Bearer $consoleKey" }
Write-Host ("HTTP " + $mb.Status)
if ($mb.Status -eq 200) {
    try {
        $parsed = (Body-Text $mb.Body) | ConvertFrom-Json
        $items = @()
        if ($null -ne $parsed) { $items = @($parsed) }
        $found = $false
        foreach ($row in $items) {
            if ([string]$row.user_id -eq [string]$userId) {
                $found = $true
                Write-Host ("  user_id={0} limit_micro_cents={1} spent_micro_cents={2} exceeded={3} resets_at={4}" -f $row.user_id, $row.limit_micro_cents, $row.spent_micro_cents, $row.exceeded, $row.resets_at)
            }
        }
        if (-not $found) { Write-Host '  no entry for the caller user id' }
    } catch {
        Write-Host ("  parse error: " + $_.Exception.Message)
    }
}
