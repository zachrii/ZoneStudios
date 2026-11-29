# Browser tests for the built site: python3 tools/browser_test.py  (serves public/ and drives Chrome)
import http.server, threading, functools, sys, os, json
from playwright.sync_api import sync_playwright
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'public')
SHOTS = sys.argv[1] if len(sys.argv) > 1 else None
class Quiet (http.server.SimpleHTTPRequestHandler):
    def log_message (self, *a): pass
srv = http.server.ThreadingHTTPServer(('127.0.0.1', 8765), functools.partial(Quiet, directory=ROOT))
threading.Thread(target=srv.serve_forever, daemon=True).start()
B = 'http://127.0.0.1:8765/'
fails = 0
def check(ok, what):
    global fails
    print(('PASS  ' if ok else 'FAIL  ') + what)
    if not ok: fails += 1
pages = [p for p in os.popen(f'cd {ROOT} && find . -name "*.html" -not -path "./learn/production/*"').read().split() ]
with sync_playwright() as pw:
    br = pw.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--autoplay-policy=no-user-gesture-required'])
    for vp, name in [({'width': 1440, 'height': 900}, 'desktop'), ({'width': 375, 'height': 800}, 'phone')]:
        ctx = br.new_context(viewport=vp)
        pg = ctx.new_page()
        errors = []
        pg.on('pageerror', lambda e: errors.append(str(e)))
        pg.on('console', lambda m: errors.append(m.text) if m.type == 'error' and 'fonts.g' not in m.text else None)
        pg.route('**/fonts.googleapis.com/**', lambda r: r.fulfill(body='', content_type='text/css'))
        for p in sorted(pages):
            errors.clear()
            pg.goto(B + p[2:], wait_until='load')
            pg.wait_for_timeout(250)
            over = pg.evaluate('document.documentElement.scrollWidth - innerWidth')
            check(not errors and over <= 1, f'{name} {p}: no errors, no sideways scroll' + (f' {errors[:2]}' if errors else '') + (f' overflow {over}px' if over > 1 else ''))
            if SHOTS and p in ('./index.html', './learn/index.html', './808-sampler.html', './pricing.html'):
                pg.screenshot(path=f'{SHOTS}/{name}-{p[2:].replace("/", "_")}.png', full_page=(name == 'phone' and p == './index.html'))
        # mobile menu
        pg.goto(B + 'index.html')
        if name == 'phone':
            pg.click('.menu-toggle'); check(pg.is_visible('#nav a[href="learn/index.html"]'), 'phone: menu opens and shows links')
        else:
            pg.click('.drop > button'); check(pg.is_visible('.drop .menu a[href="808-sampler.html"]'), 'desktop: Product menu opens')
            pg.keyboard.press('Escape'); check(not pg.is_visible('.drop .menu'), 'Escape closes it')
        # step sequencer
        pg.goto(B + 'index.html'); pg.wait_for_timeout(200)
        n = pg.locator('.seq .step').count(); check(n == 64, f'{name}: sequencer has 64 steps ({n})')
        first = pg.locator('.seq .step').nth(1); before = first.get_attribute('aria-pressed'); first.click()
        check(first.get_attribute('aria-pressed') != before, f'{name}: clicking a step toggles it')
        pg.click('.seq .play'); pg.wait_for_timeout(600)
        check(pg.locator('.seq .step.now').count() == 4 and pg.inner_text('.seq .play') == 'Stop', f'{name}: Play runs the sequencer (playhead moving)')
        pg.click('.seq .play'); pg.click('.seq .clear'); check(pg.locator('.seq .step[aria-pressed=true]').count() == 0, f'{name}: Clear empties it')
        ctx.close()
    # ---------------- learning center
    ctx = br.new_context(viewport={'width': 1440, 'height': 900}); pg = ctx.new_page()
    pg.route('**/fonts.googleapis.com/**', lambda r: r.fulfill(body='', content_type='text/css'))
    pg.goto(B + 'learn/index.html'); pg.wait_for_timeout(200)
    total = pg.locator('#catalog li').count(); check(total >= 30, f'catalog lists {total} lessons')
    pg.fill('#q', 'comping'); pg.wait_for_timeout(100)
    check(pg.locator('#catalog li').count() == 1 and 'Loop takes' in pg.inner_text('#catalog'), 'search "comping" finds the takes lesson')
    pg.fill('#q', ''); pg.click('.chip[data-level=Advanced]')
    check(all('Advanced' in t for t in pg.locator('#catalog .course header .pill').all_inner_texts()), 'level filter shows only Advanced')
    pg.click('.chip[data-level=All]')
    pg.click('#catalog a[href="lesson.html#808s--envelopes"]'); pg.wait_for_timeout(300)
    check('Volume and pitch envelopes' in pg.inner_text('h1'), 'lesson opens from the catalog')
    pg.click('#pp'); pg.wait_for_timeout(3300)
    sub = pg.inner_text('.stage .sub'); check('Four pages' in sub, 'Play: intro then scene 1 with its caption')
    box = pg.evaluate("(()=>{const h=document.querySelector('.hl').getBoundingClientRect();return [h.width,h.height]})()")
    check(box[0] > 50 and box[1] > 5, f'highlight box is placed ({box})')
    pg.click('.stamps li:nth-child(3) button'); pg.wait_for_timeout(700)
    check('Copy an envelope' in pg.inner_text('.stage .sub') and pg.inner_text('#time').startswith('0:21'), 'timestamp jumps to its scene (' + pg.inner_text('#time') + ')')
    pg.click('#next'); pg.wait_for_timeout(300)
    check('Lesson complete' in pg.inner_text('.card-intro'), 'finishing the walkthrough shows the outro and completes the lesson')
    if SHOTS:
        pg.click('#prev'); pg.wait_for_timeout(900); pg.screenshot(path=f'{SHOTS}/lesson.png')
    pg.goto(B + 'learn/index.html'); pg.wait_for_timeout(200)
    check(pg.locator('#catalog li.done').count() == 1, 'completion is remembered in the catalog')
    check('Continue' in pg.inner_text('#resume') or 'Start' in pg.inner_text('#resume'), 'resume button: ' + pg.inner_text('#resume'))
    pg.goto(B + 'learn/lesson.html#advanced--mastering'); pg.wait_for_timeout(200)
    check('planned' in pg.inner_text('#body').lower() and pg.locator('#pp').count() == 0, 'planned lesson has no fake player')
    pg.goto(B + 'learn/lesson.html#808s--sampler-basics'); pg.wait_for_timeout(200)
    href = pg.get_attribute('a[href*="practice/"]', 'href'); r = pg.request.get(B + 'learn/' + href)
    check(r.ok and len(r.body()) > 1000, 'practice project downloads')
    r = pg.request.get(B + 'learn/production/808s/envelopes.vtt'); check(r.ok and r.text().startswith('WEBVTT'), 'captions are served')
    pg.goto(B + 'docs.html'); pg.fill('#dq', 'sidechain'); pg.wait_for_timeout(100)
    check(pg.locator('#docs article').count() >= 1 and 'Mixer' in pg.inner_text('#docs'), 'docs search finds sidechain')
    br.close()
srv.shutdown()
print('\n%d FAILED' % fails if fails else '\nALL PASS')
sys.exit(1 if fails else 0)
