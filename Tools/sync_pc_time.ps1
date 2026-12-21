# Sync the STM32 RTC with this computer's local clock over USART1 (CH340 USB serial).
# Firmware command format: TIME=yyyy-MM-dd HH:mm:ss\n
# Usage:
#   powershell -ExecutionPolicy Bypass -File .\Tools\sync_pc_time.ps1
#   powershell -ExecutionPolicy Bypass -File .\Tools\sync_pc_time.ps1 -Port COM3
#   powershell -ExecutionPolicy Bypass -File .\Tools\sync_pc_time.ps1 -Once
#   powershell -ExecutionPolicy Bypass -File .\Tools\sync_pc_time.ps1 -ResetSteps

param(
    [string]$Port = "",
    [int]$IntervalSeconds = 20,
    [switch]$Once,
    [switch]$ResetSteps
)

$ErrorActionPreference = "Stop"
$baud = 115200

function Find-BoardPort {
    $names = @([System.IO.Ports.SerialPort]::GetPortNames())
    if ($names.Count -eq 0) { return $null }

    $devices = @()
    try {
        $devices = @(Get-CimInstance Win32_PnPEntity -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '\(COM\d+\)' })
    } catch { }

    foreach ($name in $names) {
        $dev = $devices | Where-Object { $_.Name -like "*($name)*" } | Select-Object -First 1
        $text = ""
        if ($dev) { $text = "$($dev.Name) $($dev.DeviceID)" }
        if ($text -match '1A86|CH340|CH341|CP210|FT232|USB-SERIAL|USB Serial|STMicroelectronics|STM32') {
            return [string]$name
        }
    }

    # If there is only one serial port, it is almost certainly the board's CH340.
    if ($names.Count -eq 1) { return [string]$names[0] }
    return $null
}

function Open-BoardPort([string]$name) {
    $sp = New-Object System.IO.Ports.SerialPort
    $sp.PortName = $name
    $sp.BaudRate = $baud
    $sp.Parity = [System.IO.Ports.Parity]::None
    $sp.DataBits = 8
    $sp.StopBits = [System.IO.Ports.StopBits]::One
    $sp.Handshake = [System.IO.Ports.Handshake]::None
    $sp.DtrEnable = $false
    $sp.RtsEnable = $false
    $sp.Encoding = [System.Text.Encoding]::ASCII
    $sp.ReadTimeout = 300
    $sp.WriteTimeout = 2000
    $sp.Open()
    return $sp
}

function Send-TimeFrame($sp) {
    $now = Get-Date
    $stamp = $now.ToString("yyyy-MM-dd HH:mm:ss", [System.Globalization.CultureInfo]::InvariantCulture)
    $frame = "TIME=$stamp`n"
    $bytes = [System.Text.Encoding]::ASCII.GetBytes($frame)

    # Discard old DHT11 reports / earlier ACKs before sending.
    try { [void]$sp.ReadExisting() } catch { }

    $sp.Write($bytes, 0, $bytes.Length)

    # Wait up to 700 ms for "TIME OK" from the firmware.
    $reply = ""
    $deadline = (Get-Date).AddMilliseconds(700)
    while ((Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 25
        try { $reply += $sp.ReadExisting() } catch { }
        if ($reply -match 'TIME OK') {
            Write-Host ("[{0:HH:mm:ss}] RTC synced to PC local time: {1}" -f $now, $stamp)
            return $true
        }
    }

    Write-Host ("[{0:HH:mm:ss}] No ACK for {1}; will retry." -f $now, $stamp)
    return $false
}

$sp = $null
try {
    Write-Host "STM32 PC time sync: USART1 115200 8N1. Press Ctrl+C to stop."
    while ($true) {
        try {
            if (($null -eq $sp) -or (-not $sp.IsOpen)) {
                $target = $Port
                if ([string]::IsNullOrWhiteSpace($target)) { $target = Find-BoardPort }

                if ([string]::IsNullOrWhiteSpace($target)) {
                    if ($Once) { throw "No STM32 serial port found." }
                    $available = @([System.IO.Ports.SerialPort]::GetPortNames())
                    if ($available.Count -gt 0) {
                        Write-Host ("Waiting for board. Available ports: " + ($available -join ", ") + ". Use -Port COMx if needed.")
                    } else {
                        Write-Host "Waiting for STM32 USB serial port (CH340) ..."
                    }
                    Start-Sleep -Seconds 2
                    continue
                }

                $sp = Open-BoardPort $target
                Write-Host ("Opened {0} at {1} baud." -f $target, $baud)
                Start-Sleep -Milliseconds 300

                if ($ResetSteps) {
                    try { [void]$sp.ReadExisting() } catch { }
                    $resetBytes = [System.Text.Encoding]::ASCII.GetBytes("STEPS=0`n")
                    $sp.Write($resetBytes, 0, $resetBytes.Length)
                    $resetReply = ""
                    $resetDeadline = (Get-Date).AddMilliseconds(700)
                    while ((Get-Date) -lt $resetDeadline) {
                        Start-Sleep -Milliseconds 25
                        try { $resetReply += $sp.ReadExisting() } catch { }
                        if ($resetReply -match 'STEPS OK') { break }
                    }
                    if ($resetReply -match 'STEPS OK') {
                        Write-Host "Step counter cleared (STEPS=0)."
                    } else {
                        Write-Host "No STEPS OK reply; step counter was not confirmed cleared."
                    }
                    $ResetSteps = $false
                }
            }

            # Try up to 3 frames to survive the ~25 ms DHT11 interrupt-off window.
            $ok = $false
            for ($attempt = 1; ($attempt -le 3) -and (-not $ok); $attempt++) {
                $ok = Send-TimeFrame $sp
                if (-not $ok) { Start-Sleep -Milliseconds 180 }
            }

            if ($Once) {
                if (-not $ok) { throw "The board did not acknowledge the time frame." }
                break
            }

            Start-Sleep -Seconds ([Math]::Max(1, $IntervalSeconds))
        } catch {
            Write-Warning ("Serial error: " + $_.Exception.Message)
            if ($null -ne $sp) {
                try { $sp.Close() } catch { }
            }
            $sp = $null
            if ($Once) { throw }
            Start-Sleep -Seconds 2
        }
    }
} finally {
    if ($null -ne $sp) {
        try { $sp.Close() } catch { }
    }
}
