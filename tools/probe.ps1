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

function To-UtcDateTime {
    param($Value)
    if ($null -eq $Value) { return $null }
    if ($Value -is [DateTime]) { return $Value.ToUniversalTime() }
    if ($Value -is [DateTimeOffset]) { return $Value.UtcDateTime }
    try {
        return [DateTimeOffset]::Parse([string]$Value, [Globalization.CultureInfo]::InvariantCulture).UtcDateTime
    } catch {
        return $null
    }
}

Write-Host '== [1] Go usage =='
$go = Invoke-Capture -Uri 'https://opencode.ai/inference/go/v1/usage' -Headers @{ Authorization = "Bearer $goKey" }
Write-Host ("HTTP " + $go.Status)
$goResetAt = $null
if ($go.Status -eq 200) {
    try {
        $u = (Body-Text $go.Body) | ConvertFrom-Json
        foreach ($name in @('rolling', 'weekly', 'monthly')) {
            $m = $u.usage.$name
            Write-Host ("  {0,-8} status={1} percent={2} resetsAt={3}" -f $name, $m.status, $m.percent, $m.resetsAt)
        }
        $goResetAt = To-UtcDateTime $u.usage.monthly.resetsAt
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
Write-Host '== [3] Go billing period and usage summary (current period, legacy keys included) =='
if ([string]::IsNullOrEmpty($userId) -or $null -eq $goResetAt) {
    Write-Host 'Skipped (need /api/v2/me user id and Go monthly resetsAt).'
} else {
    $enc = [uri]::EscapeDataString($userId)
    $sumHeaders = @{ Authorization = "Bearer $consoleKey" }
    if (-not [string]::IsNullOrEmpty($workspaceId)) { $sumHeaders['x-org-id'] = $workspaceId }
    $now = [DateTime]::UtcNow
    $periodStart = $goResetAt.AddMonths(-1)
    $from = $periodStart.ToString('yyyy-MM-dd')
    $resetDay = $goResetAt.AddDays(-1).ToString('yyyy-MM-dd')
    $todayDate = $now.ToString('yyyy-MM-dd')
    if ($todayDate -lt $resetDay) { $to = $todayDate } else { $to = $resetDay }
    Write-Host ("  period start={0} resets={1}" -f $periodStart.ToString('yyyy-MM-ddTHH:mm:ssZ'), $goResetAt.ToString('yyyy-MM-ddTHH:mm:ssZ'))
    $url = "https://opencode.ai/console/api/usage/summary?range=30d&from=$from&to=$to&userId=$enc&includeLegacyKeys=true"
    $sm = Invoke-Capture -Uri $url -Headers $sumHeaders
    Write-Host ("usage/summary HTTP " + $sm.Status)
    if ($sm.Status -eq 200) {
        try {
            $j = (Body-Text $sm.Body) | ConvertFrom-Json
            $requests = To-Num $j.totalRequests
            $tokens = (To-Num $j.totalInputTokens) + (To-Num $j.totalOutputTokens) + (To-Num $j.totalCacheReadTokens) + (To-Num $j.totalCacheWrite5mTokens) + (To-Num $j.totalCacheWrite1hTokens)
            $cost = 0.0
            if ($null -ne $j.totalCostMicroCents) { $cost = [double]$j.totalCostMicroCents / 100000000.0 }
            Write-Host ("  {0}..{1}: cost=`${2:F2} requests={3} tokens={4}" -f $from, $to, $cost, $requests, $tokens)
        } catch {
            Write-Host ("  summary parse error: " + $_.Exception.Message)
        }
    }
}

Write-Host ''
Write-Host '== [4] API key usage share (current period) =='
if ([string]::IsNullOrEmpty($userId) -or $null -eq $goResetAt) {
    Write-Host 'Skipped (need /api/v2/me user id and Go monthly resetsAt).'
} else {
    $now = [DateTime]::UtcNow
    $periodStart = $goResetAt.AddMonths(-1)
    $from = $periodStart.ToString('yyyy-MM-dd')
    $resetDay = $goResetAt.AddDays(-1).ToString('yyyy-MM-dd')
    $todayDate = $now.ToString('yyyy-MM-dd')
    if ($todayDate -lt $resetDay) { $to = $todayDate } else { $to = $resetDay }
    $sumHeaders = @{ Authorization = "Bearer $consoleKey" }
    if (-not [string]::IsNullOrEmpty($workspaceId)) { $sumHeaders['x-org-id'] = $workspaceId }
    $url = "https://opencode.ai/console/api/usage/keys?range=30d&from=$from&to=$to"
    $kr = Invoke-Capture -Uri $url -Headers $sumHeaders
    Write-Host ("usage/keys HTTP " + $kr.Status)
    if ($kr.Status -eq 200) {
        try {
            $parsed = (Body-Text $kr.Body) | ConvertFrom-Json
            $items = @()
            if ($null -ne $parsed) { $items = @($parsed) }
            $total = 0.0
            foreach ($item in $items) {
                if ($null -ne $item.totalCostMicroCents) { $total += [double]$item.totalCostMicroCents }
            }
            $sorted = @($items | Where-Object { $null -ne $_.totalCostMicroCents -and [double]$_.totalCostMicroCents -gt 0 } |
                Sort-Object @{Expression = { [double]$_.totalCostMicroCents }; Descending = $true })
            if ($sorted.Count -eq 0) {
                Write-Host '  no positive key cost for this period'
            }
            foreach ($item in $sorted) {
                $name = [string]$item.name
                if ([string]::IsNullOrWhiteSpace($name)) { $name = [string]$item.serviceAccountName }
                if ([string]::IsNullOrWhiteSpace($name)) { $name = 'Removed key' }
                $costMicro = [double]$item.totalCostMicroCents
                $cost = $costMicro / 100000000.0
                $pct = 0
                if ($total -gt 0) {
                    $pct = [int][math]::Round($costMicro * 100.0 / $total, 0, [MidpointRounding]::AwayFromZero)
                }
                Write-Host ("  {0}: {1}% cost=`${2:F2}" -f $name, $pct, $cost)
            }
        } catch {
            Write-Host ("  keys parse error: " + $_.Exception.Message)
        }
    }
}
