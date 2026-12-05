param(
    [string]$TargetHost = "pi@bot-clock.lan",
    [string]$RemoteDirectory = "/home/pi/projects/botclock",
    [string]$IdentityFile = (Join-Path $HOME ".ssh/botclock_codex")
)
$ErrorActionPreference = "Stop"
# These values are inserted into a remote shell command and SSH arguments.
if ($RemoteDirectory -notmatch '^/[a-zA-Z0-9_./-]*$') {
    throw "Remote directory must be an absolute path containing only letters, numbers, underscores, dots, slashes, and hyphens."
}
if ($TargetHost -notmatch '^[a-zA-Z0-9_.@-]+$') { throw "Invalid SSH destination." }
if (!(Test-Path -LiteralPath $IdentityFile -PathType Leaf)) { throw "SSH key not found: $IdentityFile" }
$IdentityFile = (Resolve-Path -LiteralPath $IdentityFile).Path
# Archive the selected project files before connecting, and remove the
# temporary archive even when the transfer or build fails.
$archive = Join-Path ([IO.Path]::GetTempPath()) ("botclock-update-" + [guid]::NewGuid().ToString() + ".tar")
try {
    $files = @("CMakeLists.txt", "README.md", "MODE_TESTING.md", "update-clock.sh", "update-clock.ps1", "native", "tests", "systemd")
    & tar -C $PSScriptRoot -cf $archive @files
    if ($LASTEXITCODE -ne 0) { throw "Could not create the project archive." }
    # Transfer and build first; the archive occupies SSH standard input.
    $command = "mkdir -p '$RemoteDirectory' && tar -xf - -C '$RemoteDirectory' && cd '$RemoteDirectory' && cmake -S . -B build-botclock -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build-botclock --clean-first -j2 && ctest --test-dir build-botclock --output-on-failure"
    $start = New-Object System.Diagnostics.ProcessStartInfo
    $start.FileName = 'ssh'
    $start.Arguments = '-i "' + $IdentityFile + '" -o IdentitiesOnly=yes -o PasswordAuthentication=no -o KbdInteractiveAuthentication=no ' + $TargetHost + ' "' + $command + '"'
    $start.UseShellExecute = $false
    $start.RedirectStandardInput = $true
    # Write archive bytes directly to SSH stdin; a PowerShell text pipeline can
    # alter binary data, especially in Windows PowerShell.
    $process = [System.Diagnostics.Process]::Start($start)
    $stream = [IO.File]::OpenRead($archive)
    try { $stream.CopyTo($process.StandardInput.BaseStream) }
    finally { $stream.Dispose(); $process.StandardInput.Close() }
    $process.WaitForExit()
    if ($process.ExitCode -ne 0) { throw "Remote transfer, build, or tests failed; the service was not restarted." }
    # Use a separate interactive SSH session so sudo can prompt if necessary.
    & ssh -t -i $IdentityFile -o IdentitiesOnly=yes -o PasswordAuthentication=no -o KbdInteractiveAuthentication=no $TargetHost "sudo systemctl restart botclock.service && systemctl is-active --quiet botclock.service"
    if ($LASTEXITCODE -ne 0) { throw "Service restart or active check failed." }
    Write-Host "BotClock updated and service is active."
}
finally { Remove-Item -LiteralPath $archive -Force -ErrorAction SilentlyContinue }
