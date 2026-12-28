#!/usr/bin/env node
// Exact-edge compile/link driver for the unified R11 stage (SafeHouse 0.5.469).
// Does not modify baseline, R9, R10, installed game, or saves.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import { spawnSync } from 'node:child_process';

const bad = m => { throw Error(m); };
const inside = (p, c) => {
    const a = path.relative(p, c);
    return a === '' || (!path.isAbsolute(a) && a !== '..' && !a.startsWith('..' + path.sep));
};
const q = p => {
    if (/["\r\n]/.test(p)) bad('Unsafe response argument');
    return '"' + p.replaceAll('\\', '/') + '"';
};
const file = p => {
    const a = fs.realpathSync(p);
    if (!fs.statSync(a).isFile()) bad('Missing file ' + p);
    return a;
};
const hash = p => crypto.createHash('sha256').update(fs.readFileSync(p)).digest('hex');

function words(s) {
    const result = [];
    let w = '';
    for (let i = 0; i < s.length; i++) {
        const c = s[i];
        if (c === '$') {
            const x = s[++i];
            if (!['$', ':', ' '].includes(x)) bad('Unsupported Ninja escape');
            w += x;
        } else if (/\s/.test(c)) {
            if (w) { result.push(w); w = ''; }
        } else w += c;
    }
    if (w) result.push(w);
    return result;
}

function properties(lines, index) {
    const p = new Map();
    for (let i = index + 1; i < lines.length && lines[i].startsWith(' '); i++) {
        const m = /^  ([A-Z_]+) = (.*)$/.exec(lines[i]);
        if (m) p.set(m[1], m[2]);
    }
    return p;
}

function run() {
    const arg = { dry: false };
    for (let i = 2; i < process.argv.length; i++) {
        const k = process.argv[i];
        if (k === '--dry-run') { arg.dry = true; continue; }
        const v = process.argv[++i];
        if (!v || !['--build', '--stage', '--out'].includes(k) || arg[k]) bad('Invalid argument ' + k);
        arg[k] = v;
    }
    const build = fs.realpathSync(arg['--build'] || bad('Supply --build'));
    const stage = fs.realpathSync(arg['--stage'] || bad('Supply --stage'));
    const desired = path.resolve(arg['--out'] || bad('Supply --out NEW_CANDIDATE_DIR'));
    const out = path.join(fs.realpathSync(path.dirname(desired)), path.basename(desired));
    const base = fs.realpathSync(path.join(path.dirname(build), 'source', 'Sly2-Release'));
    if (inside(path.dirname(build), out) || inside(stage, out) || inside(path.dirname(build), stage) || fs.existsSync(out)) {
        bad('Use NEW isolated stage/output outside baseline');
    }
    const manifest = JSON.parse(fs.readFileSync(path.join(stage, 'stage-manifest.json'), 'utf8'));
    if (manifest.target !== 'SafeHouse 0.5.469' ||
        manifest.kind !== 'R11 unified SessionBus + Native Puppet + Esc soft-pause + F4 Room UI') {
        bad('Unexpected stage manifest');
    }
    for (const [rel, want] of Object.entries(manifest.files)) {
        const p = file(path.join(stage, rel));
        if (!inside(stage, p) || hash(p) !== want) bad('Stage hash mismatch: ' + rel);
    }
    for (const [name, want] of [['pickup.cpp', manifest.pinned.pickup], ['update.cpp', manifest.pinned.update]]) {
        if (hash(path.join(base, name)) !== want) bad('Baseline world TU mismatch: ' + name);
    }

    const cache = fs.readFileSync(path.join(build, 'CMakeCache.txt'), 'utf8');
    const compiler = file(cache.match(/^CMAKE_CXX_COMPILER:[^=]+=(.+)$/m)?.[1]?.trim() || '');
    if (!/x86_64-w64-mingw32-clang\+\+\.exe$/i.test(compiler)) bad('Wrong baseline compiler');
    const lines = fs.readFileSync(path.join(build, 'build.ninja'), 'utf8').replace(/\r/g, '').split('\n');
    const prefix = 'runtime/CMakeFiles/Sly2-Release.dir/';

    const plan = [
        { name: 'game.cpp', source: 'game.cpp', edge: 'game.cpp.obj', replace: true },
        { name: 'render.cpp', source: 'render.cpp', edge: 'render.cpp.obj', replace: true },
        { name: 'menu.cpp', source: 'menu.cpp', edge: 'menu.cpp.obj', replace: true },
        { name: 'po.cpp', source: 'po.cpp', edge: 'po.cpp.obj', replace: true },
        { name: 'moviegl.cpp', source: 'moviegl.cpp', edge: 'moviegl.cpp.obj', replace: true },
        { name: 'joy.cpp', source: 'joy.cpp', edge: 'joy.cpp.obj', replace: true },
        { name: 'net_transport.cpp', source: 'session-bus-v05469/net_transport.cpp', edge: 'open-sly-presence/src/net_transport.cpp.obj', replace: true },
        { name: 'pose_codec.cpp', source: 'session-runtime-v05469/pose_codec.cpp', edge: 'open-sly-presence/src/game_bridge.cpp.obj', replace: true },
        { name: 'coop_state.cpp', source: 'session-runtime-v05469/coop_state.cpp', edge: 'open-sly-presence/src/game_bridge.cpp.obj', replace: false },
        { name: 'native_room_ui.cpp', source: 'native-room-ui-v05469/native.cpp', edge: 'game.cpp.obj', replace: false },
    ];

    const objectsDir = path.join(out, 'objects');
    const newObjects = new Map();
    const extraObjects = [];
    const jobs = [];

    for (const a of plan) {
        const starts = 'build ' + prefix + a.edge + ': CXX_COMPILER__Sly2-Release_unscanned_Release ';
        const indexes = lines.flatMap((l, i) => l.startsWith(starts) ? [i] : []);
        if (indexes.length !== 1) bad('Expected exact compile edge ' + a.edge);
        const p = properties(lines, indexes[0]);
        for (const k of ['DEFINES', 'FLAGS', 'INCLUDES']) {
            if (!p.has(k) || /[\r\n$]/.test(p.get(k))) bad('Unexpected compile properties ' + k);
        }
        if (!p.get('FLAGS').includes('-std=gnu++20') || !p.get('FLAGS').includes('sly_win32_compat.h')) {
            bad('Unexpected native compiler flags for ' + a.name);
        }
        const obj = path.join(objectsDir, a.name + '.obj');
        const src = file(path.join(stage, a.source));
        const response = [
            p.get('DEFINES'),
            '-I' + q(path.join(stage, 'shared-include')),
            '-I' + q(path.join(stage, 'session-bus-v05469')),
            '-I' + q(path.join(stage, 'session-runtime-v05469')),
            '-I' + q(path.join(stage, 'esc-native-v05469')),
            '-I' + q(path.join(stage, 'native-room-ui-v05469')),
            p.get('INCLUDES'),
            p.get('FLAGS'),
            '-iquote ' + q(stage),
            '-iquote ' + q(base),
            '-c ' + q(src),
            '-o ' + q(obj),
        ].join('\n') + '\n';
        jobs.push({ ...a, obj, rsp: obj + '.rsp', log: obj + '.log', response });
        if (a.replace) newObjects.set(prefix + a.edge, obj);
        else extraObjects.push(obj);
    }

    const ix = lines.flatMap((l, i) => l.startsWith('build runtime/Sly2-Release.exe: CXX_EXECUTABLE_LINKER__Sly2-Release_Release ') ? [i] : []);
    if (ix.length !== 1) bad('Expected one runtime link edge');
    const edge = words(lines[ix[0]]);
    const sep = edge.indexOf('|');
    const inputs = edge.slice(3, sep);
    if (sep < 3 || inputs.length < 100) bad('Unexpected link inputs');
    const props = properties(lines, ix[0]);
    for (const k of ['FLAGS', 'LINK_PATH', 'LINK_LIBRARIES']) {
        if (!props.has(k) || /[\r\n$]/.test(props.get(k))) bad('Unexpected link properties ' + k);
    }
    const rules = fs.readFileSync(path.join(build, 'CMakeFiles/rules.ninja'), 'utf8').replace(/\r/g, '');
    const rule = rules.match(/rule CXX_EXECUTABLE_LINKER__Sly2-Release_Release\n([\s\S]*?)\n\n/);
    if (!rule || !rule[1].includes('rspfile_content = $in $LINK_PATH $LINK_LIBRARIES') || !rule[1].includes('-Wl,--major-image-version,0,--minor-image-version,0')) {
        bad('Unexpected linker rule');
    }
    const used = new Set();
    const actual = inputs.map(item => {
        if (!item.startsWith(prefix) || !/\.(obj|res)$/.test(item)) bad('Unexpected link input: ' + item);
        if (newObjects.has(item)) { used.add(item); return newObjects.get(item); }
        return file(path.join(build, item));
    });
    if (used.size !== newObjects.size) bad('Not all replacement objects matched link edge');
    for (const ex of extraObjects) actual.push(ex);

    if (actual.filter(p => p.endsWith('net_transport.cpp.obj')).length !== 1 ||
        actual.filter(p => p.endsWith('coop_state.cpp.obj')).length !== 1 ||
        actual.some(p => p.endsWith('game_bridge.cpp.obj'))) {
        bad('Duplicate transport/state or legacy bridge still in link');
    }

    console.log((arg.dry ? 'DRY RUN: ' : '') + `${jobs.length} compile jobs (${newObjects.size} replaced, ${extraObjects.length} extra), ${actual.length} link inputs.`);
    if (arg.dry) return;

    fs.mkdirSync(out);
    fs.mkdirSync(objectsDir);
    const env = { ...process.env, PATH: path.dirname(compiler) + ';' + process.env.PATH };
    for (const j of jobs) {
        fs.writeFileSync(j.rsp, j.response, { flag: 'wx' });
        const fd = fs.openSync(j.log, 'wx');
        let result;
        try {
            result = spawnSync(compiler, ['@' + j.rsp], { cwd: build, env, windowsHide: true, stdio: ['ignore', fd, fd] });
        } finally {
            fs.closeSync(fd);
        }
        if (result.error || result.status !== 0 || !fs.existsSync(j.obj) || !fs.statSync(j.obj).size) {
            const tail = fs.readFileSync(j.log, 'utf8').slice(-2000);
            bad(`Compile failed ${j.name}; inspect ${j.log}\n${tail}`);
        }
        console.log(`${j.name} compiled: ${fs.statSync(j.obj).size} bytes`);
    }

    const exe = path.join(out, 'Sly2-Release.exe');
    const rsp = exe + '.rsp';
    const implib = exe + '.import.a';
    const log = exe + '.link.log';
    fs.writeFileSync(rsp, actual.map(q).join('\n') + '\n' + props.get('LINK_PATH') + '\n' + props.get('LINK_LIBRARIES') + '\n', { flag: 'wx' });
    const fd = fs.openSync(log, 'wx');
    let result;
    try {
        result = spawnSync(compiler, ['-O1', '-DNDEBUG', '@' + rsp, '-o', exe, '-Wl,--out-implib,' + implib, '-Wl,--major-image-version,0,--minor-image-version,0'], { cwd: build, env, windowsHide: true, stdio: ['ignore', fd, fd] });
    } finally {
        fs.closeSync(fd);
    }
    if (result.error || result.status !== 0 || !fs.existsSync(exe) || !fs.statSync(exe).size) {
        const tail = fs.readFileSync(log, 'utf8').slice(-2000);
        bad(`Link failed; inspect ${log}\n${tail}`);
    }
    console.log(`Linked R11 candidate: ${exe}`);
    console.log(`Size: ${fs.statSync(exe).size} bytes, SHA256: ${hash(exe)}`);
}

try { run(); } catch (e) { console.error(e.message); process.exitCode = 1; }
