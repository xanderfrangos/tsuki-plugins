# Shows a small gray square above everything, until stopped or for 30 seconds.
Add-Type -AssemblyName System.Windows.Forms
$form = [Windows.Forms.Form]@{ FormBorderStyle = 'None'; TopMost = $true; ShowInTaskbar = $false
    StartPosition = 'Manual'; Location = '40,40'; Size = '40,40'; BackColor = 'Gray' }
$timer = [Windows.Forms.Timer]@{ Interval = 500 }
$script:ticks = 0
$timer.add_Tick({ $form.TopMost = $false; $form.TopMost = $true; if (++$script:ticks -gt 60) { $form.Close() } })
$timer.Start()
[Windows.Forms.Application]::Run($form)
