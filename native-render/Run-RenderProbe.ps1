#Requires -Version 7.0
[CmdletBinding()]
param(
    [string]$ProbeDirectory = (Join-Path $PSScriptRoot 'bin'),
    [ValidateRange(1, 1000)]
    [int]$Fps,
    [ValidateSet('vsync', 'immediate')]
    [string]$PresentMode
)

$ErrorActionPreference = 'Stop'
if ($PresentMode -and !$PSBoundParameters.ContainsKey('Fps')) {
    throw 'Specify -Fps to run the windowed presentation test.'
}
$directory = (Resolve-Path -LiteralPath $ProbeDirectory).Path
$probe = Join-Path $directory 'render_probe.exe'
$allPassed = $true
foreach ($backend in 'direct3d12', 'vulkan') {
    $config = [Diagnostics.ProcessStartInfo]::new()
    $config.FileName = $probe
    $config.WorkingDirectory = $directory
    $config.UseShellExecute = $false
    $config.CreateNoWindow = $true
    $config.RedirectStandardOutput = $true
    $config.RedirectStandardError = $true
    $config.ArgumentList.Add($backend)
    if ($PSBoundParameters.ContainsKey('Fps')) {
        $config.ArgumentList.Add($Fps.ToString())
    }
    if ($PresentMode) {
        $config.ArgumentList.Add($PresentMode.ToLowerInvariant())
    }
    if ($backend -eq 'vulkan') {
        $config.Environment['VK_LOADER_LAYERS_DISABLE'] = '~implicit~'
    }

    $process = [Diagnostics.Process]::Start($config)
    try {
        if (!$process.HasExited) { $process.PriorityClass = [Diagnostics.ProcessPriorityClass]::BelowNormal }
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        if (!$process.WaitForExit(30000)) { throw "$backend exceeded the time limit." }
        $stdout.GetAwaiter().GetResult().TrimEnd()
        $diagnostics = $stderr.GetAwaiter().GetResult().TrimEnd()
        if ($diagnostics) { Write-Warning $diagnostics }
        if ($process.ExitCode -ne 0) {
            Write-Warning ('{0} exited with code {1} (0x{1:X8}).' -f $backend, $process.ExitCode)
            $allPassed = $false
        }
    } finally {
        if (!$process.HasExited) {
            $process.Kill($true)
            $process.WaitForExit()
        }
        $process.Dispose()
    }
}
if (!$allPassed) { throw 'A renderer probe case failed.' }
