# Install the optional project plugins from a locally downloaded NVIDIA UE 5.6 ZIP.
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$ArchivePath
)

$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path -LiteralPath (Split-Path -Parent $PSScriptRoot)).ProviderPath
$pluginsRoot = Join-Path $projectRoot 'Plugins'
$installRoot = Join-Path $projectRoot 'Saved/DLSSInstall'
$pluginNames = @('DLSS', 'StreamlineNGXCommon')
$requiredFiles = @{
    DLSS = @(
        'DLSS.uplugin',
        'Binaries/Win64/UnrealEditor.modules',
        'Binaries/Win64/UnrealEditor-DLSS.dll',
        'Binaries/Win64/UnrealEditor-DLSSBlueprint.dll',
        'Binaries/ThirdParty/Win64/nvngx_dlss.dll',
        'Binaries/ThirdParty/Win64/nvngx_dlssd.dll',
        'Source/DLSS/DLSS.Build.cs',
        'Source/ThirdParty/NGX/Lib/x64/nvsdk_ngx_d.lib',
        'Source/ThirdParty/NGX/Lib/x64/nvsdk_ngx_s.lib'
    )
    StreamlineNGXCommon = @(
        'StreamlineNGXCommon.uplugin',
        'Binaries/Win64/UnrealEditor.modules',
        'Binaries/Win64/UnrealEditor-StreamlineNGXCommon.dll',
        'Source/StreamlineNGXCommon/StreamlineNGXCommon.Build.cs'
    )
}

function Read-ZipText($entry) {
    $reader = [IO.StreamReader]::new($entry.Open())
    try {
        return $reader.ReadToEnd()
    } finally {
        $reader.Dispose()
    }
}

function Assert-LocalDirectory([string]$path) {
    if (Test-Path -LiteralPath $path) {
        $item = Get-Item -LiteralPath $path -Force
        if (!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Expected an ordinary project directory at $path."
        }
    }
}

function Move-PluginDirectory([string]$source, [string]$destination) {
    $source = (Resolve-Path -LiteralPath $source).ProviderPath
    $destination = [IO.Path]::GetFullPath($destination)
    $projectPrefix = $projectRoot.TrimEnd([IO.Path]::DirectorySeparatorChar) + [IO.Path]::DirectorySeparatorChar
    if (!$source.StartsWith($projectPrefix, [StringComparison]::OrdinalIgnoreCase) -or
        !$destination.StartsWith($projectPrefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Plugin directories can only be moved within this project.'
    }
    Assert-LocalDirectory $source
    Assert-LocalDirectory ([IO.Path]::GetDirectoryName($destination))
    [IO.Directory]::Move($source, $destination)
}

function Test-CompleteInstall([string]$path, $entries) {
    foreach ($relativePath in $entries.Keys) {
        if ($relativePath.EndsWith('.pdb', [StringComparison]::OrdinalIgnoreCase)) {
            continue
        }
        $file = [IO.FileInfo]::new((Join-Path $path $relativePath))
        # An Unreal rebuild can change the editor binaries without changing the plugin version.
        if (!$file.Exists -or ($file.Length -eq 0 -and $entries[$relativePath].Length -gt 0)) {
            return $false
        }
    }
    return $true
}

$projectPath = Join-Path $projectRoot 'MSA.uproject'
if (!(Test-Path -LiteralPath $projectPath -PathType Leaf)) {
    throw 'Install-DLSS.ps1 must be run from the Tools folder of the MSA project.'
}
$project = Get-Content -LiteralPath $projectPath -Raw | ConvertFrom-Json
if ($project.EngineAssociation -ne '5.6') {
    throw 'This installer expects the Unreal Engine 5.6 version of MSA.'
}

Add-Type -AssemblyName System.IO.Compression.FileSystem
$source = (Resolve-Path -LiteralPath $ArchivePath).ProviderPath
$archive = [IO.Compression.ZipFile]::OpenRead($source)
try {
    $files = @{ DLSS = @{}; StreamlineNGXCommon = @{} }
    foreach ($entry in $archive.Entries) {
        if ($entry.FullName.EndsWith('/') -or
            $entry.FullName -notmatch '^Plugins/(DLSS|StreamlineNGXCommon)/(.+)$') {
            continue
        }
        $plugin = $Matches[1]
        $relative = $Matches[2]
        foreach ($part in $relative.Split('/')) {
            if (!$part -or $part.EndsWith('.') -or $part.EndsWith(' ') -or
                $part.IndexOfAny([IO.Path]::GetInvalidFileNameChars()) -ge 0 -or
                $part -match '^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\.|$)') {
                throw "Unsafe ZIP entry: $($entry.FullName)"
            }
        }
        if ($files[$plugin].ContainsKey($relative)) {
            throw "Duplicate ZIP entry: $($entry.FullName)"
        }
        $files[$plugin][$relative] = $entry
    }

    $package = @{}
    foreach ($plugin in $pluginNames) {
        foreach ($relative in $requiredFiles[$plugin]) {
            if (!$files[$plugin].ContainsKey($relative) -or $files[$plugin][$relative].Length -le 0) {
                throw "The Unreal Engine 5.6 NVIDIA ZIP is missing Plugins/$plugin/$relative."
            }
        }
        $descriptor = Read-ZipText $files[$plugin]["$plugin.uplugin"] | ConvertFrom-Json
        if ($descriptor.CreatedBy -ne 'NVIDIA' -or $descriptor.EngineVersion -notmatch '^5\.6(?:\.\d+)?$' -or
            !$descriptor.VersionName -or [int]$descriptor.Version -le 0) {
            throw "Plugins/$plugin/$plugin.uplugin is not an NVIDIA plugin descriptor for Unreal Engine 5.6."
        }
        $package[$plugin] = $descriptor
    }
    if (!($package.DLSS.Plugins | Where-Object { $_.Name -eq 'StreamlineNGXCommon' -and $_.Enabled })) {
        throw 'The DLSS descriptor does not reference the included StreamlineNGXCommon plugin.'
    }

    Assert-LocalDirectory $pluginsRoot
    $toInstall = @()
    foreach ($plugin in $pluginNames) {
        $destination = Join-Path $pluginsRoot $plugin
        Assert-LocalDirectory $destination
        $existingPath = Join-Path $destination "$plugin.uplugin"
        $existing = $null
        if (Test-Path -LiteralPath $existingPath -PathType Leaf) {
            try {
                $existing = Get-Content -LiteralPath $existingPath -Raw | ConvertFrom-Json
            } catch {
                Write-Verbose "The existing descriptor at $existingPath could not be read."
            }
        }
        $expected = $package[$plugin]
        if ($existing.CreatedBy -eq 'NVIDIA' -and $existing.EngineVersion -eq $expected.EngineVersion) {
            if ([int]$existing.Version -gt [int]$expected.Version) {
                throw "A newer $plugin plugin ($($existing.VersionName)) is already installed. Use a matching or newer NVIDIA ZIP."
            }
            if ($existing.Version -eq $expected.Version -and $existing.VersionName -eq $expected.VersionName -and
                (Test-CompleteInstall $destination $files[$plugin])) {
                Write-Output "$plugin $($expected.VersionName) is already installed."
                continue
            }
        }
        $toInstall += $plugin
    }
    if ($toInstall.Count -eq 0) {
        return
    }

    Assert-LocalDirectory (Join-Path $projectRoot 'Saved')
    Assert-LocalDirectory $installRoot
    $stamp = "$(Get-Date -Format yyyyMMdd-HHmmss)-$([guid]::NewGuid().ToString('N').Substring(0, 8))"
    $transaction = Join-Path $installRoot $stamp
    $staged = Join-Path $transaction 'Staged'
    $backup = Join-Path $transaction 'Backup'
    foreach ($plugin in $toInstall) {
        $pluginStaging = Join-Path $staged $plugin
        $prefix = [IO.Path]::GetFullPath($pluginStaging) + [IO.Path]::DirectorySeparatorChar
        foreach ($relative in $files[$plugin].Keys) {
            $outputPath = [IO.Path]::GetFullPath((Join-Path $pluginStaging $relative))
            if (!$outputPath.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) {
                throw "ZIP entry escapes the plugin directory: $relative"
            }
            $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($outputPath))
            [IO.Compression.ZipFileExtensions]::ExtractToFile($files[$plugin][$relative], $outputPath)
            if ([IO.FileInfo]::new($outputPath).Length -ne $files[$plugin][$relative].Length) {
                throw "Extracted ZIP file length does not match: $relative"
            }
        }
    }
} finally {
    $archive.Dispose()
}

$null = [IO.Directory]::CreateDirectory($pluginsRoot)
$backedUp = @()
$installed = @()
try {
    foreach ($plugin in $toInstall) {
        $destination = Join-Path $pluginsRoot $plugin
        Assert-LocalDirectory $destination
        if ([IO.Directory]::Exists($destination)) {
            $null = [IO.Directory]::CreateDirectory($backup)
            Move-PluginDirectory $destination (Join-Path $backup $plugin)
            $backedUp += $plugin
        }
        Move-PluginDirectory (Join-Path $staged $plugin) $destination
        $installed += $plugin
    }
} catch {
    $installError = $_.Exception.Message
    $restoreErrors = @()
    foreach ($plugin in $installed) {
        try {
            Move-PluginDirectory (Join-Path $pluginsRoot $plugin) (Join-Path $staged $plugin)
        } catch {
            $restoreErrors += $_.Exception.Message
        }
    }
    foreach ($plugin in $backedUp) {
        try {
            Move-PluginDirectory (Join-Path $backup $plugin) (Join-Path $pluginsRoot $plugin)
        } catch {
            $restoreErrors += $_.Exception.Message
        }
    }
    if ($restoreErrors.Count) {
        throw "DLSS installation failed: $installError Recovery data is in $transaction. $($restoreErrors -join ' ')"
    }
    throw "DLSS installation failed: $installError Previous plugin directories were restored."
}

[IO.Directory]::Delete($staged)
if ($backedUp.Count) {
    Write-Output "Previous plugin directories were backed up to $backup."
} else {
    [IO.Directory]::Delete($transaction)
}
Write-Output "NVIDIA DLSS $($package.DLSS.VersionName) and StreamlineNGXCommon $($package.StreamlineNGXCommon.VersionName) are installed. Restart Unreal Editor to use them."
