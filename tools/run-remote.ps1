param(
    [string]$HostName = 'root@127.0.0.1',
    [int]$Port = 22222,
    [string]$ScriptFile = '',
    [string]$Inline = '',
    [string]$Shell = 'sh',
    [int]$TimeoutSec = 120
)

# Runs a local script (or -Inline text) on a remote host over SSH.
# Authentication uses your ssh-agent/key, or an askpass helper pointed to by
# $env:SSH_ASKPASS. This script never stores or generates credentials.
if (-not $ScriptFile -and -not $Inline) {
    Write-Error 'Provide -ScriptFile or -Inline.'
    exit 2
}
$env:SSH_ASKPASS_REQUIRE = 'force'
if (-not $env:DISPLAY) { $env:DISPLAY = '1' }
if ($ScriptFile) { $script = Get-Content -Raw -Path $ScriptFile } else { $script = $Inline }
$b64 = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($script))
$sshArgs = @(
    '-o','StrictHostKeyChecking=accept-new',
    '-o','UserKnownHostsFile=NUL',
    '-o','ConnectTimeout=10',
    '-o','ServerAliveInterval=5',
    '-o','ServerAliveCountMax=6',
    '-p', "$Port", $HostName
)
$remote = "echo $b64 | base64 -d > /tmp/.run_$$; $Shell /tmp/.run_$$; rc=\$?; rm -f /tmp/.run_$$; exit \$rc"
$out = & ssh @sshArgs $remote 2>&1 | Out-String
$out
exit $LASTEXITCODE