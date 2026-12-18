$ErrorActionPreference = 'Stop'
$server = Join-Path $PSScriptRoot 'server.py'
$python = (Get-Command python.exe).Source
$existing = codex.cmd mcp list --json | ConvertFrom-Json
if ($LASTEXITCODE -ne 0) { throw 'Cannot read Codex MCP configuration.' }
if ($existing.name -contains 'ashenrelay') {
    codex.cmd mcp get ashenrelay
    return
}
codex.cmd mcp add ashenrelay -- $python -I $server
if ($LASTEXITCODE -ne 0) { throw 'MCP registration failed.' }
codex.cmd mcp get ashenrelay
