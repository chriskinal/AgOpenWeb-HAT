// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The AgOpenWeb-HAT contributors
//
// AOW HAT: the first-boot setup page (/setup, aow/setup.h), not from the firmware. A phone or
// tablet that joins the open setup network (AOWHAT-XXXX) is shown it as the network's sign-in
// page. Four steps: the unit's name and region, a login, how tablets reach the unit, and a last
// look; then /api/setup carries it out, the network last, which takes this page's own
// connection away, so the last screen says where to go next before it is sent.
// It uses the firmware pages' stylesheet. Dialogs are uiAlert (/dialog.js).

#ifndef AOW_SETUP_PAGE_H
#define AOW_SETUP_PAGE_H

const char AOW_SETUP_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Set up - AgOpenWeb HAT</title>
    <link rel="stylesheet" href="/touch.css">
    <script src="/dialog.js"></script>
    <style>
        .container { max-width: 560px; }
        .card h2 { color: #2c3e50; border-bottom-color: #ecf0f1; }
        .steps { display: flex; gap: 6px; margin-bottom: 14px; }
        .steps div { flex: 1; height: 6px; border-radius: 3px; background: #bdc3c7; }
        .steps div.on { background: #3498db; }
        .card label { display: block; font-weight: 500; margin: 14px 0 6px; }
        .card input[type="text"], .card input[type="password"], .card select {
            width: 100%; box-sizing: border-box; padding: 14px; font-size: 18px; border: 2px solid #bdc3c7; border-radius: 8px; background: white;
        }
        .help { font-size: 15px; color: #7f8c8d; margin-top: 6px; line-height: 1.35; }
        .check { display: flex; align-items: center; gap: 10px; margin-top: 16px; font-size: 17px; }
        .check input { width: 24px; height: 24px; }
        .modes { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-top: 10px; }
        .modes button { padding: 14px 8px; font-size: 17px; border: 2px solid #3498db; border-radius: 8px; background: white; color: #3498db; }
        .modes button.on { background: #3498db; color: white; }
        .buttons { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-top: 20px; }
        .buttons .touch-button { margin: 0; }
        .back { background: #95a5a6; }
        .row { display: flex; justify-content: space-between; gap: 12px; padding: 10px 0; border-bottom: 1px solid #ecf0f1; font-size: 17px; }
        .row span:last-child { font-weight: 600; text-align: right; word-break: break-all; }
        .error { color: #e74c3c; margin-top: 12px; font-size: 16px; }
        .big { font-size: 20px; font-weight: 600; word-break: break-all; }
        .step { display: none; }
        .step.on { display: block; }
    </style>
</head>
<body>
<div class="container">
    <h1>Set up this unit</h1>
    <div class="steps"><div id="s1"></div><div id="s2"></div><div id="s3"></div><div id="s4"></div></div>

    <div class="card step" id="step1">
        <h2>Name and region</h2>
        <div class="error" id="lastTry" style="display:none; margin-top:0"></div>
        <label for="hostname">Unit name</label>
        <input type="text" id="hostname" autocapitalize="none" autocorrect="off" spellcheck="false">
        <div class="help">Its name on the network: http://<span id="hostPreview">agopenweb</span>.local/. Lowercase letters, digits and hyphens.</div>
        <label for="country">Country</label>
        <select id="country"></select>
        <div class="help">Sets the Wi-Fi channels the unit may use.</div>
        <label for="timezone">Time zone</label>
        <select id="timezone"></select>
        <div class="error" id="err1"></div>
        <div class="buttons"><div></div><button class="touch-button" onclick="next(1)">Next</button></div>
    </div>

    <div class="card step" id="step2">
        <h2>Login</h2>
        <div id="haveUser" style="display:none">
            <div class="row"><span>Login</span><span id="userName"></span></div>
            <div class="help">Set by Raspberry Pi Imager.</div>
        </div>
        <div id="newUser">
            <div class="help">For maintenance over SSH or with a keyboard and screen. AgOpenWeb and these pages do not need it.</div>
            <label for="user">Login name</label>
            <input type="text" id="user" autocapitalize="none" autocorrect="off" spellcheck="false" autocomplete="username">
            <label for="password">Password</label>
            <input type="password" id="password" autocomplete="new-password">
            <label for="password2">Password again</label>
            <input type="password" id="password2" autocomplete="new-password">
        </div>
        <label class="check"><input type="checkbox" id="ssh"> Allow SSH (remote login)</label>
        <div class="error" id="err2"></div>
        <div class="buttons"><button class="touch-button back" onclick="show(1)">Back</button><button class="touch-button" onclick="next(2)">Next</button></div>
    </div>

    <div class="card step" id="step3">
        <h2>How tablets connect</h2>
        <div class="modes">
            <button id="modeAp" onclick="setMode('ap')">Its own Wi-Fi</button>
            <button id="modeClient" onclick="setMode('client')">The farm's Wi-Fi</button>
        </div>
        <div class="help" id="modeHelp"></div>
        <div id="clientPart">
            <label for="clientSsid">Farm network</label>
            <select id="clientPick" onchange="pickClient()"></select>
            <input type="text" id="clientSsid" style="margin-top:8px; display:none" placeholder="Network name" autocapitalize="none" autocorrect="off" spellcheck="false">
            <label for="clientPassword">Its password</label>
            <input type="password" id="clientPassword" placeholder="Leave empty for an open network">
            <div class="help" style="margin-top:16px">If the farm network is not found, the unit starts its own Wi-Fi instead:</div>
        </div>
        <label for="apSsid">The unit's Wi-Fi name</label>
        <input type="text" id="apSsid" autocapitalize="none" autocorrect="off" spellcheck="false">
        <label for="apPassword">Its password (8 to 63 characters)</label>
        <input type="password" id="apPassword" autocomplete="new-password">
        <label class="check"><input type="checkbox" onchange="reveal(this.checked)"> Show the passwords</label>
        <div class="error" id="err3"></div>
        <div class="buttons"><button class="touch-button back" onclick="show(2)">Back</button><button class="touch-button" onclick="next(3)">Next</button></div>
    </div>

    <div class="card step" id="step4">
        <h2>Ready</h2>
        <div id="summary"></div>
        <div class="help" id="whatNext" style="margin-top:14px"></div>
        <div class="error" id="err4"></div>
        <div class="buttons"><button class="touch-button back" onclick="show(3)">Back</button><button class="touch-button" id="finish" onclick="finish()">Finish</button></div>
    </div>

    <div class="card step" id="step5">
        <h2 id="doneTitle">Setting up</h2>
        <div id="doneText"></div>
    </div>

    <div class="card step" id="stepDone">
        <h2>This unit is set up</h2>
        <div class="help">Its network settings are on the Network page.</div>
        <div class="buttons"><a class="touch-button" href="/network">Network</a><a class="touch-button" href="/">Home</a></div>
    </div>
</div>

<script>
    let info = null, mode = 'ap';
    const $ = id => document.getElementById(id);
    const esc = s => String(s).replace(/[&<>"]/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;'}[c]));

    function show(n) {
        for (let i = 1; i <= 5; i++) $('step' + i).className = 'card step' + (i === n ? ' on' : '');
        $('stepDone').className = 'card step';
        for (let i = 1; i <= 4; i++) $('s' + i).className = i <= n ? 'on' : '';
        window.scrollTo(0, 0);
    }

    function setMode(m) {
        mode = m;
        $('modeAp').className = m === 'ap' ? 'on' : '';
        $('modeClient').className = m === 'client' ? 'on' : '';
        $('clientPart').style.display = m === 'client' ? 'block' : 'none';
        $('modeHelp').textContent = m === 'ap'
            ? 'Tablets join the unit\'s own Wi-Fi, as in a cab with no other network. The internet is not needed.'
            : 'The unit and the tablets join the farm\'s network, and reach each other on it.';
    }

    function pickClient() {
        const other = $('clientPick').value === '';
        $('clientSsid').style.display = other ? 'block' : 'none';
        if (!other) $('clientSsid').value = $('clientPick').value;
    }

    function reveal(on) {
        for (const id of ['apPassword', 'clientPassword', 'password', 'password2']) $(id).type = on ? 'text' : 'password';
    }

    function check(n) {
        if (n === 1) {
            const h = $('hostname').value.trim();
            if (!/^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?$/.test(h)) return 'Unit name: lowercase letters, digits and hyphens, not starting or ending with a hyphen';
            if (!$('country').value) return 'Pick the country the unit is used in';
            if (!$('timezone').value) return 'Pick a time zone';
        }
        if (n === 2 && info.needUser) {
            if (!/^[a-z][a-z0-9_-]{0,31}$/.test($('user').value)) return 'Login name: start with a lowercase letter; then lowercase letters, digits, - or _';
            if ($('password').value.length < 8) return 'The password must be at least 8 characters';
            if ($('password').value !== $('password2').value) return 'The two passwords differ';
        }
        if (n === 3) {
            if (mode === 'client' && !$('clientSsid').value) return 'Pick the farm network, or type its name';
            const cp = $('clientPassword').value;
            if (mode === 'client' && cp && (cp.length < 8 || cp.length > 63)) return 'A Wi-Fi password is 8 to 63 characters';
            const picked = info.seen.find(x => x.ssid === $('clientSsid').value);
            if (mode === 'client' && !cp && picked && picked.security) return 'Enter the password of ' + $('clientSsid').value;
            if (!$('apSsid').value.trim()) return 'Give the unit\'s Wi-Fi a name';
            const p = $('apPassword').value;
            if (p.length < 8 || p.length > 63) return 'The unit\'s Wi-Fi password must be 8 to 63 characters';
        }
        return '';
    }

    function next(n) {
        const e = check(n);
        $('err' + n).textContent = e;
        if (e) return;
        if (n === 3) summarize();
        show(n + 1);
    }

    function request() {
        return {
            hostname: $('hostname').value.trim(), user: $('user').value, password: $('password').value,
            ssh: $('ssh').checked, country: $('country').value, timezone: $('timezone').value, mode: mode,
            apSsid: $('apSsid').value.trim(), apPassword: $('apPassword').value,
            clientSsid: mode === 'client' ? $('clientSsid').value : '', clientPassword: mode === 'client' ? $('clientPassword').value : ''
        };
    }

    // Where to go once the unit has left this network: shown before it does.
    function nextSteps(r) {
        const host = esc(r.hostname), ap = esc(r.apSsid), addr = esc(info.address);
        if (r.mode === 'ap')
            return '<p>The unit now restarts its Wi-Fi as <span class="big">' + ap + '</span>, with your password. This page loses its connection.</p>' +
                   '<p>Join <b>' + ap + '</b> on the tablet, then open:</p>' +
                   '<p class="big">http://' + addr + ':5174</p><p>for AgOpenWeb, and http://' + addr + '/ for these pages.</p>';
        return '<p>The unit now joins <span class="big">' + esc(r.clientSsid) + '</span>. This page loses its connection.</p>' +
               '<p>Put the tablet on <b>' + esc(r.clientSsid) + '</b>, then open:</p>' +
               '<p class="big">http://' + host + '.local:5174</p><p>for AgOpenWeb, and http://' + host + '.local/ for these pages.</p>' +
               '<p>If the unit cannot join within two minutes, it comes back as <b>' + esc(info.ssid || 'AOWHAT') + '</b> (open) to try again.</p>';
    }

    function summarize() {
        const r = request();
        const rows = [
            ['Unit name', r.hostname + '.local'],
            ['Country', $('country').selectedOptions[0].textContent],
            ['Time zone', r.timezone],
            ['Login', info.needUser ? r.user : (info.user + ' (as it is)')],
            ['SSH', r.ssh ? 'On' : 'Off'],
            ['Tablets connect', r.mode === 'ap' ? 'to the unit\'s Wi-Fi' : 'over the farm\'s Wi-Fi'],
        ];
        if (r.mode === 'client') rows.push(['Farm network', r.clientSsid]);
        rows.push([r.mode === 'ap' ? 'Unit\'s Wi-Fi' : 'Unit\'s Wi-Fi (fallback)', r.apSsid]);
        $('summary').innerHTML = rows.map(x => '<div class="row"><span>' + esc(x[0]) + '</span><span>' + esc(x[1]) + '</span></div>').join('');
        $('whatNext').innerHTML = '<b>When you press Finish:</b>' + nextSteps(r);
    }

    async function finish() {
        const r = request();
        $('finish').disabled = true;
        $('err4').textContent = '';
        try {
            const res = await fetch('/api/setup', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(r) });
            const j = await res.json();
            if (!res.ok) { $('err4').textContent = j.message || 'Not accepted'; $('finish').disabled = false; return; }
        } catch (e) {
            $('err4').textContent = 'The unit did not answer: ' + e.message;
            $('finish').disabled = false;
            return;
        }
        $('doneTitle').textContent = 'Setting up';
        $('doneText').innerHTML = nextSteps(r);
        show(5);
        watch();
    }

    // How it goes, while this page can still reach the unit.
    async function watch() {
        for (let i = 0; i < 90; i++) {
            await new Promise(ok => setTimeout(ok, 2000));
            let s;
            try { s = await (await fetch('/api/setup')).json(); } catch (e) { return; }
            if (s.job === 'failed') {
                $('doneTitle').textContent = 'Not set up';
                $('doneText').innerHTML = '<p class="error">' + esc(s.message) + '</p><p>Nothing past that step was changed.</p>' +
                    '<button class="touch-button" onclick="location.reload()">Try again</button>';
                return;
            }
            if (s.job === 'done') { $('doneTitle').textContent = 'Done'; return; }
        }
    }

    function fillZones(current, browser) {
        let zones = [];
        try { zones = Intl.supportedValuesOf('timeZone'); } catch (e) { }
        for (const z of [current, browser, 'UTC']) if (z && zones.indexOf(z) < 0) zones.push(z);
        zones.sort();
        $('timezone').innerHTML = zones.map(z => '<option>' + esc(z) + '</option>').join('');
        $('timezone').value = browser || current || 'UTC';
    }

    async function load() {
        let browserZone = '';
        try { browserZone = Intl.DateTimeFormat().resolvedOptions().timeZone || ''; } catch (e) { }
        try {
            info = await (await fetch('/api/setup?zone=' + encodeURIComponent(browserZone))).json();
        } catch (e) {
            await uiAlert('The unit did not answer. Reload the page.');
            return;
        }
        if (!info.pending && info.job !== 'working') {
            for (let i = 1; i <= 5; i++) $('step' + i).className = 'card step';
            $('stepDone').className = 'card step on';
            document.querySelector('.steps').style.display = 'none';
            return;
        }
        // The last try failed (this page lost its connection before it could say): say it now.
        if (info.job === 'failed' && info.message) {
            $('lastTry').textContent = 'The last try did not work: ' + info.message + '. Check it and try again.';
            $('lastTry').style.display = 'block';
        }
        $('hostname').value = info.hostname || 'agopenweb';
        $('hostPreview').textContent = $('hostname').value;
        $('hostname').oninput = () => {
            $('hostPreview').textContent = $('hostname').value || 'NAME';
            if (!$('apSsid').dataset.edited) $('apSsid').value = 'AgOpenWeb-' + ($('hostname').value || 'agopenweb');
        };
        $('country').innerHTML = '<option value="">Pick one</option>' +
            info.countries.map(c => '<option value="' + esc(c[0]) + '">' + esc(c[1]) + '</option>').join('');
        $('country').value = info.country || info.zoneCountry || '';
        fillZones(info.timezone, browserZone);
        if (!info.needUser) {
            $('haveUser').style.display = 'block';
            $('newUser').style.display = 'none';
            $('userName').textContent = info.user;
        }
        $('apSsid').value = info.apSsid;
        $('apSsid').oninput = () => { $('apSsid').dataset.edited = '1'; };
        $('clientPick').innerHTML = info.seen.map(n => '<option value="' + esc(n.ssid) + '">' + esc(n.ssid) +
            (n.security ? '' : ' (open)') + '</option>').join('') + '<option value="">Another network...</option>';
        // None found: just the box to type the name in.
        if (!info.seen.length) {
            $('clientPick').style.display = 'none';
            $('clientSsid').placeholder = 'No networks found: type its name';
        }
        pickClient();
        setMode('ap');
        show(1);
    }
    load();
</script>
</body>
</html>
)rawliteral";

#endif
