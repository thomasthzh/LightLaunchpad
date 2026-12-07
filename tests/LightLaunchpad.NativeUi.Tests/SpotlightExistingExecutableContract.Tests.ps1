# CPU-only parameter guards, not executable verification or memory sampling.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$llpGuardTokens = $null; $llpGuardErrors = $null
$llpGuardTree = [Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot 'SpotlightFlowBehavior.Tests.ps1'), [ref]$llpGuardTokens, [ref]$llpGuardErrors)
if ($llpGuardErrors.Count) { throw ($llpGuardErrors | Out-String) }
$llpExistingGuard = @($llpGuardTree.EndBlock.Statements | Where-Object { $_ -is [Management.Automation.Language.IfStatementAst] -and $_.Clauses[0].Item1.Extent.Text.Contains('[string]::IsNullOrWhiteSpace($ExistingExecutableSha256)') })
$llpMapGuard = @($llpGuardTree.EndBlock.Statements | Where-Object { $_ -is [Management.Automation.Language.IfStatementAst] -and $_.Clauses[0].Item1.Extent.Text -eq '$MemoryMap -and -not $HiddenResourcesOnly' })
if ($llpExistingGuard.Count -ne 1 -or $llpMapGuard.Count -ne 1) { throw 'Actual executable or MemoryMap guard is missing or ambiguous.' }
$llpActualGuards = [scriptblock]::Create($llpExistingGuard[0].Extent.Text + [Environment]::NewLine + $llpMapGuard[0].Extent.Text)
$llpGuardCases = 0
function Test-LlpActualGuards([string]$Mode, [string]$Path, [string]$Sha, [bool]$Map, [bool]$Reject) {
    $DisplayExperienceOnly = $Mode -eq 'display'
    $EvidenceOnly = $Mode -eq 'evidence'
    $PerformanceOnly = $Mode -eq 'performance'
    $HiddenResourcesOnly = $Mode -eq 'hidden'
    $ExistingExecutable = $Path; $ExistingExecutableSha256 = $Sha; $MemoryMap = $Map
    $llpRejected = $false
    try { & $llpActualGuards }
    catch {
        if ($_.Exception.Message -notmatch '^(ExistingExecutable requires |MemoryMap is a diagnostic adjunct )') { throw }
        $llpRejected = $true
    }
    if ($llpRejected -ne $Reject) { throw "Actual parameter guards mode=$Mode map=$Map rejected=$llpRejected expected=$Reject." }
    ++$script:llpGuardCases
}
$llpGuardPath = 'C:\CPU-fixture-only\exact-development.exe'
$llpGuardSha = 'a' * 64
foreach ($llpGuardMode in @('display', 'evidence', 'performance', 'hidden')) {
    Test-LlpActualGuards $llpGuardMode $llpGuardPath $llpGuardSha $false $false
}
Test-LlpActualGuards 'hidden' $llpGuardPath $llpGuardSha $true $false
Test-LlpActualGuards 'default' $llpGuardPath $llpGuardSha $false $true
Test-LlpActualGuards 'hidden' '' $llpGuardSha $false $true
Test-LlpActualGuards 'hidden' $llpGuardPath '' $false $true
foreach ($llpInvalidSha in @(('g' * 64), ('a' * 63), ('a' * 65))) {
    Test-LlpActualGuards 'hidden' $llpGuardPath $llpInvalidSha $false $true
}
foreach ($llpGuardMode in @('default', 'display', 'evidence', 'performance')) {
    Test-LlpActualGuards $llpGuardMode '' '' $true $true
}
Test-LlpActualGuards 'default' '' '' $false $false
Write-Output "PASS SpotlightExistingExecutable_ActualParameterGuards cases=$llpGuardCases scope=CPU-AST-only-not-EXE-identity-or-memory-model"
