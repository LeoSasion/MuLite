// Node 20+ with --expose-gc. Optional argument: original platform.patch for shallow checkouts.
// Measure script insertion and background save completion in a VM. No WASM or frames run.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {createHash, webcrypto} from 'node:crypto';
import {readFileSync} from 'node:fs';
import {setTimeout as delay} from 'node:timers/promises';
import {createContext, Script} from 'node:vm';

const root = new URL('../', import.meta.url);
const patch = 'release/patches/client/platform.patch';
const base = '5016c6fa5a3c07e3f207543f679e9659e766144f';
const original = process.argv[2] ? readFileSync(process.argv[2], 'utf8') :
    execFileSync('git', ['show', base + ':' + patch], {cwd:root, encoding:'utf8'});
function source(text) {
    const block = text.split('+++ b/client/src/platform/Web/browser.js\n')[1].split('diff --git ')[0];
    return block.slice(block.indexOf('\n') + 1).replace(/^\+/gm, '');
}
const before = source(original);
assert.equal(createHash('sha256').update(before).digest('hex'),
    '1adb515ec43ea691cafca0a543a358e648b6d5c4894f754fb73ce67929e3fd02');
const loaders = [before, source(readFileSync(new URL(patch, root), 'utf8'))].map(js => new Script(js));
const manifest = JSON.parse(readFileSync(new URL('release/client.json', root)));
const size = Object.values(manifest).reduce((sum,[n]) => sum + n, 0);
const pack = new Uint8Array(size);
for (let i = 0; i < size; i++) pack[i] = (i + i/480) % 256;
const hash = createHash('sha256').update(pack).digest('hex');
const versions = {'main.js':'a'.repeat(64), 'main.wasm':'b'.repeat(64), 'main.data':hash};
const settings = {renew:40, fetch:50, match:3, put:30, rounds:101, warmup:5, size};

async function sample(loader, hit) {
    let complete, finishDisk, first, requests = 0;
    const script = new Promise(resolve => { complete = resolve; });
    const writing = hit ? null : new Promise(resolve => { finishDisk = resolve; });
    const canvas = {addEventListener(){}, style:{}};
    const guest = new Response(new Uint8Array(16), {headers:{'X-Mu-Assets':JSON.stringify(versions)}});
    const cached = hit ? new Response(pack, {headers:{'X-Mu-Pack':hash}}) : null;
    const payload = hit ? null : new Response(pack);
    const env = createContext({
        document: {getElementById:id=>id==='canvas'?canvas:{}, createElement:()=>({}),
                   head:{append(){ first ??= performance.now(); }},
                   body:{append(){ complete(performance.now()); }}},
        navigator:{gpu:{requestAdapter:async()=>({})}}, WebAssembly:{Suspending(){}},
        isSecureContext:true, crossOriginIsolated:true, location:{protocol:'https:',host:'test.invalid'},
        MutationObserver:class{observe(){}}, addEventListener(){}, setInterval(){},
        performance, crypto:webcrypto, Response,
        caches:{async open(){ return {
            async match(){ await delay(settings.match); return cached; },
            async put(key,r){
                assert.equal((await r.arrayBuffer()).byteLength, size);
                await delay(settings.put);
                finishDisk(performance.now());
            }
        }; }},
        async fetch(path){
            if (path === '/guest') return guest;
            if (path === '/renew') { await delay(settings.renew); return new Response('ok'); }
            assert.equal(path, '/main.data?v=' + hash);
            requests++;
            await delay(settings.fetch);
            return payload;
        }
    });
    const start = performance.now();
    loader.runInContext(env);
    const submitted = await script;
    const done = writing ? Math.max(await writing, submitted) : submitted;
    const data = env.Module.getPreloadedPackage('main.data', size);
    assert.equal(Buffer.compare(pack, Buffer.from(data)), 0);
    assert.equal(requests, hit ? 0 : 1);
    return {preload:first-start, script:submitted-start, finished:done-start, requests};
}

const times = {cold:[[],[]], hot:[[],[]]};
console.log(settings);
for (let r = -settings.warmup; r < settings.rounds; r++) {
    for (const state of (r & 1 ? ['cold','hot'] : ['hot','cold'])) {
        for (const i of (r & 1 ? [0,1] : [1,0])) {
            global.gc?.();
            const row = await sample(loaders[i], state === 'hot');
            if (r >= 0) times[state][i].push(row);
        }
    }
}
for (const state in times) for (const key of ['preload','script','finished','requests']) {
    const stats = times[state].map(rows => {
        const a = rows.map(s=>s[key]).sort((a,b)=>a-b);
        return [0.5,0.95,0.99].map(p=>a[Math.ceil(p*a.length)-1].toFixed(2)).join('/');
    });
    console.log(state, key, 'P50/P95/P99', stats[0], '->', stats[1]);
}
for (const [key, [a,b]] of Object.entries(times)) {
    const deltas = a.map((row, i) => b[i].script - row.script).sort((a,b)=>a-b);
    console.log(key, 'script median paired change (ms)', deltas[Math.floor(deltas.length/2)].toFixed(2),
        'faster pairs', deltas.filter(d=>d<0).length + '/' + deltas.length);
}
