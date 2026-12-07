# CPU-only source/parameter contracts. No app launch, native build, GPU,
# process-memory read, or simulated performance measurement occurs here.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$llpTimelinePath = Join-Path $PSScriptRoot 'SpotlightFlowBehavior.Tests.ps1'
$llpTimelineTokens = $null; $llpTimelineErrors = $null
$llpTimelineTree = [Management.Automation.Language.Parser]::ParseFile($llpTimelinePath, [ref]$llpTimelineTokens, [ref]$llpTimelineErrors)
if ($llpTimelineErrors.Count) { throw ($llpTimelineErrors | Out-String) }
function Assert-LlpTimelineContract([bool]$Condition, [string]$Message) { if (-not $Condition) { throw $Message } }
Assert-LlpTimelineContract (@($llpTimelineTree.ParamBlock.Parameters | Where-Object { $_.Name.VariablePath.UserPath -eq 'PostWorkloadMemoryTimeline' }).Count -eq 1) 'The explicit post-workload diagnostic parameter is missing.'
$llpTimelineGuard = @($llpTimelineTree.EndBlock.Statements | Where-Object {
    $_ -is [Management.Automation.Language.IfStatementAst] -and
    $_.Clauses[0].Item1.Extent.Text -eq '$PostWorkloadMemoryTimeline -and (-not $PerformanceOnly -or $MemoryMap)'
})
Assert-LlpTimelineContract ($llpTimelineGuard.Count -eq 1) 'The diagnostic must reject every non-PerformanceOnly route and MemoryMap before setup.'
$llpActualTimelineGuard = [scriptblock]::Create($llpTimelineGuard[0].Extent.Text)
$llpTimelineCases = 0
foreach ($llpDiagnostic in @($false, $true)) {
    foreach ($llpPerformance in @($false, $true)) {
        foreach ($llpMap in @($false, $true)) {
            $PostWorkloadMemoryTimeline = $llpDiagnostic; $PerformanceOnly = $llpPerformance; $MemoryMap = $llpMap
            $llpRejected = $false
            try { & $llpActualTimelineGuard }
            catch { if ($_.Exception.Message -notlike 'PostWorkloadMemoryTimeline requires*') { throw }; $llpRejected = $true }
            Assert-LlpTimelineContract ($llpRejected -eq ($llpDiagnostic -and (-not $llpPerformance -or $llpMap))) 'Actual diagnostic parameter guard admitted an invalid route.'
            ++$llpTimelineCases
        }
    }
}
Write-Output "PASS PostWorkloadMemoryTimeline_ActualParameterGuard cases=$llpTimelineCases scope=CPU-AST-only"

$llpHelper = @($llpTimelineTree.FindAll({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq 'Save-LlpPostWorkloadMemoryTimeline' }, $true))
Assert-LlpTimelineContract ($llpHelper.Count -eq 1) 'The separate post-workload diagnostic collector is missing or ambiguous.'
$llpPerformanceRoute = @($llpTimelineTree.FindAll({ param($n) $n -is [Management.Automation.Language.IfStatementAst] -and $n.Clauses[0].Item1.Extent.Text -eq '$PerformanceOnly' }, $true))
Assert-LlpTimelineContract ($llpPerformanceRoute.Count -eq 1) 'The normal performance route is missing or ambiguous.'
$llpPerformanceBody = $llpPerformanceRoute[0].Clauses[0].Item2
$llpCalls = @($llpTimelineTree.FindAll({ param($n) $n -is [Management.Automation.Language.CommandAst] -and $n.GetCommandName() -eq 'Save-LlpPostWorkloadMemoryTimeline' }, $true))
Assert-LlpTimelineContract ($llpCalls.Count -eq 1) 'The diagnostic must have one explicit invocation.'
$llpCallGuard = $llpCalls[0].Parent
while ($null -ne $llpCallGuard -and $llpCallGuard -isnot [Management.Automation.Language.IfStatementAst]) { $llpCallGuard = $llpCallGuard.Parent }
Assert-LlpTimelineContract ($null -ne $llpCallGuard -and $llpCallGuard.Clauses[0].Item1.Extent.Text -eq '$PostWorkloadMemoryTimeline') 'The extra scan/wait collector escaped its opt-in guard.'
Assert-LlpTimelineContract ($llpCalls[0].Extent.StartOffset -gt $llpPerformanceBody.Extent.StartOffset -and $llpCalls[0].Extent.EndOffset -lt $llpPerformanceBody.Extent.EndOffset) 'The diagnostic escaped the existing performance route.'
$llpPerformanceText = $llpPerformanceBody.Extent.Text
$llpWriteOffset = $llpPerformanceText.IndexOf('$llpPerformanceEvidence | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $llpPerformancePath -Encoding UTF8')
$llpCallOffset = $llpCalls[0].Extent.StartOffset - $llpPerformanceBody.Extent.StartOffset
$llpCloseOffset = $llpPerformanceText.IndexOf('::SendMessage($llpWindow, 0x0010,')
Assert-LlpTimelineContract ($llpWriteOffset -ge 0 -and $llpCallOffset -gt $llpWriteOffset -and $llpCloseOffset -gt $llpCallOffset) 'The original performance JSON must be finalized before extra diagnostics and before the same owned process exits.'
$llpOriginalTwoSeconds = @'
$llpHiddenPerformanceBefore = [LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)
        $llpHiddenStarted = [DateTime]::UtcNow
        Start-Sleep -Milliseconds 2000
        $llpHiddenElapsed = ([DateTime]::UtcNow - $llpHiddenStarted).TotalSeconds
        $llpHiddenPerformanceAfter = [LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)
'@
Assert-LlpTimelineContract ($llpPerformanceText.Replace("`r", '').Contains($llpOriginalTwoSeconds.Replace("`r", ''))) 'The original two-second wait/read/CPU window changed.'
foreach ($llpWorkload in @('foreach ($llpWarmOpen in 1..30)', 'foreach ($llpInteraction in 0..599)', 'foreach ($llpFocusChange in 1..20)')) {
    Assert-LlpTimelineContract ($llpPerformanceText.Contains($llpWorkload)) 'The original30/600/20 workload changed.'
}
Assert-LlpTimelineContract (-not $llpPerformanceText.Contains('ReadMemoryMap(') -and -not $llpPerformanceText.Contains('-SnapshotOnly')) 'The fair workload collector gained a memory scan or changed snapshot route.'
Write-Output 'PASS PostWorkloadMemoryTimeline_FairCollectorAndTwoSecondResultRemainSeparate scope=CPU-source-contract'

$llpSchedules = @($llpHelper[0].FindAll({ param($n) $n -is [Management.Automation.Language.ForEachStatementAst] -and $n.Variable.VariablePath.UserPath -eq 'llpPostAtMilliseconds' }, $true))
Assert-LlpTimelineContract ($llpSchedules.Count -eq 1) 'The post-result timeline schedule is missing or ambiguous.'
$llpSchedule = @(& ([scriptblock]::Create($llpSchedules[0].Condition.Extent.Text)))
Assert-LlpTimelineContract (($llpSchedule -join ',') -eq '2000,4000,6000,8000,20000,30000') 'The diagnostic must retain its post-result baseline plus4/6/8/20/30second targets.'
$llpHelperText = $llpHelper[0].Extent.Text
foreach ($llpRequired in @('post-workload-memory-timeline.json', 'ReadMemoryMap($llpProcess.Handle)', 'WindowProcessId($llpWindow)', 'SendMessageTimeout($llpWindow, 0x804B, [UIntPtr]::new([uint64]7)', 'cpuPercentSincePreviousSample', 'scheduledMilliseconds', 'elapsedSinceHiddenMilliseconds', 'mapStartedSinceHiddenMilliseconds', 'mapCompletedSinceHiddenMilliseconds', 'privateBytesBeforeScan', 'privateBytesAfterScan', 'originalTwoSecondObservation', 'diagnosticOnly = $true')) {
    Assert-LlpTimelineContract ($llpHelperText.Contains($llpRequired)) "The diagnostic lost required observation/safety field: $llpRequired"
}
foreach ($llpForbidden in @('EmptyWorkingSet', 'SetProcessWorkingSetSize', 'HeapCompact', 'ClearState', 'ReadProcessMemory', '0x0312', '0x000F', 'SetForegroundWindow', 'UpdateWindow', 'DwmFlush')) {
    Assert-LlpTimelineContract (-not $llpHelperText.Contains($llpForbidden)) "The read-only memory diagnostic gained unrelated action: $llpForbidden"
}
$llpOriginalAssignments = @($llpHelper[0].FindAll({ param($n) $n -is [Management.Automation.Language.AssignmentStatementAst] -and $n.Left.Extent.Text -match '^\$llp(?:PerformanceEvidence|HiddenPerformanceBefore|HiddenPerformanceAfter|HiddenElapsed|HiddenStarted)(?:\W|$)' }, $true))
Assert-LlpTimelineContract ($llpOriginalAssignments.Count -eq 0) 'The diagnostic mutates the already-final original performance observation.'
Write-Output 'PASS PostWorkloadMemoryTimeline_ActualScheduleMetadataAndReadOnlyOwnership scope=CPU-source-contract-not-process-memory-evidence'
