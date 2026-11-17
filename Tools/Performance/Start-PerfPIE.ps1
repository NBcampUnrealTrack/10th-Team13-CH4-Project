[CmdletBinding()]
param(
    [string]$EngineRoot,
    [switch]$Build,
    [switch]$AutoSelectRoles,
    [switch]$MatchBenchmarkRender,
    [ValidateRange(320, 8192)][int]$RenderWidth,
    [ValidateRange(200, 8192)][int]$RenderHeight
)

$ErrorActionPreference = 'Stop'
if ($PSBoundParameters.ContainsKey('RenderWidth') -xor $PSBoundParameters.ContainsKey('RenderHeight')) {
    throw 'Pass -RenderWidth and -RenderHeight together.'
}
if ($MatchBenchmarkRender -and !$RenderWidth) {
    $RenderWidth = 2554
    $RenderHeight = 1352
}
$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$project = Join-Path $projectRoot 'MSA.uproject'
$startup = Join-Path $PSScriptRoot 'start_optimized_pie.py'
$lamps = Join-Path $PSScriptRoot 'room_lamps.txt'
foreach ($file in @(
    $project, $startup, $lamps,
    (Join-Path $projectRoot 'Plugins/PIETravelBench/PIETravelBench.uplugin'),
    (Join-Path $projectRoot 'Plugins/MSARoomBench/MSARoomBench.uplugin'),
    (Join-Path $projectRoot 'Content/TestLevelFinal/L_Lobby.umap'),
    (Join-Path $projectRoot 'Content/MainLevel/Maps/MainLevel.umap'),
    (Join-Path $projectRoot 'Content/MainLevel/Maps/MainLevel_Decor_Reality.umap'),
    (Join-Path $projectRoot 'Content/MainLevel/Maps/MainLevel_Decor_Mirror.umap')
)) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) {
        throw "The performance review checkout is missing $file. Run the launcher from its Tools/Performance folder."
    }
}

if ($EngineRoot) {
    $engine = (Resolve-Path -LiteralPath $EngineRoot).Path
} else {
    $association = (Get-Content -LiteralPath $project -Raw | ConvertFrom-Json).EngineAssociation
    $customBuilds = Get-ItemProperty -LiteralPath 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
    $registeredBuild = Get-ItemProperty -LiteralPath "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$association" -ErrorAction SilentlyContinue
    $defaultInstall = Join-Path $env:ProgramFiles "Epic Games/UE_$association"
    $candidates = @($customBuilds.$association, $registeredBuild.InstalledDirectory, $defaultInstall)
    $engine = $candidates | Where-Object {
        $_ -and (Test-Path -LiteralPath (Join-Path $_ 'Engine/Binaries/Win64/UnrealEditor.exe') -PathType Leaf)
    } | Select-Object -First 1
    if (!$engine) {
        throw "Unreal Engine $association was not found. Pass -EngineRoot with its install directory."
    }
}

$editor = Join-Path $engine 'Engine/Binaries/Win64/UnrealEditor.exe'
if (!(Test-Path -LiteralPath $editor -PathType Leaf)) {
    throw "UnrealEditor.exe was not found under $engine. Pass the UE install directory to -EngineRoot."
}
if ($Build) {
    $buildScript = Join-Path $engine 'Engine/Build/BatchFiles/Build.bat'
    & $buildScript MSAEditor Win64 Development "-Project=$project" -WaitMutex -NoUBTMakefiles `
        -NoHotReloadFromIDE -NoUBA -NoUBALocal -NoXGE
    if ($LASTEXITCODE -ne 0) {
        throw "The editor target build failed with exit code $LASTEXITCODE."
    }
}

$runName = "review-$([DateTime]::Now.ToString('yyyyMMdd-HHmmssfff'))-$PID"
$userDir = Join-Path $projectRoot "Saved/PerformanceReview/$runName"
$null = [IO.Directory]::CreateDirectory($userDir)
$log = Join-Path $userDir 'unreal.log'
$playSettings = '/Script/UnrealEd.LevelEditorPlaySettings'
$overrides = ([ordered]@{
    PlayNetMode = 'PIE_ListenServer'
    PlayNumberOfClients = 2
    RunUnderOneProcess = 'True'
    bLaunchSeparateServer = 'False'
    NewWindowWidth = 1280
    NewWindowHeight = 720
    ClientWindowWidth = 1280
    ClientWindowHeight = 720
    CenterNewWindow = 'False'
    GameGetsMouseControl = 'False'
    ServerPort = 17939
}).GetEnumerator() | ForEach-Object { '[{0}]:{1}={2}' -f $playSettings, $_.Key, $_.Value }

$arguments = @(
    ('"{0}"' -f $project), '-nosplash', '-nosteam', '-d3d12', '-NoRestoreOpenAssetTabs', '-DisableLiveCoding',
    '-EnablePlugins=PythonScriptPlugin,PIETravelBench', '-MULTIHOME=127.0.0.1',
    ('-ini:EditorPerProjectUserSettings:{0}' -f ($overrides -join ',')),
    '-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Entry.Entry',
    ('-MSARoomBenchLampList="{0}"' -f $lamps), ('-ExecutePythonScript="{0}"' -f $startup),
    ('-UserDir="{0}"' -f $userDir), ('-abslog="{0}"' -f $log)
)
if ($AutoSelectRoles) { $arguments += '-MSAReviewAutoRoles' }
if ($MatchBenchmarkRender) { $arguments += '-MSAReviewMatchBenchmarkRender' }
if ($RenderWidth) { $arguments += "-MSAReviewRenderWidth=$RenderWidth", "-MSAReviewRenderHeight=$RenderHeight" }

$process = Start-Process -FilePath $editor -WorkingDirectory $projectRoot -ArgumentList $arguments -WindowStyle Normal -PassThru
Write-Host "Unreal PID $($process.Id). Session log is $log"
