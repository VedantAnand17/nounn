# Turns a CI machine into one without a Vulkan driver. Never run it on a computer that somebody uses.
if ($env:GITHUB_ACTIONS -ne 'true') { throw 'Only for a disposable CI machine' }
$loader = "$env:SystemRoot\System32\vulkan-1.dll"
if (Test-Path $loader) {
  takeown /A /F $loader
  icacls $loader /grant '*S-1-5-32-544:F'
  Rename-Item $loader vulkan-1.hidden
}
if (Test-Path $loader) { throw 'The Vulkan loader is still there' }
