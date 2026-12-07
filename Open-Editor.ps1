[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$ProjectFile,
    [string]$EngineRoot = $env:UE_5_8_ROOT,
    [string]$CacheRoot = (Join-Path $env:LOCALAPPDATA 'UE-Codex-Assistant\adapter'),
    [switch]$CheckOnly,
    [switch]$SmokeTest
)
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path -LiteralPath $ProjectFile).Path
$projectDir = Split-Path -LiteralPath $project
$plugin = Join-Path $projectDir 'Plugins\AIAssistant'
$platform = 'Engine\Binaries\Win64'
if (!$EngineRoot) {
    $manifest = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    $roots = @()
    if (Test-Path -LiteralPath $manifest) {
        $roots += (Get-Content -Raw -LiteralPath $manifest | ConvertFrom-Json).InstallationList |
            Where-Object AppName -eq 'UE_5.8' | Select-Object -ExpandProperty InstallLocation
    }
    $roots += (Get-ItemProperty 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.8' -ErrorAction SilentlyContinue).InstalledDirectory
    $EngineRoot = $roots | Where-Object { $_ -and (Test-Path -LiteralPath (Join-Path $_ "$platform\UnrealEditor.exe")) } | Select-Object -First 1
}
if (!$EngineRoot) { throw 'UE 5.8 not found. Set UE_5_8_ROOT to your engine installation folder.' }
$editor = Join-Path $EngineRoot "$platform\UnrealEditor.exe"
$module = Get-Content -Raw -LiteralPath "$plugin\Binaries\Win64\UnrealEditor.modules" | ConvertFrom-Json
$installed = Get-Content -Raw -LiteralPath "$EngineRoot\$platform\UnrealEditor.modules" | ConvertFrom-Json
if (!(Test-Path -LiteralPath $project) -or !(Test-Path -LiteralPath $editor) -or
    !(Test-Path -LiteralPath "$plugin\Binaries\Win64\$($module.Modules.AIAssistant)")) { throw 'Project, editor or plugin files missing. Check the engine folder and build the plugin for this project.' }
if ($installed.BuildId -ne $module.BuildId) { throw "UE build mismatch. The plugin requires BuildId $($module.BuildId). Installed: $($installed.BuildId)." }
$node = (Get-Command node.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1).Source
if (!$node -or (& $node -p "process.arch === 'x64' && Number(process.versions.node.split('.')[0]) >= 20") -ne 'true') {
    throw 'Install Windows x64 Node.js 22 LTS (with npm), then reopen this launcher.'
}
$hash = (Get-FileHash -LiteralPath "$PSScriptRoot\adapter\package-lock.json").Hash
$install = Join-Path $CacheRoot $hash
$adapter = Join-Path $install 'node_modules\@agentclientprotocol\codex-acp\dist\index.js'
$cli = Join-Path $install 'node_modules\@openai\codex\bin\codex.js'
$ready = Join-Path $install 'installed.ok'
$mutex = [Threading.Mutex]::new($false, "Local\UECodexInstall-$hash")
$locked = $false
try {
    try { $locked = $mutex.WaitOne([TimeSpan]::FromMinutes(10)) }
    catch [Threading.AbandonedMutexException] { $locked = $true }
    if (!$locked) { throw 'Another adapter installation is still running. Try again after it finishes.' }
    if (!(Test-Path -LiteralPath $ready) -or !(Test-Path -LiteralPath $adapter) -or !(Test-Path -LiteralPath $cli)) {
        $npm = (Get-Command npm.cmd -CommandType Application).Source
        New-Item -ItemType Directory -Force -Path $install | Out-Null
        Copy-Item -LiteralPath "$PSScriptRoot\adapter\package.json","$PSScriptRoot\adapter\package-lock.json" -Destination $install -Force
        Push-Location -LiteralPath $install
        try {
            & $npm ci --include=optional --ignore-scripts --no-audit --no-fund
            if ($LASTEXITCODE -ne 0) { throw 'Adapter download failed. Check npm registry access, then rerun.' }
            & $node $cli --version
            if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $adapter)) { throw 'Incomplete Windows adapter installation.' }
            [IO.File]::WriteAllText($ready,$hash)
        } finally { Pop-Location }
    }
} finally { if ($locked) { $mutex.ReleaseMutex() }; $mutex.Dispose() }
& $node $cli login status
if ($LASTEXITCODE -ne 0) {
    if ($CheckOnly -or $SmokeTest) { throw 'Codex login required. Run the launcher normally to sign in.' }
    & $node $cli login
    if ($LASTEXITCODE -ne 0) { throw 'Codex login did not complete.' }
}
# Limit the assistant session to the MCP endpoint supplied by the current editor.
Push-Location -LiteralPath $projectDir
try { $serverList = & $node $cli mcp list --json; $listExit = $LASTEXITCODE } finally { Pop-Location }
if ($listExit -ne 0) { throw 'Could not read the current Codex MCP settings.' }
$overrides = @{}
foreach ($server in (($serverList -join "`n") | ConvertFrom-Json)) {
    if ($server.name) { $overrides[$server.name] = @{enabled=$false} }
}
if ($CheckOnly) { Write-Host "Ready: $project (UE BuildId $($module.BuildId))"; return }
$listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
$listener.Start()
try { $port = $listener.LocalEndpoint.Port } finally { $listener.Stop() }
$launch = [Diagnostics.ProcessStartInfo]::new()
$launch.FileName = $editor
$launch.WorkingDirectory = $projectDir
$launch.UseShellExecute = $false
$commands = "ModelContextProtocol.StartServer $port"
if ($SmokeTest) { $commands += ',Automation RunTests AI.Assistant.AssetDrop.LivePanel' }
$launch.Arguments = '"{0}" -ModelContextProtocolPort={1} "-ExecCmds={2}" "-ini:Engine:[HTTPServer.Listeners]:DefaultBindAddress=localhost"' -f $project,$port,$commands
if ($SmokeTest) {
    $report = Join-Path $projectDir ('Saved\CodexSmoke\' + [Guid]::NewGuid().ToString('N'))
    $launch.Arguments += ' /Engine/Maps/Entry -unattended -NoSplash -RenderOffscreen -NoP4 -nosourcecontrol "-ReportExportPath={0}" "-TestExit=Automation Test Queue Empty"' -f $report
}
$launch.EnvironmentVariables['UE_CODEX_ACP_NODE'] = $node
$launch.EnvironmentVariables['UE_CODEX_ACP_ENTRY'] = $adapter
$launch.EnvironmentVariables['CODEX_CONFIG'] = (@{mcp_servers=$overrides} | ConvertTo-Json -Depth 5 -Compress)
foreach ($name in 'CODEX_PATH','OPENAI_BASE_URL','OPENAI_API_KEY','CODEX_API_KEY') { $launch.EnvironmentVariables.Remove($name) }
$process = [Diagnostics.Process]::Start($launch)
Write-Host "Started $([IO.Path]::GetFileNameWithoutExtension($project)) (PID $($process.Id), local MCP port $port)."
if ($SmokeTest) {
    $process.WaitForExit()
    $result = Get-Content -Raw -LiteralPath "$report\index.json" | ConvertFrom-Json
    if ($process.ExitCode -ne 0 -or $result.failed -or ($result.succeeded + $result.succeededWithWarnings) -ne 1) { throw "Editor smoke test failed. See $report" }
    Write-Host "Asset drop passed: $report"
}
