// SPDX-License-Identifier: GPL-3.0-or-later
// Firmware_Teensy_AiO-New-Dawn is copyright 2025 by the AOG Group
// Firmware_Teensy_AiO-New-Dawn is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.
// Firmware_Teensy_AiO-New-Dawn is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
// You should have received a copy of the GNU General Public License along with Firmware_Teensy_AiO-New-Dawn. If not, see <https://www.gnu.org/licenses/>.
// Like most Arduino code, portions of this are based on other open source Arduino code with a compatiable license.

// AOW HAT: copied from Firmware_Teensy_AiO_26 v26.5.5 web_pages/TouchFriendlyHomePage.h.
// HAT changes: title; no Work Switch tile (the HAT work switch is digital only). Restart restarts the daemon.
// ISOBUS and Serial Communications tiles (the HAT's own pages). Beside the version, the control
// loop from /api/status loop, every 5 s: "RT: OK" in green; "late" in amber for a minute after a
// tick was missed or ran over 1 ms late; "off" in amber without FIFO, a PREEMPT_RT kernel or locked memory. The detail
// is in the tooltip. After it, the CPU from /api/status cpu: its temperature in green, amber from
// 75 °C, with "low V" and "slowed" in amber for a minute after the Pi's firmware reported
// under-voltage or throttling; counts, times and the firmware's record since boot in the tooltip.
// alert() and confirm() are the in-page uiAlert/uiConfirm (/dialog.js), which work in an AgOpenWeb
// web card. The telemetry WebSocket takes its frames as ArrayBuffers, not Blobs: Chrome holds a
// Blob's memory outside the JavaScript heap, so at 100 Hz an open page grew to GBs in days.

// TouchFriendlyHomePage.h
// Home page optimized for touchscreen tablets

#ifndef TOUCH_FRIENDLY_HOME_PAGE_H
#define TOUCH_FRIENDLY_HOME_PAGE_H

// #include <Arduino.h>  (AOW HAT: not needed; PROGMEM is defined by web/api.cpp)

const char TOUCH_FRIENDLY_HOME_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
    <meta name="apple-mobile-web-app-capable" content="yes">
    <title>AOW HAT</title>
    <link rel="stylesheet" href="/touch.css">
    <script src="/dialog.js"></script>
</head>
<body>
    <div class="container">
        <h1>AgOpenWeb HAT</h1>
        
        <h2>Configuration</h2>
        <nav class="nav-menu">
            <li><a href="/device">
                <svg width="24" height="24" viewBox="0 0 24 24" fill="white" style="margin-right: 10px;">
                    <path d="M12 15.5A3.5 3.5 0 0 1 8.5 12A3.5 3.5 0 0 1 12 8.5a3.5 3.5 0 0 1 3.5 3.5a3.5 3.5 0 0 1-3.5 3.5m7.43-2.53c.04-.32.07-.64.07-.97c0-.33-.03-.66-.07-1l2.11-1.63c.19-.15.24-.42.12-.64l-2-3.46c-.12-.22-.39-.31-.61-.22l-2.49 1c-.52-.39-1.06-.73-1.69-.98l-.37-2.65A.506.506 0 0 0 14 2h-4c-.25 0-.46.18-.5.42l-.37 2.65c-.63.25-1.17.59-1.69.98l-2.49-1c-.22-.09-.49 0-.61.22l-2 3.46c-.13.22-.07.49.12.64L4.57 11c-.04.34-.07.67-.07 1c0 .33.03.65.07.97l-2.11 1.66c-.19.15-.25.42-.12.64l2 3.46c.12.22.39.3.61.22l2.49-1.01c.52.4 1.06.74 1.69.99l.37 2.65c.04.24.25.42.5.42h4c.25 0 .46-.18.5-.42l.37-2.65c.63-.26 1.17-.59 1.69-.99l2.49 1.01c.22.08.49 0 .61-.22l2-3.46c.12-.22.07-.49-.12-.64l-2.11-1.66Z"/>
                </svg>
                Device Settings
            </a></li>
            <li><a href="/serial">
                <svg width="24" height="24" viewBox="0 0 24 24" fill="white" style="margin-right: 10px;">
                    <path d="M7,3H17V5H19V8H16V14H8V8H5V5H7V3M17,9H19V14H17V9M11,15H13V22H11V15M5,9H7V14H5V9Z"/>
                </svg>
                Serial Communications
            </a></li>
            <li><a href="/network">
                <svg width="24" height="24" viewBox="0 0 24 24" fill="white" style="margin-right: 10px;">
                    <path d="M4.93 4.93C3.12 6.74 2 9.24 2 12c0 2.76 1.12 5.26 2.93 7.07l1.41-1.41A7.94 7.94 0 0 1 4 12c0-2.21.9-4.21 2.34-5.66l-1.41-1.41M19.07 4.93l-1.41 1.41A7.94 7.94 0 0 1 20 12c0 2.21-.9 4.21-2.34 5.66l1.41 1.41C20.88 17.26 22 14.76 22 12c0-2.76-1.12-5.26-2.93-7.07M7.76 7.76A4.5 4.5 0 0 0 6.5 12c0 1.25.51 2.38 1.26 3.24l1.41-1.41A2.47 2.47 0 0 1 8.5 12c0-.69.28-1.31.73-1.76L7.76 7.76M16.24 7.76l-1.41 1.41c.44.45.73 1.07.73 1.76c0 .69-.28 1.31-.73 1.76l1.41 1.41A4.5 4.5 0 0 0 17.5 12c0-1.25-.51-2.38-1.26-3.24M12 10a2 2 0 0 0-2 2a2 2 0 0 0 2 2a2 2 0 0 0 2-2a2 2 0 0 0-2-2Z"/>
                </svg>
                Network Settings
            </a></li>
            <li><a href="/can">
                <svg width="24" height="24" viewBox="0 0 24 24" fill="white" style="margin-right: 10px;">
                    <path d="M17,12V6C17,5.45 16.55,5 16,5H13V7H16V11H12V13H16V17H13V19H16A1,1 0 0,0 17,18V12M3,5H11A1,1 0 0,1 12,6V18A1,1 0 0,1 11,19H3A1,1 0 0,1 2,18V6A1,1 0 0,1 3,5M4,7V11H10V7H4M4,13V17H10V13H4Z"/>
                </svg>
                CAN Steering
            </a></li>
            <li><a href="/isobus">
                <svg width="24" height="24" viewBox="0 0 24 24" fill="white" style="margin-right: 10px;">
                    <path d="M3 5h4v14H3V5m7 0h4v14h-4V5m7 0h4v14h-4V5Z"/>
                </svg>
                ISOBUS
            </a></li>
            <li><a href="/eventlogger">
                <svg width="24" height="24" viewBox="0 0 24 24" fill="white" style="margin-right: 10px;">
                    <path d="M19 3H5c-1.1 0-2 .9-2 2v14c0 1.1.9 2 2 2h14c1.1 0 2-.9 2-2V5c0-1.1-.9-2-2-2m-5 14H7v-2h7v2m3-4H7v-2h10v2m0-4H7V7h10v2Z"/>
                </svg>
                Event Logger Config
            </a></li>
            <li><a href="/logs">
                <svg width="24" height="24" viewBox="0 0 24 24" fill="white" style="margin-right: 10px;">
                    <path d="M21 16v-2l-8-5V3.5c0-.83-.67-1.5-1.5-1.5S10 2.67 10 3.5V9l-8 5v2l8-2.5V19l-2 1.5V22l3.5-1 3.5 1v-1.5L13 19v-5.5l8 2.5Z"/>
                </svg>
                Live Log Viewer
            </a></li>
            <li><a href="/um98x-config">
                <svg width="24" height="24" viewBox="0 0 24 24" fill="white" style="margin-right: 10px;">
                    <path d="M12 2C8.13 2 5 5.13 5 9c0 5.25 7 13 7 13s7-7.75 7-13c0-3.87-3.13-7-7-7zm0 9.5c-1.38 0-2.5-1.12-2.5-2.5s1.12-2.5 2.5-2.5 2.5 1.12 2.5 2.5-1.12 2.5-2.5 2.5z"/>
                </svg>
                GPS Config
            </a></li>
        </nav>
        
        <h2>System</h2>
        <div class="grid">
            <button class="touch-button" onclick="location.href='/ota'">
                System Update
            </button>
            <button class="touch-button" onclick="confirmRestart()">
                Restart System
            </button>
        </div>
        
        <div class="info">
            <p>Firmware: <span id="firmwareVersion">Loading...</span> | <span style="white-space: nowrap; color: inherit; font-weight: inherit">RT: <span id="realtime">-</span></span> | <span style="white-space: nowrap; color: inherit; font-weight: inherit">CPU: <span id="cpuTemp">-</span></span></p>
            <p>WebSocket: <span id="wsStatus">Disconnected</span> | <span id="telemetryRate">0</span> Hz</p>
        </div>
    </div>
    
    <script>
        let ws;
        let lastPacketTime = 0;
        let packetCount = 0;
        let rateUpdateTime = 0;
        
        // Touch-friendly confirmation dialog
        async function confirmRestart() {
            if (await uiConfirm('Are you sure you want to restart the system?', 'Restart')) {
                restartSystem();
            }
        }

        function restartSystem() {
            fetch('/api/restart', { method: 'POST' })
                .then(response => {
                    if (response.ok) {
                        uiAlert('System is restarting...');
                    }
                });
        }
        
        function connectWebSocket() {
            const wsUrl = 'ws://' + window.location.hostname + ':8082';
            console.log('Attempting WebSocket connection to:', wsUrl);
            
            try {
                ws = new WebSocket(wsUrl);
                // AOW HAT: 100 Hz binary frames; as Blobs (the default) Chrome's memory grows by GBs in days.
                ws.binaryType = 'arraybuffer';
                
                ws.onopen = function() {
                    console.log('WebSocket connected');
                    document.getElementById('wsStatus').textContent = 'Connected';
                };
                
                ws.onmessage = function(event) {
                    const now = Date.now();
                    packetCount++;
                    
                    // Update rate every second
                    if (now - rateUpdateTime >= 1000) {
                        const rate = packetCount;
                        document.getElementById('telemetryRate').textContent = rate;
                        packetCount = 0;
                        rateUpdateTime = now;
                    }
                };
            
                ws.onclose = function() {
                    console.log('WebSocket disconnected');
                    document.getElementById('wsStatus').textContent = 'Disconnected';
                    setTimeout(connectWebSocket, 3000);
                };
                
                ws.onerror = function(error) {
                    console.error('WebSocket error:', error);
                };
            } catch (e) {
                console.error('Failed to create WebSocket:', e);
                document.getElementById('wsStatus').textContent = 'Error';
            }
        }
        
        function updateDisplay(data) {
            // WebSocket data received - could be used for future updates
        }
        
        // Connect on page load - same as old page
        connectWebSocket();
        
        // Fetch firmware version, and the control loop's state every 5 s (AOW HAT)
        function refreshStatus() {
            fetch('/api/status')
                .then(response => response.json())
                .then(data => {
                    if (data.version) {
                        document.getElementById('firmwareVersion').textContent = data.version;
                    }
                    const loop = data.loop;
                    const rt = document.getElementById('realtime');
                    if (loop && loop.policy) {
                        const missing = [];
                        if (loop.policy === 'other') missing.push('not FIFO');
                        if (!loop.rtKernel) missing.push('non-RT kernel');
                        if (!loop.memoryLocked) missing.push('memory not locked');
                        const late = loop.lateAgoS != null && loop.lateAgoS < 60;
                        rt.textContent = missing.length ? 'off' : late ? 'late' : 'OK';
                        rt.style.color = missing.length || late ? '#ffb347' : '#8ee59a';
                        rt.title = (missing.length ? 'Not real-time: ' + missing.join(', ') + '. ' : '') +
                                   'Control loop: ' + loop.policy + ' ' + loop.priority + ', ' +
                                   (loop.rtKernel ? 'PREEMPT_RT' : 'non-RT') + ' kernel, memory ' +
                                   (loop.memoryLocked ? 'locked' : 'not locked') + '; ' +
                                   loop.missed + ' ticks missed, ' + loop.lateOver1ms + ' over 1 ms late, worst ' +
                                   loop.lateMaxEverUs + ' \u00b5s late (a tick is 10 ms)' +
                                   (loop.lateAgoS != null ? '; the last ' + loop.lateAgoS + ' s ago' : '');
                    }
                    // AOW HAT: the CPU's temperature, under-voltage and throttling.
                    const cpu = data.cpu;
                    const ct = document.getElementById('cpuTemp');
                    if (cpu && cpu.tempC != null) {
                        const recent = (now, ago) => now || (ago != null && ago < 60);
                        const lowV = recent(cpu.underVoltage, cpu.underVoltageAgoS);
                        const slowed = recent(cpu.throttling, cpu.throttleAgoS);
                        ct.textContent = Math.round(cpu.tempC) + '\u00b0C' + (lowV ? ', low V' : '') + (slowed ? ', slowed' : '');
                        ct.style.color = cpu.tempC >= cpu.warmC || lowV || slowed ? '#ffb347' : '#8ee59a';
                        const times = (n, ago) => n ? n + (n === 1 ? ' time' : ' times') + ' since start, the last ' + ago + ' s ago' : 'none since start';
                        ct.title = 'CPU ' + cpu.tempC + ' \u00b0C, highest ' + cpu.tempMaxC + ' \u00b0C since start (amber from ' +
                                   cpu.warmC + ' \u00b0C; the Pi slows the CPU at 80 \u00b0C). ' +
                                   (cpu.firmware ? 'Under-voltage (5 V below about 4.63 V): ' + times(cpu.underVoltageCount, cpu.underVoltageAgoS) +
                                                   '. Slowed by the firmware: ' + times(cpu.throttleCount, cpu.throttleAgoS) +
                                                   '. Since boot, the firmware records ' +
                                                   (cpu.underVoltageOccurred || cpu.throttleOccurred
                                                        ? [cpu.underVoltageOccurred ? 'under-voltage' : '', cpu.throttleOccurred ? 'slowing' : ''].filter(x => x).join(' and ')
                                                        : 'neither') + '.'
                                                 : 'Supply voltage not known (no Raspberry Pi firmware).');
                    }
                })
                .catch(err => {
                    const v = document.getElementById('firmwareVersion');
                    if (v.textContent === 'Loading...') v.textContent = 'Unknown';  // AOW HAT: a later miss keeps it
                });
        }
        refreshStatus();
        setInterval(refreshStatus, 5000);
        
        // Prevent zoom on double tap
        document.addEventListener('touchstart', function(event) {
            if (event.touches.length > 1) {
                event.preventDefault();
            }
        });
    </script>
</body>
</html>
)rawliteral";

#endif // TOUCH_FRIENDLY_HOME_PAGE_H