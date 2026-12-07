# Source-contract checks only; actual HWND round trips are verified by EvidenceOnly.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$llpSnapshotRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpHostSource = Get-Content -Raw -LiteralPath (Join-Path $llpSnapshotRoot 'src\LightLaunchpad.NativeUi\LightLaunchpad.NativeUi.cpp')
$llpFlowSource = Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'SpotlightFlowBehavior.Tests.ps1')
function Assert-LlpSnapshotContract([bool]$Condition, [string]$Message) { if (-not $Condition) { throw $Message } }
$llpSnapshotStart = $llpHostSource.IndexOf('case WmAdaptiveSnapshot:')
$llpSnapshotEnd = $llpHostSource.IndexOf('case WM_PAINT:', $llpSnapshotStart)
Assert-LlpSnapshotContract ($llpSnapshotStart -ge 0 -and $llpSnapshotEnd -gt $llpSnapshotStart) 'Snapshot command scope is missing.'
$llpSnapshotCase = $llpHostSource.Substring($llpSnapshotStart, $llpSnapshotEnd - $llpSnapshotStart)
Assert-LlpSnapshotContract ($llpSnapshotCase -match '(?s)^case WmAdaptiveSnapshot:\s*if \(wParam == 7\)\s*\{\s*return SpotlightDevelopmentFlowProbeEnabled\(\)\s*&& WriteSpotlightFlowReadyState\(true\) \? 1 : 0;\s*\}') 'Snapshot-only command must consume 7 before the repaint branch, including non-development callers.'
Assert-LlpSnapshotContract ($llpHostSource.Contains('bool WriteSpotlightFlowReadyState(bool readOnlySnapshot)')) 'Ready writer lacks the side-effect-free monitor selection path.'
Assert-LlpSnapshotContract ($llpHostSource.Contains('if (!ResolveRequestedTestMonitor(windowMonitor, &monitorInfo)) return false;')) 'Snapshot monitor failure must return false rather than hide or quit.'
Assert-LlpSnapshotContract ($llpHostSource.Contains('{ "readySnapshotProtocolVersion", 1 }')) 'Snapshot protocol capability is missing.'
Assert-LlpSnapshotContract ($llpFlowSource.Contains('public static extern IntPtr SendMessageTimeout(')) 'Snapshot IPC is not bounded.'
Assert-LlpSnapshotContract ($llpFlowSource.Contains('Get-LlpReadyState -SnapshotOnly')) 'Evidence does not request an acknowledged raw diagnostic snapshot.'
Assert-LlpSnapshotContract ($llpFlowSource.Contains('$script:llpMonitorReady = Get-LlpReadyState -SnapshotOnly')) 'Evidence move diagnostics still read a potentially stale ready publication.'
Assert-LlpSnapshotContract ($llpFlowSource.Contains('WindowProcessId($llpWindow) -ne [uint32]$llpProcess.Id')) 'Snapshot IPC omitted exact owned HWND/PID validation.'
$llpPerformanceStart = $llpFlowSource.IndexOf('    if ($PerformanceOnly) {')
$llpEvidenceStart = $llpFlowSource.IndexOf('    if ($EvidenceOnly) {', $llpPerformanceStart)
Assert-LlpSnapshotContract ($llpPerformanceStart -ge 0 -and $llpEvidenceStart -gt $llpPerformanceStart) 'Performance and Evidence scopes are not explicit.'
Assert-LlpSnapshotContract (-not $llpFlowSource.Substring($llpPerformanceStart, $llpEvidenceStart - $llpPerformanceStart).Contains('-SnapshotOnly')) 'Performance must retain the matched file-only collector.'
Write-Output 'PASS ReadySnapshot_DevelopmentOnlyNonRenderingSourceContract'

# Execute the actual EvidenceOnly predicates after their snapshot-read
# statement. No HWND/IPC is simulated or called: null means no fresh snapshot.
$llpSnapshotTokens = $null; $llpSnapshotErrors = $null
$llpFlowTree = [Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot 'SpotlightFlowBehavior.Tests.ps1'), [ref]$llpSnapshotTokens, [ref]$llpSnapshotErrors)
if ($llpSnapshotErrors.Count) { throw ($llpSnapshotErrors | Out-String) }
$llpCursorRoute = @($llpFlowTree.FindAll({ param($n) $n -is [Management.Automation.Language.IfStatementAst] -and $n.Clauses[0].Item1.Extent.Text -eq '$EvidenceInteraction -ne ''neutral''' }, $true))
Assert-LlpSnapshotContract ($llpCursorRoute.Count -eq 1) 'Nonneutral optical input route is missing or ambiguous.'
$llpCursorScope = $llpCursorRoute[0].Clauses[0].Item2.Extent.Text
Assert-LlpSnapshotContract ($llpCursorScope.Contains('GetCursorPos([ref]$llpBeforePhysicalCursor)') -and $llpCursorScope.Contains('$llpEvidenceOriginalCursor = $llpBeforePhysicalCursor') -and $llpCursorScope.Contains('SetCursorPos($llpPhysicalCursorX, $llpPhysicalCursorY)')) 'Nonneutral evidence does not preserve and place the physical cursor.'
Assert-LlpSnapshotContract ($llpCursorScope.Contains('GetCursorPos([ref]$llpObservedPhysicalCursor)') -and $llpCursorScope.Contains('([int]$llpObservedPhysicalCursor.X)') -and $llpCursorScope.Contains('([int]$llpObservedPhysicalCursor.Y)')) 'Physical optical input has no exact cursor readback.'
Assert-LlpSnapshotContract ($llpCursorScope.Contains('$llpPointerOwner | ConvertTo-Json -Depth 8 -Compress') -and $llpCursorScope.IndexOf('METRIC SpotlightEvidencePhysicalPointOwner ') -ge 0 -and $llpCursorScope.IndexOf('METRIC SpotlightEvidencePhysicalPointOwner ') -lt $llpCursorScope.IndexOf('Assert-Equal ($llpWindow.ToInt64()) ([long]$llpPointerOwner.rootHwnd)')) 'Full physical point-owner diagnostics must precede the unchanged exact HWND gate.'
Assert-LlpSnapshotContract ($llpCursorScope.IndexOf('SetCursorPos($llpPhysicalCursorX, $llpPhysicalCursorY)') -lt $llpCursorScope.IndexOf('SendMessage($llpWindow, 0x0200,')) 'Physical placement must precede the existing mouse-move route.'
Assert-LlpSnapshotContract ($llpCursorScope.IndexOf('Actual physical pointer input did not produce another presented material frame before press.') -lt $llpCursorScope.IndexOf('SendMessage($llpWindow, 0x0201,')) 'The existing frame observation must precede held press input.'
$llpCursorAncestor = $llpCursorRoute[0].Parent
while ($null -ne $llpCursorAncestor -and -not ($llpCursorAncestor -is [Management.Automation.Language.IfStatementAst] -and $llpCursorAncestor.Clauses[0].Item1.Extent.Text -eq '$EvidenceOnly')) { $llpCursorAncestor = $llpCursorAncestor.Parent }
Assert-LlpSnapshotContract ($null -ne $llpCursorAncestor) 'Physical cursor placement escaped EvidenceOnly.'
Assert-LlpSnapshotContract (-not $llpFlowSource.Substring($llpPerformanceStart, $llpEvidenceStart - $llpPerformanceStart).Contains('SetCursorPos')) 'The matched performance route must not move the physical cursor.'
$llpOuterTry = @($llpFlowTree.EndBlock.Statements | Where-Object { $_ -is [Management.Automation.Language.TryStatementAst] })[-1]
Assert-LlpSnapshotContract ($llpOuterTry.Finally.Extent.Text.Contains('SetCursorPos($llpEvidenceOriginalCursor.X, $llpEvidenceOriginalCursor.Y)') -and $llpOuterTry.Finally.Extent.Text.Contains('GetCursorPos([ref]$llpRestoredEvidenceCursor)')) 'Outer finally must restore and verify the original physical cursor.'
# Execute the actual coordinate expressions, not a second geometry formula.
$llpCursorAssignments = @($llpCursorRoute[0].FindAll({ param($n) $n -is [Management.Automation.Language.AssignmentStatementAst] -and $n.Left.Extent.Text -in @('$llpPhysicalCursorX', '$llpPhysicalCursorY') }, $true))
Assert-LlpSnapshotContract ($llpCursorAssignments.Count -eq 2) 'Physical coordinate derivation is missing or ambiguous.'
$llpCoordinateRoute = [scriptblock]::Create(($llpCursorAssignments | ForEach-Object { $_.Extent.Text }) -join [Environment]::NewLine)
foreach ($llpCoordinateCase in @(
    @{ left = 417; top = 96; x = 69; y = 69; expectedX = 486; expectedY = 165 },
    @{ left = -1440; top = -720; x = 1401; y = 936; expectedX = -39; expectedY = 216 })) {
    $llpWindowRect = [pscustomobject]@{ Left = $llpCoordinateCase.left; Top = $llpCoordinateCase.top }
    $llpLightX = $llpCoordinateCase.x; $llpLightY = $llpCoordinateCase.y
    . $llpCoordinateRoute
    Assert-LlpSnapshotContract ($llpPhysicalCursorX -eq $llpCoordinateCase.expectedX -and $llpPhysicalCursorY -eq $llpCoordinateCase.expectedY) 'Actual optical cursor coordinates lost the physical HWND offset.'
}
Write-Output 'PASS ReadySnapshot_PhysicalCursorEvidenceRoute scope=CPU-AST-and-coordinate-expressions-not-cursor-PInvoke'
$llpMonitorRoute = @($llpFlowTree.FindAll({ param($n) $n -is [Management.Automation.Language.IfStatementAst] -and $n.Extent.Text.Contains('Visible Spotlight evidence did not publish an acknowledged monitor snapshot.') }, $true))
Assert-LlpSnapshotContract ($llpMonitorRoute.Count -eq 1) 'Initial acknowledged monitor route is missing or ambiguous.'
Assert-LlpSnapshotContract ($llpMonitorRoute[0].Clauses[0].Item1.Extent.Text -eq '$EvidenceOnly') 'Initial acknowledged monitor polling escaped EvidenceOnly.'
Assert-LlpSnapshotContract ($llpMonitorRoute[0].Clauses[0].Item2.Extent.Text.Contains('} 3000 ') -and $llpMonitorRoute[0].Clauses[0].Item2.Extent.Text.Contains('return $null -ne $script:llpMonitorReady')) 'Initial monitor route is not a bounded fresh acknowledgement wait.'
Assert-LlpSnapshotContract ($llpMonitorRoute[0].ElseClause.Extent.Text -eq '{ $script:llpMonitorReady = Get-LlpReadyState }') 'NonEvidence initial monitor route changed its single file-only read.'
$llpPredicates = @()
$llpHeldReaderPredicates = @()
foreach ($llpPoll in $llpFlowTree.FindAll({ param($n) $n -is [Management.Automation.Language.CommandAst] -and $n.GetCommandName() -eq 'Wait-LlpCondition' }, $true)) {
    if ($llpPoll.CommandElements.Count -lt 2 -or $llpPoll.CommandElements[1] -isnot [Management.Automation.Language.ScriptBlockExpressionAst]) { continue }
    $llpStatements = @($llpPoll.CommandElements[1].ScriptBlock.EndBlock.Statements)
    for ($llpReadIndex = 0; $llpReadIndex -lt $llpStatements.Count; ++$llpReadIndex) {
        $llpRead = $llpStatements[$llpReadIndex]
        if ($llpRead -is [Management.Automation.Language.AssignmentStatementAst] -and $llpRead.Left.Extent.Text -in @('$script:llpMaterialReady', '$script:llpMonitorReady', '$script:llpTerminalEvidence') -and $llpRead.Right.Extent.Text -eq 'Get-LlpReadyState -SnapshotOnly') {
            $llpText = (@($llpStatements | Select-Object -Skip ($llpReadIndex + 1) | ForEach-Object { $_.Extent.Text }) -join [Environment]::NewLine)
            if ($llpText.Contains('$llpSnapshotObservation.attempts')) {
                # This predicate intentionally releases an owned reader after
                # its denied first observation. Test that branch separately;
                # it is not a side-effect-free null-state predicate.
                Assert-LlpSnapshotContract ($llpPoll.Extent.Text.Contains('} 3000 ')) 'Owned-reader ACK observation lost its existing bound.'
                $llpHeldReaderPredicates += [scriptblock]::Create($llpText.Replace('Assert-True ', 'Assert-LlpSnapshotContract '))
                continue
            }
            $llpPredicates += [pscustomobject]@{ source = $llpText; run = [scriptblock]::Create($llpText) }
        }
    }
}
Assert-LlpSnapshotContract ($llpHeldReaderPredicates.Count -eq 1) 'Owned-reader denied-then-release observation is missing or ambiguous.'
# Only execute post-read control flow, using a disposal sentinel instead of a
# file/IPC mock. Real HWND publication and its ACK remain actual-window gates.
$llpSnapshotObservation = [pscustomobject]@{ attempts = 1 }
$llpHeldReadyReader = [pscustomobject]@{ disposed = $false }
$llpHeldReadyReader | Add-Member -MemberType ScriptMethod -Name Dispose -Value { $this.disposed = $true }
$script:llpMaterialReady = $null
Assert-LlpSnapshotContract (-not (& $llpHeldReaderPredicates[0]) -and $llpHeldReadyReader.disposed) 'Denied first observation must release its reader and keep waiting.'
$llpSnapshotObservation.attempts = 2
$llpHeldReadyReader.disposed = $false
$script:llpMaterialReady = [pscustomobject]@{ source = 'current-ACK-state' }
Assert-LlpSnapshotContract ((& $llpHeldReaderPredicates[0]) -and -not $llpHeldReadyReader.disposed) 'Fresh ACK must finish without repeating reader release.'
$llpSnapshotObservation.attempts = 1
$llpRejectedUnexpectedAck = $false
try { & $llpHeldReaderPredicates[0] | Out-Null }
catch { if ($_.Exception.Message -notlike '*blocked ready publication*') { throw }; $llpRejectedUnexpectedAck = $true }
Assert-LlpSnapshotContract $llpRejectedUnexpectedAck 'Owned-reader control accepted an impossible first ACK.'
Write-Output 'PASS ReadySnapshot_OwnedReaderDeniedThenFreshAckPredicate scope=CPU-post-read-control-only'
Assert-LlpSnapshotContract ($llpPredicates.Count -gt 0) 'Actual EvidenceOnly snapshot predicates are missing.'
foreach ($llpPredicate in $llpPredicates) {
    $script:llpMaterialReady = $null
    $script:llpMonitorReady = $null
    $script:llpTerminalEvidence = $null
    $llpNullResult = & $llpPredicate.run
    Assert-LlpSnapshotContract ($llpNullResult -is [bool] -and -not $llpNullResult) 'A null acknowledged snapshot did not keep the actual evidence predicate waiting.'
}
$llpMonitorPredicates = @($llpPredicates | Where-Object { $_.source.Contains('return $null -ne $script:llpMonitorReady') })
Assert-LlpSnapshotContract ($llpMonitorPredicates.Count -eq 2) 'Initial and moved fresh-monitor predicates are missing.'
$script:llpMonitorReady = [pscustomobject]@{ monitorDevice = '\\.\DISPLAY1' }
foreach ($llpPredicate in $llpMonitorPredicates) { Assert-LlpSnapshotContract (& $llpPredicate.run) 'A current non-null monitor snapshot no longer completes its acknowledgement wait.' }
foreach ($llpField in @('materialEvidenceBaselineCaptured', 'materialEvidenceCandidateCaptured')) {
    $llpPredicate = @($llpPredicates | Where-Object { $_.source.Contains("Properties['$llpField']") })
    Assert-LlpSnapshotContract ($llpPredicate.Count -eq 1) "Missing unique actual $llpField predicate."
    foreach ($llpValue in @($false, $true)) {
        $script:llpMaterialReady = [pscustomobject]@{ $llpField = $llpValue }
        Assert-LlpSnapshotContract ((& $llpPredicate[0].run) -eq $llpValue) "Actual $llpField predicate changed its captured-state condition."
    }
    $script:llpMaterialReady = [pscustomobject]@{}
    Assert-LlpSnapshotContract (-not (& $llpPredicate[0].run)) "Missing $llpField was treated as captured."
}
$llpReleaseIdle = @($llpPredicates | Where-Object { $_.source.Contains('motionOpticalPress -eq 0 -and') })
Assert-LlpSnapshotContract ($llpReleaseIdle.Count -eq 1) 'Actual released optical idle predicate is missing.'
$script:llpMaterialReady = [pscustomobject]@{ motionOpticalPress = 0.0; motionActive = $false }
Assert-LlpSnapshotContract (& $llpReleaseIdle[0].run) 'Actual released-idle state was no longer accepted.'
$llpSettled = @($llpPredicates | Where-Object { $_.source.Contains('$llpOpticalPressSettled =') })
Assert-LlpSnapshotContract ($llpSettled.Count -eq 1) 'Actual final requested optical-strength predicate is missing.'
$EvidenceInteraction = 'pressed'; $EvidencePolicy = 'normal'; $llpEvidenceSolid = $false
$script:llpMaterialReady = [pscustomobject]@{ motionOpticalPress = 0.0; motionActive = $false; motionOpacity = 1.0 }
Assert-LlpSnapshotContract (-not (& $llpSettled[0].run)) 'Final pressed evidence accepted an obsolete released idle frame.'
$script:llpMaterialReady.motionOpticalPress = 1.0
Assert-LlpSnapshotContract (& $llpSettled[0].run) 'Final pressed evidence rejected its actual fully held idle frame.'
Write-Output "PASS ReadySnapshot_ActualEvidencePredicatesRejectNull polls=$($llpPredicates.Count) scope=CPU-predicates-only-not-HWND-roundtrip"
