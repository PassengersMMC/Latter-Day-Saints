# Sends an Esc key press to the game window each time the log gets a new "ESCNOW" line (see menu_check.py). Gives up after five minutes.
param([string]$Log)
Add-Type -AssemblyName System.Windows.Forms
$shell = New-Object -ComObject WScript.Shell
$sent = 0
for ($i = 0; $i -lt 600; $i++) {
    Start-Sleep -Milliseconds 500
    $n = 0
    try {
        $fs = [System.IO.File]::Open($Log, 'Open', 'Read', 'ReadWrite')
        $sr = New-Object System.IO.StreamReader($fs)
        $text = $sr.ReadToEnd(); $sr.Close(); $fs.Close()
        $n = ([regex]::Matches($text, '\[menucheck\] ESCNOW')).Count
    } catch { continue }
    while ($sent -lt $n) {
        $null = $shell.AppActivate('LatterDaySaints')
        Start-Sleep -Milliseconds 400
        [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
        $sent++
    }
}
