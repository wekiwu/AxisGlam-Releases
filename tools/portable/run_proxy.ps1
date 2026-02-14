param(
  [Parameter(ValueFromRemainingArguments=$true)]
  $Args
)
$here = Split-Path -Parent $MyInvocation.MyCommand.Definition
$venv = Join-Path $here ".venv"
$python = Join-Path $venv "Scripts\python.exe"
if (-not (Test-Path $python)) {
  python -m venv $venv
  & (Join-Path $venv "Scripts\python.exe") -m pip install --upgrade pip
}
& $python (Join-Path $here "serial_tcp_proxy.py") @Args
