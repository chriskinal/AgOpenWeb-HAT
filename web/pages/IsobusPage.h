// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The AgOpenWeb-HAT contributors
//
// AOW HAT: a new page, not from the firmware (the Teensy had no ISOBUS). It uses the firmware
// pages' stylesheet and layout. Settings and live state come from /api/isobus, and with them the
// AOW link gateway's (aow-linkd, docs/PLAN_VT.md section 2). Its switch acts at once through
// /api/linkgateway (the service started or stopped), apart from Apply Changes. The gateway also
// serves Proemion's Byte Command Protocol (port 30000, on by default): its switch and its clients
// are in the gateway's card.
// Dialogs are uiConfirm (/dialog.js): the browser's confirm() does nothing in an AgOpenWeb web card.

#ifndef ISOBUS_PAGE_H
#define ISOBUS_PAGE_H

const char ISOBUS_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
    <meta name="apple-mobile-web-app-capable" content="yes">
    <title>ISOBUS - AgOpenWeb HAT</title>
    <link rel="stylesheet" href="/touch.css">
    <script src="/dialog.js"></script>
    <style>
        .toggle-container { display: flex; align-items: center; justify-content: space-between; padding: 12px 0; border-bottom: 1px solid #ecf0f1; }
        .toggle-label { font-size: 18px; font-weight: 500; }
        .toggle-info { flex: 1; margin-right: 15px; }
        .help-text { font-size: 14px; color: #7f8c8d; margin-top: 5px; line-height: 1.3; }
        select { width: 100%; padding: 15px; font-size: 18px; border: 2px solid #bdc3c7; border-radius: 8px; background: white; }
        .nav-buttons { display: grid; grid-template-columns: 1fr 1fr; gap: 15px; margin-bottom: 20px; }
        .row { display: flex; justify-content: space-between; padding: 10px 0; border-bottom: 1px solid #ecf0f1; font-size: 17px; }
        .row:last-child { border-bottom: none; }
        .row span:last-child { font-weight: 600; text-align: right; }
        .good { color: #27ae60; } .warn { color: #e67e22; } .bad { color: #e74c3c; } .idle { color: #7f8c8d; }
        .sections { display: flex; flex-wrap: wrap; gap: 4px; margin-top: 10px; }
        .section { width: 30px; height: 38px; border-radius: 4px; font-size: 12px; line-height: 38px; text-align: center; color: white; background: #bdc3c7; }
        .section.on { background: #27ae60; }
        .section.wanted { background: #e67e22; }
        .section.unwanted { background: #e74c3c; }
        .legend { font-size: 13px; color: #7f8c8d; margin-top: 8px; }
    </style>
    <script>
        const STATE = {
            'not built': ['This build has no ISOBUS stack', 'bad'],
            'disabled': ['Off', 'idle'],
            'starting': ['Claiming an address...', 'warn'],
            'claimed': ['On the bus', 'good'],
            'failed': ['Failed: see the log', 'bad']
        };
        const TECU = {
            'off': ['Off', 'idle'],
            'waiting': ['Checking the bus for a tractor ECU...', 'warn'],
            'active': ['Standing in: sending speed', 'good'],
            'tractor has one': ["The tractor's own is used", 'good'],
            'failed': ['Failed: address 240 not free', 'bad']
        };

        function set(id, text, cls) {
            const e = document.getElementById(id);
            e.textContent = text;
            e.className = cls || '';
        }

        let isoState = 'disabled';  // the built-in task controller's, for the two-task-controllers warning

        function showStatus(s) {
            isoState = s.state;
            const st = STATE[s.state] || [s.state, ''];
            set('state', st[0], st[1]);
            set('bus', s.state === 'disabled' ? '-' : 'CAN' + s.channel + ' (' + s.interface + ')');
            set('address', s.address !== undefined ? s.address : '-');
            if (s.state === 'claimed')
                set('busActive', s.busActive ? 'Yes' : 'No: nothing else is answering', s.busActive ? 'good' : 'warn');
            else set('busActive', '-');
            const te = TECU[s.tractorEcu.state] || [s.tractorEcu.state, ''];
            set('tecu', s.state === 'disabled' ? '-' : te[0], te[1]);
            set('speed', s.tractorEcu.state === 'active' ? s.tractorEcu.speed.toFixed(1) + ' km/h' : '-');
            const TERM = { off: ['Off', ''], waiting: ['No terminal on the bus', ''], connected: ['On the terminal', 'good'] };
            const tm = TERM[s.terminal] || [s.terminal, ''];
            set('terminal_state', s.state === 'disabled' ? '-' : tm[0], tm[1]);

            const tc = s.taskController;
            const have = tc.sections > 0;
            set('implement', have ? (tc.implement || 'unnamed') : (s.state === 'claimed' ? 'None connected' : '-'), have ? 'good' : 'idle');
            set('sectionCount', have ? tc.sections : '-');
            set('width', have && tc.width > 0 ? tc.width.toFixed(2) + ' m' : '-');
            set('sectionControl', have ? (tc.sectionControl ? 'On' : 'Off: no app') : '-', tc.sectionControl ? 'good' : 'idle');
            const box = document.getElementById('sections');
            if (box.childElementCount !== tc.sections) {
                box.innerHTML = '';
                for (let i = 0; i < tc.sections; i++) {
                    const d = document.createElement('div');
                    d.textContent = i + 1;
                    box.appendChild(d);
                }
            }
            for (let i = 0; i < tc.sections; i++) {
                const want = tc.setpoint[i] === '1', is = tc.actual[i] === '1';
                box.children[i].className = 'section' + (want && is ? ' on' : want ? ' wanted' : is ? ' unwanted' : '');
            }
            document.getElementById('legend').style.display = have ? 'block' : 'none';
        }

        const BUSSTATE = {
            'error active': ['OK', 'good'], 'error warning': ['Errors (warning)', 'warn'],
            'error passive': ['Errors (passive)', 'warn'], 'bus-off': ['Bus off', 'bad'], 'down': ['Interface down', 'bad']
        };

        let gwPending = false;   // a switch is on its way: the poll does not move the toggle meanwhile
        let gwConnected = false;

        function showGateway(g) {
            g = g || {};
            document.getElementById('gw_switch_row').style.display = g.installed ? 'flex' : 'none';
            document.getElementById('gw_settings').style.display = g.installed ? 'block' : 'none';
            set('gw_announced', g.announced ? (g.name || g.defaultName) : g.network ? 'Not while the gateway is off' : 'Not announced (this unit only)');
            if (!gwPending) document.getElementById('gw_enabled').checked = !!g.enabled;
            gwConnected = !!g.clientConnected;
            if (!g.running) {
                set('gw_state', !g.installed ? 'Not installed on this unit' : g.enabled ? 'On, not answering yet' : 'Off', g.enabled ? 'warn' : 'idle');
                ['gw_terminal', 'gw_listen', 'gw_proemion', 'gw_channel', 'gw_bus', 'gw_frames', 'gw_dropped'].forEach(id => set(id, '-'));
                return;
            }
            set('gw_state', g.clientConnected ? 'Terminal connected' : 'Waiting for AgOpenWeb', g.clientConnected ? 'good' : 'warn');
            set('gw_terminal', g.clientConnected ? (g.client || 'unnamed') + ' (' + g.clientAddress + ')' : '-');
            set('gw_listen', (g.allNetworks ? 'Every network' : 'This unit only') + ', port ' + g.port, g.allNetworks ? 'warn' : '');
            const pc = g.proemionClients || 0;
            if (!g.proemionPort)
                set('gw_proemion', g.proemion ? 'Not served (port 30000 in use)' : 'Off', g.proemion ? 'warn' : '');
            else if (pc && isoState !== 'disabled')
                set('gw_proemion', 'Port ' + g.proemionPort + ', ' + pc + (pc === 1 ? ' client' : ' clients') +
                    '; the built-in task controller is on too', 'warn');
            else
                set('gw_proemion', 'Port ' + g.proemionPort + ', ' + (pc ? pc + (pc === 1 ? ' client' : ' clients') : 'no clients'), pc ? 'good' : '');
            const ch = g.channels && g.channels[0];
            set('gw_channel', ch ? ch.interface + (ch.bitrate ? ', ' + ch.bitrate / 1000 + ' kbit/s' : '') : '-');
            const bs = ch ? (BUSSTATE[ch.state] || [ch.state, '']) : ['-', ''];
            set('gw_bus', ch && ch.state !== 'error active' && ch.state !== 'down' ? bs[0] + ' (tx ' + ch.txErrors + ', rx ' + ch.rxErrors + ')' : bs[0], bs[1]);
            set('gw_frames', g.clientConnected ? g.framesToClient + ' to the terminal, ' + g.framesToBus + ' to the bus' : '-');
            const lost = g.rxDropped + g.txDropped;
            set('gw_dropped', g.clientConnected ? (lost ? g.rxDropped + ' from the bus, ' + g.txDropped + ' to it' : 'None') : '-', lost ? 'warn' : '');
        }

        async function switchGateway(box) {
            const on = box.checked;
            if (!on && gwConnected && !await uiConfirm('AgOpenWeb has the implement\'s screens open through the gateway. Switching it off disconnects them. Switch off?', 'Switch off')) {
                box.checked = true;
                return;
            }
            gwPending = true;
            const msg = document.getElementById('gw_msg');
            msg.innerHTML = '<div class="status">' + (on ? 'Switching on...' : 'Switching off...') + '</div>';
            fetch('/api/linkgateway', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ enabled: on }) })
                .then(r => r.json())
                .then(d => {
                    if (d.status !== (on ? 'on' : 'off')) throw new Error(d.message || 'not switched');
                    msg.innerHTML = '<div class="status success">' + (on ? 'On. It starts with the unit from now on.' : 'Off. It stays off when the unit restarts.') + '</div>';
                    setTimeout(() => { msg.innerHTML = ''; }, 5000);
                })
                .catch(e => {
                    box.checked = !on;
                    msg.innerHTML = '<div class="status error">Error: ' + e.message + '</div>';
                })
                .finally(() => { setTimeout(() => { gwPending = false; }, 1500); });
        }

        // The name and the network, filled once when the page opens (the poll does not overwrite typing).
        function loadGateway(g) {
            g = g || {};
            const name = document.getElementById('gw_name');
            name.value = g.name || '';
            name.placeholder = g.defaultName || '';
            document.getElementById('gw_network').checked = !!g.network;
            document.getElementById('gw_proemion_on').checked = g.proemion !== false;
        }

        async function saveGateway() {
            const network = document.getElementById('gw_network').checked;
            if (gwConnected && !await uiConfirm('Saving restarts the gateway: AgOpenWeb reconnects within about a second. Save?', 'Save')) return;
            const msg = document.getElementById('gw_msg');
            msg.innerHTML = '<div class="status">Saving...</div>';
            fetch('/api/linkgateway', { method: 'POST', headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ name: document.getElementById('gw_name').value.trim(), network: network,
                    proemion: document.getElementById('gw_proemion_on').checked }) })
                .then(r => r.json())
                .then(d => {
                    if (d.status !== 'saved') throw new Error(d.message || 'not saved');
                    msg.innerHTML = '<div class="status success">Saved.' + (network ? ' Tablets on this unit\'s network can find the gateway while it is on.' : ' Only AgOpenWeb on this unit can use it.') + '</div>';
                    setTimeout(() => { msg.innerHTML = ''; }, 6000);
                })
                .catch(e => { msg.innerHTML = '<div class="status error">Error: ' + e.message + '</div>'; });
        }

        function poll() {
            fetch('/api/isobus').then(r => r.json()).then(d => { showStatus(d.status); showGateway(d.linkGateway); })
                .catch(() => set('state', 'No answer from the daemon', 'bad'));
        }

        function loadSettings() {
            fetch('/api/isobus').then(r => r.json()).then(d => {
                document.getElementById('enabled').checked = d.enabled;
                document.getElementById('channel').value = d.channel;
                document.getElementById('tractorEcu').checked = d.tractorEcu;
                document.getElementById('terminal').checked = d.terminal;
                showStatus(d.status);
                showGateway(d.linkGateway);
                loadGateway(d.linkGateway);
            });
        }

        function saveSettings() {
            const body = {
                enabled: document.getElementById('enabled').checked,
                channel: parseInt(document.getElementById('channel').value),
                tractorEcu: document.getElementById('tractorEcu').checked,
                terminal: document.getElementById('terminal').checked
            };
            const msg = document.getElementById('status');
            msg.innerHTML = '<div class="status">Saving...</div>';
            fetch('/api/isobus', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) })
                .then(r => r.json())
                .then(async d => {
                    if (d.status !== 'saved') throw new Error(d.message || 'not saved');
                    if (!d.restartRequired) {
                        msg.innerHTML = '<div class="status success">Saved. Nothing changed.</div>';
                        setTimeout(() => { msg.innerHTML = ''; }, 4000);
                        return;
                    }
                    if (await uiConfirm('Saved. ISOBUS settings take effect when the HAT software restarts. Steering stops for a few seconds. Restart now?', 'Restart now')) {
                        msg.innerHTML = '<div class="status">Restarting...</div>';
                        fetch('/api/restart', { method: 'POST' }).finally(() => setTimeout(() => location.reload(), 4000));
                    } else {
                        msg.innerHTML = '<div class="status">Saved. Takes effect at the next restart.</div>';
                    }
                })
                .catch(e => { msg.innerHTML = '<div class="status error">Error: ' + e.message + '</div>'; });
        }

        window.onload = function() {
            loadSettings();
            setInterval(poll, 1000);
        };
    </script>
</head>
<body>
    <div class="container">
        <h1>ISOBUS</h1>

        <div class="nav-buttons">
            <button type="button" class="touch-button" style="background: #7f8c8d;" onclick="window.location.href='/'">Back to Home</button>
            <button type="submit" class="touch-button" form="settingsForm">Apply Changes</button>
        </div>

        <div id="status"></div>

        <form id="settingsForm" onsubmit="saveSettings(); return false;">
            <div class="card">
                <div class="toggle-container">
                    <div class="toggle-info">
                        <label for="enabled" class="toggle-label">ISOBUS Section Control</label>
                        <div class="help-text">
                            Act as the task controller for an ISOBUS implement: the sections AgOpenWeb switches are sent to the implement.
                        </div>
                    </div>
                    <label class="toggle-switch">
                        <input type="checkbox" id="enabled">
                        <span class="toggle-slider"></span>
                    </label>
                </div>

                <div class="form-group" style="margin-top: 15px;">
                    <label for="channel">CAN Channel:</label>
                    <select id="channel">
                        <option value="1">CAN1</option>
                        <option value="2">CAN2 (Default)</option>
                        <option value="3">CAN3</option>
                    </select>
                    <div class="help-text">
                        The channel wired to the implement bus. It runs at 250 kbit/s whatever the CAN Steering page says. On a tractor's ISOBUS leave this channel's 120 ohm jumper open: the bus is terminated already.
                    </div>
                </div>

                <div class="toggle-container" style="margin-top: 15px; border-bottom: none;">
                    <div class="toggle-info">
                        <label for="tractorEcu" class="toggle-label">Send Speed When the Tractor Does Not</label>
                        <div class="help-text">
                            If no tractor ECU is on the bus, stand in for one and send ground speed, which most implements need. It is never used beside a tractor's own.
                        </div>
                    </div>
                    <label class="toggle-switch">
                        <input type="checkbox" id="tractorEcu">
                        <span class="toggle-slider"></span>
                    </label>
                </div>

                <div class="toggle-container" style="border-bottom: none;">
                    <div class="toggle-info">
                        <label for="terminal" class="toggle-label">Show a Status Screen on the Tractor's Terminal</label>
                        <div class="help-text">
                            If the bus has a virtual terminal, put the task controller's status screen on it: connection, implement, sections and diagnostics.
                        </div>
                    </div>
                    <label class="toggle-switch">
                        <input type="checkbox" id="terminal">
                        <span class="toggle-slider"></span>
                    </label>
                </div>
            </div>
        </form>

        <h2>Bus</h2>
        <div class="card">
            <div class="row"><span>State</span><span id="state">-</span></div>
            <div class="row"><span>Channel</span><span id="bus">-</span></div>
            <div class="row"><span>Our address</span><span id="address">-</span></div>
            <div class="row"><span>Other devices answering</span><span id="busActive">-</span></div>
            <div class="row"><span>Tractor ECU</span><span id="tecu">-</span></div>
            <div class="row"><span>Speed sent</span><span id="speed">-</span></div>
            <div class="row"><span>Terminal screen</span><span id="terminal_state">-</span></div>
        </div>

        <h2>Implement</h2>
        <div class="card">
            <div class="row"><span>Implement</span><span id="implement">-</span></div>
            <div class="row"><span>Sections</span><span id="sectionCount">-</span></div>
            <div class="row"><span>Working width</span><span id="width">-</span></div>
            <div class="row"><span>Section control</span><span id="sectionControl">-</span></div>
            <div class="sections" id="sections"></div>
            <div class="legend" id="legend" style="display: none;">
                Green: on. Orange: asked for, not yet reported on. Red: reported on, not asked for. Grey: off.
            </div>
        </div>

        <h2>Virtual Terminal Gateway</h2>
        <div class="card">
            <div class="toggle-container" id="gw_switch_row" style="display: none;">
                <div class="toggle-info">
                    <label for="gw_enabled" class="toggle-label">Gateway On</label>
                    <div class="help-text">
                        Carries the implement bus to AgOpenWeb, which then shows the implement's own screens. Leave it off on a tractor whose own terminal shows them, or the implement sees two terminals. Takes effect at once; steering is not affected.
                    </div>
                </div>
                <label class="toggle-switch">
                    <input type="checkbox" id="gw_enabled" onchange="switchGateway(this)">
                    <span class="toggle-slider"></span>
                </label>
            </div>
            <div id="gw_settings" style="display: none;">
                <div class="form-group">
                    <label for="gw_name">Gateway Name:</label>
                    <input type="text" id="gw_name" maxlength="63" autocomplete="off">
                    <div class="help-text">
                        The name tablets show when they look for gateways. Give each tractor its own, for example "Fendt 724" or "Sprayer cab".
                    </div>
                </div>
                <div class="toggle-container">
                    <div class="toggle-info">
                        <label for="gw_network" class="toggle-label">Tablets on the Network</label>
                        <div class="help-text">
                            Off: only AgOpenWeb on this unit uses the gateway. On: a tablet running AgOpenWeb on this unit's network finds it by name and connects. Anyone on that network can then reach the implement bus, as they can the steering: use it on the tractor's own network, not a farm or office network.
                        </div>
                    </div>
                    <label class="toggle-switch">
                        <input type="checkbox" id="gw_network">
                        <span class="toggle-slider"></span>
                    </label>
                </div>
                <div class="toggle-container" style="border-bottom: none;">
                    <div class="toggle-info">
                        <label for="gw_proemion_on" class="toggle-label">Proemion Port</label>
                        <div class="help-text">
                            Also serves the bus on port 30000 in Proemion's CANlink protocol, for programs that speak it, such as AOG-TaskController (connect to this unit's address). Reached from the network only with Tablets on the Network on. Don't run a second task controller while the built-in one is on.
                        </div>
                    </div>
                    <label class="toggle-switch">
                        <input type="checkbox" id="gw_proemion_on">
                        <span class="toggle-slider"></span>
                    </label>
                </div>
                <button type="button" class="touch-button" onclick="saveGateway()">Save Gateway Settings</button>
            </div>
            <div id="gw_msg"></div>
            <div class="row"><span>Gateway</span><span id="gw_state">-</span></div>
            <div class="row"><span>Announced as</span><span id="gw_announced">-</span></div>
            <div class="row"><span>Terminal</span><span id="gw_terminal">-</span></div>
            <div class="row"><span>Listening on</span><span id="gw_listen">-</span></div>
            <div class="row"><span>Proemion</span><span id="gw_proemion">-</span></div>
            <div class="row"><span>Channel</span><span id="gw_channel">-</span></div>
            <div class="row"><span>Bus</span><span id="gw_bus">-</span></div>
            <div class="row"><span>Frames</span><span id="gw_frames">-</span></div>
            <div class="row"><span>Lost</span><span id="gw_dropped">-</span></div>
        </div>
    </div>
</body>
</html>
)rawliteral";

#endif // ISOBUS_PAGE_H
