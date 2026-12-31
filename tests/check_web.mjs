// Exercise the shipped browser bootstrap without a GPU, guest server or game assets.
import assert from 'node:assert/strict';
import { webcrypto } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { Script } from 'node:vm';

const patch = readFileSync(new URL('../release/patches/client/platform.patch', import.meta.url), 'utf8');
const file = 'client/src/platform/Web/browser.js';
const hunk = patch.split(`+++ b/${file}\n`)[1].split('\ndiff --git ')[0].split('\n');
assert.equal(hunk.shift(), `@@ -0,0 +1,${hunk.length} @@`);
assert(hunk.every(line => line.startsWith('+')));
const bootstrap = new Script(hunk.map(line => line.slice(1)).join('\n'), {filename: file});
const bytes = Uint8Array.of(17, 23, 85, 21);
const digest = Buffer.from(await webcrypto.subtle.digest('SHA-256', bytes)).toString('hex');
const key = '/main.data';
const url = key + '?v=' + digest;

async function start(cache, {body = bytes, marks = [], renew = 'ok', fallback} = {}) {
    const requests = [], scripts = [];
    const status = {};
    let done;
    const settled = new Promise(resolve => { done = resolve; });
    const retry = {set hidden(value) { if (!value) done(); }};
    const context = {
        crypto: webcrypto, Response, isSecureContext: true, crossOriginIsolated: true,
        navigator: {gpu: {requestAdapter: async () => ({info: {isFallbackAdapter: fallback}})}},
        WebAssembly: {Suspending() {}}, location: {protocol: 'https:', host: 'localhost'},
        addEventListener() {}, setInterval() {}, MutationObserver: class { observe() {} },
        document: {
            getElementById: id => ({status, retry})[id] ?? {addEventListener() {}, focus() {}},
            createElement: () => ({}), head: {append() {}},
            body: {append(script) { scripts.push(script.src); done(); }},
        },
        performance: {mark(name, options) {
            marks.push(name);
            if (name === 'mulite-adapter-ready') assert.equal(options.detail.fallback, fallback ?? null);
        }},
        caches: {open: async () => { if (!cache) throw Error(); return cache; }},
        fetch: async (path, options) => {
            requests.push(path);
            if (path === '/guest') return new Response(new Uint8Array(16), {
                headers: {'X-Mu-Assets': JSON.stringify({'main.data': digest})},
            });
            if (path === '/renew') return new Response(renew);
            assert.equal(path, url);
            assert.equal(options.cache, cache ? 'no-store' : 'default');
            return new Response(body);
        },
    };
    bootstrap.runInNewContext(context);
    await settled;
    return {module: context.Module, requests, marks, scripts, status};
}

test('a blocked cache write cannot block the verified pack or depend on its buffer',
     {timeout: 3000}, async () => {
    let entry;
    let finished = false;
    const result = await start({
        async match() {},
        put(path, snapshot) {
            entry = {path, snapshot};
            // Finish only in the next event-loop turn, after the current microtasks.
            return new Promise(resolve => setImmediate(() => { finished = true; resolve(); }));
        },
    });
    assert.equal(finished, false);
    assert.deepEqual(result.requests, ['/guest', '/renew', url]);
    assert.deepEqual(result.scripts, ['/main.js']);
    const pack = result.module.getPreloadedPackage(key, bytes.length);
    assert.deepEqual(new Uint8Array(pack), bytes);
    assert.deepEqual(result.marks, ['mulite-adapter-ready', 'mulite-session-ready',
        'mulite-pack-fetch', 'mulite-pack-verified', 'mulite-pack-handoff']);
    structuredClone(pack, {transfer: [pack]}); // MEMFS may consume the original immediately.
    assert.equal(entry.path, key);
    assert.equal(entry.snapshot.headers.get('X-Mu-Pack'), digest);
    assert.deepEqual(new Uint8Array(await entry.snapshot.arrayBuffer()), bytes);
});

test('a verified hit skips download and corrupted or stale entries are replaced', async () => {
    for (const [data, version, hit] of [
        [bytes, digest, true], [new Uint8Array(4), digest, false], [bytes, 'old', false],
    ]) {
        let writes = 0;
        const result = await start({
            async match() { return new Response(data, {headers: {'X-Mu-Pack': version}}); },
            async put() { ++writes; },
        });
        assert.equal(result.marks.includes('mulite-pack-hit'), hit);
        assert.equal(result.requests.includes(url), !hit);
        assert.equal(writes, hit ? 0 : 1);
        assert.deepEqual(new Uint8Array(result.module.getPreloadedPackage(key, bytes.length)), bytes);
    }
});

test('unavailable storage, a synchronous failure or rejected quota still allows startup', async () => {
    for (const cache of [undefined, {async match() {}, put() { throw Error(); }},
                         {async match() {}, async put() { throw Error(); }}]) {
        const result = await start(cache);
        assert.deepEqual(result.scripts, ['/main.js']);
        assert.deepEqual(new Uint8Array(result.module.getPreloadedPackage(key, bytes.length)), bytes);
    }
});

test('a bad download reaches neither storage nor the game', async () => {
    let writes = 0;
    const result = await start({async match() {}, async put() { ++writes; }}, {body: new Uint8Array(4)});
    assert.deepEqual(result.marks, ['mulite-adapter-ready', 'mulite-session-ready',
        'mulite-pack-fetch', 'mulite-start-failed']);
    assert.deepEqual(result.requests, ['/guest', '/renew', url]);
    assert.equal(writes, 0);
    assert.deepEqual(result.scripts, []);
    assert.match(result.status.textContent, /校验失败/);
});

test('a delayed cache hit precedes handoff and game readiness stays separate', async () => {
    const marks = [];
    const {module} = await start({
        async match() {
            await new Promise(setImmediate);
            marks.push('read-complete');
            return new Response(bytes, {headers: {'X-Mu-Pack': digest}});
        },
    }, {marks, fallback: true});
    assert.deepEqual(marks, ['mulite-adapter-ready', 'mulite-session-ready', 'read-complete',
        'mulite-pack-hit', 'mulite-pack-verified']);
    module.getPreloadedPackage(key, bytes.length);
    module.ready();
    module.ready();
    module.closed();
    assert.deepEqual(marks.slice(5), ['mulite-pack-handoff', 'mulite-ready']);
});

test('cookie rejection and wrong pack size report failure without false readiness', async () => {
    const denied = await start(undefined, {renew: 'denied'});
    assert.deepEqual(denied.requests, ['/guest', '/renew']);
    assert.deepEqual(denied.marks, ['mulite-adapter-ready', 'mulite-start-failed']);

    const {module, marks} = await start(undefined, {fallback: false});
    assert.throws(() => module.getPreloadedPackage(key, bytes.length + 1), /size mismatch/);
    module.onAbort();
    module.ready();
    assert.deepEqual(marks, ['mulite-adapter-ready', 'mulite-session-ready', 'mulite-pack-fetch',
        'mulite-pack-verified', 'mulite-start-failed']);
});
