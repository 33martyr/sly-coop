#!/usr/bin/env node
// Local R11 unified launcher (SafeHouse 0.5.469): SessionBus + Native Puppet + Esc soft-pause + F4 Room UI.
// Does not modify installed SafeHouse, game assets, or user saves.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHash, randomUUID } from 'node:crypto';
import { spawn, execFileSync } from 'node:child_process';

const root = fs.realpathSync(path.join(path.dirname(fileURLToPath(import.meta.url)), '../..'));
const expected = 'fe5416c57795ff20699c1d3dbddb5dc75534dfd049d463e41e0643fc7799e2b2';
const usage = 'launch-r11.mjs [--role ui|host|guest] [--room PARIS-R11] [--address 127.0.0.1] [--private-lan] [--port 42950] [--world 2] [--install-root path] [--data-dir path] [--dry-run]';
const bad = m => { throw Error(m); };
const sha = p => createHash('sha256').update(fs.readFileSync(p)).digest('hex');
const inside = (p, c) => {
    const a = path.relative(p, c);
    return a === '' || (!path.isAbsolute(a) && a !== '..' && !a.startsWith('..' + path.sep));
};
const canonical = (p, isDir = false) => {
    const r = fs.realpathSync(p), st = fs.statSync(r);
    if (isDir ? !st.isDirectory() : !st.isFile()) bad('Missing required path: ' + p);
    return r;
};
function version(p) {
    return execFileSync('powershell.exe', [
        '-NoProfile', '-NonInteractive', '-Command',
        '(Get-Item -LiteralPath $env:S2COOP_VERSION_FILE -ErrorAction Stop).VersionInfo.ProductVersion'
    ], { env: { ...process.env, S2COOP_VERSION_FILE: p }, windowsHide: true, encoding: 'utf8' }).trim();
}

function ipKind(s) {
    const raw = s.split('.');
    if (raw.length !== 4 || raw.some(x => !/^(0|[1-9]\d{0,2})$/.test(x) || Number(x) > 255)) return 'invalid';
    if (s === '127.0.0.1') return 'loopback';
    const [a, b, , d] = raw.map(Number);
    return d !== 0 && d !== 255 && (a === 10 || (a === 172 && b >= 16 && b <= 31) || (a === 192 && b === 168)) ? 'private' : 'invalid';
}

function main() {
    if (process.platform !== 'win32') bad('Windows x64 only.');
    const c = { role: 'ui', room: 'PARIS-R11', address: '127.0.0.1', lan: false, port: 42950, world: '2', dry: false };
    const seen = new Set();
    for (let i = 2; i < process.argv.length; i++) {
        const k = process.argv[i].toLowerCase();
        if (seen.has(k)) bad('Duplicate option ' + k);
        seen.add(k);
        if (k === '--dry-run') { c.dry = true; continue; }
        if (k === '--private-lan') { c.lan = true; continue; }
        const v = process.argv[++i];
        if (!v) bad(usage);
        if (k === '--role') c.role = v.toLowerCase();
        else if (k === '--room') c.room = v;
        else if (k === '--address') c.address = v;
        else if (k === '--port') { if (!/^\d+$/.test(v)) bad('Invalid port'); c.port = Number(v); }
        else if (k === '--world') { if (!/^\d+$/.test(v)) bad('Invalid world'); c.world = v; }
        else if (k === '--install-root') c.installRoot = v;
        else if (k === '--data-dir') c.dataDir = v;
        else bad(usage);
    }
    if (!['ui', 'host', 'guest'].includes(c.role) || !/^[A-Za-z0-9-]{4,28}$/.test(c.room)) bad(usage);
    if (!Number.isInteger(c.port) || c.port < 1 || c.port > 65535 || c.port === 42642) bad('Invalid single-Bus port');
    const kind = ipKind(c.address);
    if (kind === 'invalid' || (kind === 'private' && !c.lan)) bad('Specific canonical RFC1918 private IP requires --private-lan; public/wildcard addresses forbidden.');

    const localapp = process.env.LOCALAPPDATA;
    if (!localapp && !c.installRoot) bad('Supply --install-root.');
    const bin = canonical(path.join(c.installRoot || path.join(localapp, 'Programs', 'SafeHouse'), 'bin'), true);
    const data = canonical(c.dataDir || path.join(localapp, 'SafeHouse', 'installations', 'sly2'), true);
    canonical(path.join(data, 'Worlds'), true);

    const exe = canonical(path.join(root, 'dist', 'safehouse-v05469-r13b', 'Sly2-Release.exe'));
    if (!inside(root, exe) || sha(exe) !== expected) bad('R11 executable missing or hash mismatch.');
    const installed = canonical(path.join(bin, 'Sly2-Release.exe'));
    if (sha(installed) === expected || version(installed) !== '0.5.469') bad('Separate official SafeHouse 0.5.469 x64 installation required.');
    for (const d of ['SDL2.dll', 'avcodec-61.dll', 'avutil-59.dll', 'swscale-8.dll', 'libc++.dll', 'libunwind.dll', 'libwinpthread-1.dll']) {
        canonical(path.join(bin, d));
    }

    const profiles = path.join(root, 'local', 'r11-profiles');
    const profile = path.join(profiles, c.role + '-' + randomUUID().replaceAll('-', ''));
    const clean = Object.fromEntries(Object.entries(process.env).filter(([k]) => !/^S2COOP_|^SLY2N_/i.test(k)));
    const env = {
        ...clean,
        PATH: bin + ';' + (clean.PATH || ''),
        S2COOP_NATIVE_PUPPET: '1',
        S2COOP_AVATAR: '1',
        S2COOP_NATIVE_CLIP: '1',
        S2COOP_NATIVE_ROOT_TRACE: '1',
    };
    if (c.role !== 'ui') {
        env.S2COOP_ROLE = c.role;
        env.S2COOP_ROOM = c.room;
        env.S2COOP_ADDRESS = c.address;
        env.S2COOP_MOTOR_PORT = String(c.port);
        env.S2COOP_MOTOR_SPAWN_ALIGN = '1';
        if (kind === 'private') env.S2COOP_MOTOR_LAN = '1';
    }

    console.log(`R11 Unified (SessionBus + Native Puppet + Esc soft-pause + F4 Room UI)`);
    console.log(`Mode: ${c.role}${c.role === 'ui' ? ' (press F4 in-game to Host or Join)' : ` room=${c.room} ${c.address}:${c.port}${kind === 'private' ? ' (private LAN)' : ''}`}`);
    console.log(`Profile: ${profile}`);
    if (c.dry) { console.log('DRY RUN: no profile created and no game launched.'); return; }

    fs.mkdirSync(profile, { recursive: true });
    if (!inside(root, fs.realpathSync(profile)) || fs.lstatSync(profile).isSymbolicLink()) bad('Redirected profile');
    fs.writeFileSync(path.join(profile, 'Settings.ini'), '[Controls]\r\nIgnore Controller When Unfocused = On\r\n', { flag: 'wx' });

    const logPath = path.join(profile, 'coop-r11.log');
    const log = fs.createWriteStream(logPath, { fd: fs.openSync(logPath, 'wx'), autoClose: true });
    log.write(`R11 unified session role=${c.role} candidate=${expected}\n`);
    const child = spawn(exe, ['--data-dir', data, '--user-dir', profile, '--renderer', 'opengl', '--world', c.world, '--map-state', 'complete'], {
        cwd: profile, env, windowsHide: false, stdio: ['inherit', 'pipe', 'pipe']
    });

    function drain(stream, display) {
        let partial = '';
        stream.setEncoding('utf8');
        const line = s => {
            if (/^\[(?:Native roots|Native puppet|Open motor)\]/.test(s)) log.write(s + '\n');
            display.write(s + '\n');
        };
        stream.on('data', chunk => {
            partial += chunk;
            let i;
            while ((i = partial.indexOf('\n')) >= 0) {
                line(partial.slice(0, i).replace(/\r$/, ''));
                partial = partial.slice(i + 1);
            }
        });
        stream.on('end', () => { if (partial) line(partial.replace(/\r$/, '')); });
    }
    drain(child.stdout, process.stdout);
    drain(child.stderr, process.stderr);
    child.on('error', e => { console.error(e.message); process.exitCode = 1; });
    child.on('close', (code, signal) => {
        log.end('Game process closed status=' + String(code ?? signal) + '\n');
        if (code !== 0 || signal) { console.error('R11 exited ' + (code ?? signal)); process.exitCode = 1; }
    });
}

try { main(); } catch (e) { console.error(e.message); process.exitCode = 1; }
