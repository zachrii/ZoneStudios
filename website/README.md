# Zone Studios website and learning center

Static site: no server code, no accounts, no tracking. Hosts anywhere that serves files (GitHub Pages, Netlify, Cloudflare Pages, any web host).

```
website/
  src/
    site.json            version, download links, contact email, pricing text, release notes, FAQ   <- edit this first
    data/courses.mjs     every course, lesson, step, shortcut and walkthrough scene (the single source of truth)
    assets/              CSS, JS, icons, screenshots (rendered from the real app)
    practice/            practice projects used by the courses (saved by the app itself)
    production-README.md how lesson videos are produced (intro/outro, delivery)
  tools/
    build.mjs            builds everything into public/
    check.mjs            static checks: links, titles, descriptions, alt text, lesson boxes, script syntax
    browser_test.py      drives Chrome: every page on desktop + phone, menus, the beat preview, learning center, lesson player
  public/                the built site (upload this folder)
```

## Build and test
```
node tools/build.mjs
node tools/check.mjs
python3 tools/browser_test.py        # needs Playwright + Chrome
```

## Before going live
1. `site.json`: set `url` to your domain, `contactEmail`, and the two download links (the default points at the GitHub releases page of the private repo, which the public can't open).
2. Pricing: the page says no checkout is live. When you sell licences, add a real checkout provider (for example Paddle, Lemon Squeezy or Stripe Checkout) and update the plans; never collect card details on this site yourself.
3. Terms and privacy are plain-language starting points, not legal advice. Have them checked before you charge money.

## Adding a lesson
Add it to `src/data/courses.mjs` (steps, shortcuts, scenes with a screenshot and a highlight box), run the build. The lesson page, search index, script, storyboard and caption files are generated. If a feature isn't in the app yet, give the lesson `status: "planned"`.

## New screenshots
`tests/shots.cpp` in this repo renders the screenshots and practice projects from the real app headlessly; re-run it after UI changes so the site never shows an old interface.
