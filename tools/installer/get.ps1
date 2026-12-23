# The README's terminal install for Windows: gets the latest release's installer and runs it,
# every pedal, no questions but Windows' own for permission. Run it again to update.
#
#   irm https://raw.githubusercontent.com/60cycle/pedallab/main/tools/installer/get.ps1 | iex
#
# A file from Invoke-WebRequest is not marked as downloaded, so SmartScreen doesn't stop it.
& {
    $ErrorActionPreference = 'Stop'
    $ProgressPreference = 'SilentlyContinue'    # the progress bar slows Windows PowerShell's download

    $release = Invoke-RestMethod 'https://api.github.com/repos/60cycle/pedallab/releases/latest'
    $asset = $release.assets | Where-Object name -like '*-Windows-Setup.exe' | Select-Object -First 1
    if (-not $asset) { throw 'PedalLab: the latest release has no Windows installer' }

    $setup = Join-Path ([IO.Path]::GetTempPath()) $asset.name
    try {
        Write-Host "Downloading PedalLab $($release.tag_name)"
        Invoke-WebRequest $asset.browser_download_url -OutFile $setup -UseBasicParsing
        $run = Start-Process $setup -ArgumentList '/SILENT' -Wait -PassThru
        if ($run.ExitCode -ne 0) { throw "PedalLab: the installer stopped (code $($run.ExitCode))" }
        Write-Host 'PedalLab is installed. Rescan the plugins in your DAW.'
    } finally {
        Remove-Item $setup -ErrorAction SilentlyContinue
    }
}
