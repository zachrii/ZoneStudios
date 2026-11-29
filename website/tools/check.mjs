// Static checks for the built site: node tools/check.mjs
// every page has title / description / one h1 / lang; every local link and asset exists; anchors into the learning
// center exist; lesson highlight boxes sit inside their screenshots; scripts parse.
import fs from 'node:fs';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..'), OUT = path.join(ROOT, 'public');
let fails = 0;
const fail = m => { console.log('FAIL  ' + m); ++fails; };
const walk = d => fs.readdirSync(d, { withFileTypes: true }).flatMap(e => e.isDirectory() ? walk(path.join(d, e.name)) : [path.join(d, e.name)]);
const files = walk(OUT), html = files.filter(f => f.endsWith('.html'));

global.window = {};
eval(fs.readFileSync(path.join(OUT, 'assets/data/courses.js'), 'utf8'));
const C = window.ZS_COURSES, courseIds = new Set(C.courses.map(c => c.id));

for (const f of html)
{
  const s = fs.readFileSync(f, 'utf8'), rel = path.relative(OUT, f);
  if (!/<title>[^<]{5,}<\/title>/.test(s)) fail(`${rel}: no title`);
  if (!/<meta name="description" content="[^"]{20,}">/.test(s)) fail(`${rel}: no description`);
  if (!/<html lang="en">/.test(s)) fail(`${rel}: no lang`);
  const h1 = (s.match(/<h1[\s>]/g) || []).length;
  if (h1 > 1 || (h1 === 0 && !rel.endsWith('lesson.html'))) fail(`${rel}: ${h1} h1`);
  for (const m of s.matchAll(/(?:href|src)="([^"]+)"/g))
  {
    const u = m[1];
    if (/^(https?:|mailto:|data:|#)/.test(u) || u.includes('${')) continue;
    const [p, hash] = u.split('#');
    const target = path.resolve(path.dirname(f), decodeURI(p.split('?')[0]));
    if (!fs.existsSync(target)) { fail(`${rel}: broken link ${u}`); continue; }
    if (hash && target.endsWith(path.join('learn', 'index.html')) && !courseIds.has(hash)) fail(`${rel}: unknown course anchor #${hash}`);
    if (hash && target.endsWith('lesson.html') && !C.courses.some(c => c.lessons.some(l => `${c.id}--${l.id}` === hash))) fail(`${rel}: unknown lesson #${hash}`);
  }
  for (const m of s.matchAll(/<img [^>]*>/g)) if (!/alt="/.test(m[0])) fail(`${rel}: img without alt`);
}
let scenes = 0;
for (const c of C.courses)
  for (const l of c.lessons)
  {
    if (l.practice && !fs.existsSync(path.join(OUT, 'practice', l.practice))) fail(`${c.id}/${l.id}: missing practice ${l.practice}`);
    if (l.status !== 'planned' && !l.scenes.length) fail(`${c.id}/${l.id}: no scenes`);
    if (l.status !== 'planned' && !fs.existsSync(path.join(OUT, 'learn/production', c.id, l.id + '.vtt'))) fail(`${c.id}/${l.id}: no captions`);
    for (const s of l.scenes)
    {
      ++scenes;
      const [x, y, w, h] = s.box;
      if (x < 0 || y < 0 || w < 8 || h < 8 || x + w > s.w + 1 || y + h > s.h + 1) fail(`${c.id}/${l.id}: box ${s.box} outside ${s.s} (${s.w}x${s.h})`);
      if (s.vo.split(/\s+/).length / s.dur > 3.4) fail(`${c.id}/${l.id}: narration too fast for ${s.dur}s: "${s.vo.slice(0, 40)}..."`);
    }
  }
for (const f of files.filter(f => f.endsWith('.js')))
  try { execFileSync(process.execPath, ['--check', f]); } catch (e) { fail(`${path.relative(OUT, f)}: syntax error`); }
console.log(`${html.length} pages, ${scenes} scenes checked`);
console.log(fails ? `\n${fails} FAILED` : '\nALL PASS');
process.exit(fails ? 1 : 0);
