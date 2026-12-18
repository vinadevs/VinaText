# PowerShell sample
param([string]$Name = "World")
function Get-Greeting {
    param($Who)
    return "Hello, $Who"
}
Get-ChildItem -Path . | Where-Object { $_.Length -gt 1KB } | ForEach-Object { $_.Name }
