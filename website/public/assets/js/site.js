// Zone Studios site: navigation, scroll reveals, the animated anaconda and the playable step sequencer.
{
  document.documentElement.classList.add('js');
  // ---------- mobile menu + features dropdown
  const toggle = document.querySelector('.menu-toggle'), nav = document.getElementById('nav');
  if (toggle && nav) toggle.addEventListener('click', () => { const open = nav.classList.toggle('open'); toggle.setAttribute('aria-expanded', open); });
  for (const d of document.querySelectorAll('.drop')) {
    const b = d.querySelector('button');
    b.addEventListener('click', e => { e.stopPropagation(); const o = d.classList.toggle('open'); b.setAttribute('aria-expanded', o); });
    d.addEventListener('keydown', e => { if (e.key === 'Escape') { d.classList.remove('open'); b.setAttribute('aria-expanded', false); b.focus(); } });
  }
  document.addEventListener('click', () => { for (const d of document.querySelectorAll('.drop.open')) { d.classList.remove('open'); d.querySelector('button').setAttribute('aria-expanded', false); } });

  // ---------- reveal on scroll
  const reduce = matchMedia('(prefers-reduced-motion: reduce)').matches;
  const revealer = 'IntersectionObserver' in window && !reduce ? new IntersectionObserver(es => es.forEach(e => { if (e.isIntersecting) { e.target.classList.add('in'); revealer.unobserve(e.target); } }), { rootMargin: '0px 0px -8% 0px' }) : null;
  for (const el of document.querySelectorAll('.reveal')) revealer ? revealer.observe(el) : el.classList.add('in');

  // ---------- the anaconda: a long scaled body slithering behind the hero
  const cv = document.querySelector('canvas.snake');
  if (cv) {
    const ctx = cv.getContext('2d');
    let W = 0, H = 0, t = 0, running = true;
    const size = () => { const r = cv.getBoundingClientRect(), d = Math.min(2, devicePixelRatio || 1); W = r.width; H = r.height; cv.width = W * d; cv.height = H * d; ctx.setTransform(d, 0, 0, d, 0, 0); };
    const sizer = new ResizeObserver(size); sizer.observe(cv);
    const N = 90;
    const spine = tt => {
      const pts = [];
      for (let i = 0; i < N; i++) {
        const u = i / (N - 1);
        const x = W * (1.08 - u * 1.25) + Math.sin(u * 3.1 + tt * 0.6) * W * 0.03;
        const y = H * (1.03 - 0.13 * Math.sin(u * Math.PI * 0.9)) + Math.sin(u * 9 - tt * 1.7) * H * 0.035 * (0.4 + u);   // low, under the headline
        pts.push([x, y]);
      }
      return pts;
    };
    const draw = () => {
      if (!W) return;
      ctx.clearRect(0, 0, W, H);
      const p = spine(t), base = Math.max(14, Math.min(W, H) * 0.06);
      for (let pass = 0; pass < 2; pass++)
        for (let i = N - 2; i >= 0; i--) {
          const u = i / (N - 1), w = base * (0.25 + 0.75 * Math.sin(Math.min(1, u * 1.15) * Math.PI * 0.95 + 0.05));
          const [x0, y0] = p[i], [x1, y1] = p[i + 1];
          ctx.lineCap = 'round';
          if (pass === 0) { ctx.strokeStyle = 'rgba(0,0,0,.55)'; ctx.lineWidth = w + 10; ctx.beginPath(); ctx.moveTo(x0, y0 + 8); ctx.lineTo(x1, y1 + 8); ctx.stroke(); continue; }
          const g = ctx.createLinearGradient(x0, y0 - w / 2, x0, y0 + w / 2);
          g.addColorStop(0, '#3fb5a8'); g.addColorStop(.45, '#1f7f80'); g.addColorStop(1, '#0c333a');
          ctx.strokeStyle = g; ctx.lineWidth = w; ctx.beginPath(); ctx.moveTo(x0, y0); ctx.lineTo(x1, y1); ctx.stroke();
          if (i % 2 === 0) { ctx.strokeStyle = 'rgba(0,14,18,.45)'; ctx.lineWidth = 1.2; ctx.beginPath(); ctx.arc(x0, y0, w * 0.32, 0.2, Math.PI - 0.2); ctx.stroke(); }
        }
      // head + eye
      const [hx, hy] = p[N - 1], [px, py] = p[N - 4], ang = Math.atan2(hy - py, hx - px), hw = base * 0.55;
      ctx.save(); ctx.translate(hx, hy); ctx.rotate(ang);
      ctx.fillStyle = '#1c6a70'; ctx.beginPath(); ctx.ellipse(hw * 0.3, 0, hw * 1.3, hw * 0.78, 0, 0, Math.PI * 2); ctx.fill();
      ctx.fillStyle = '#ff6a45'; ctx.beginPath(); ctx.ellipse(hw * 0.75, -hw * 0.32, hw * 0.24, hw * 0.17, 0, 0, Math.PI * 2); ctx.fill();
      ctx.fillStyle = '#061216'; ctx.beginPath(); ctx.ellipse(hw * 0.75, -hw * 0.32, hw * 0.05, hw * 0.15, 0, 0, Math.PI * 2); ctx.fill();
      if (Math.sin(t * 2.2) > 0.6) { ctx.strokeStyle = '#ff8260'; ctx.lineWidth = 2; ctx.beginPath(); ctx.moveTo(hw * 1.55, 0); ctx.lineTo(hw * 2.2, 0); ctx.lineTo(hw * 2.45, -hw * 0.2); ctx.moveTo(hw * 2.2, 0); ctx.lineTo(hw * 2.45, hw * 0.2); ctx.stroke(); }
      ctx.restore();
    };
    const loop = () => { if (running) { t += 0.016; draw(); } requestAnimationFrame(loop); };
    if (reduce) { t = 1.3; setTimeout(draw, 60); } else requestAnimationFrame(loop);
    const vis = new IntersectionObserver(es => { running = es[0].isIntersecting; }); vis.observe(cv);
  }

  // ---------- playable step sequencer (Web Audio, all sounds synthesized here)
  const seq = document.querySelector('.seq');
  if (seq) {
    const rows = [
      { name: 'Kick', steps: [0, 3, 8, 10] }, { name: 'Clap', steps: [4, 12] },
      { name: 'Hi-hat', steps: [0, 2, 4, 6, 7, 8, 10, 12, 14, 15] }, { name: '808', steps: [0, 6, 10] }];
    const grid = seq.querySelector('.rows');
    grid.innerHTML = rows.map((r, ri) => `<div class="row"><span>${r.name}</span>${Array.from({ length: 16 }, (_, s) => `<button class="step" aria-label="${r.name} step ${s + 1}" aria-pressed="${r.steps.includes(s)}" data-r="${ri}" data-s="${s}"></button>`).join('')}</div>`).join('');
    grid.addEventListener('click', e => { const b = e.target.closest('.step'); if (b) b.setAttribute('aria-pressed', b.getAttribute('aria-pressed') !== 'true'); });
    let ac = null, timer = null, step = 0, next = 0, bpm = 140;
    const noise = () => { const b = ac.createBuffer(1, ac.sampleRate * 0.5, ac.sampleRate), d = b.getChannelData(0); for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1; return b; };
    let nb = null;
    const voices = [
      t => { const o = ac.createOscillator(), g = ac.createGain(); o.frequency.setValueAtTime(150, t); o.frequency.exponentialRampToValueAtTime(42, t + 0.12); g.gain.setValueAtTime(1, t); g.gain.exponentialRampToValueAtTime(0.001, t + 0.35); o.connect(g).connect(out); o.start(t); o.stop(t + 0.4); },
      t => { const s = ac.createBufferSource(), f = ac.createBiquadFilter(), g = ac.createGain(); s.buffer = nb; f.type = 'bandpass'; f.frequency.value = 1400; g.gain.setValueAtTime(0.8, t); g.gain.exponentialRampToValueAtTime(0.001, t + 0.18); s.connect(f).connect(g).connect(out); s.start(t); s.stop(t + 0.2); },
      t => { const s = ac.createBufferSource(), f = ac.createBiquadFilter(), g = ac.createGain(); s.buffer = nb; f.type = 'highpass'; f.frequency.value = 7000; g.gain.setValueAtTime(0.35, t); g.gain.exponentialRampToValueAtTime(0.001, t + 0.05); s.connect(f).connect(g).connect(out); s.start(t); s.stop(t + 0.06); },
      t => { const o = ac.createOscillator(), g = ac.createGain(), sh = ac.createWaveShaper(); const c = new Float32Array(256); for (let i = 0; i < 256; i++) { const x = i / 128 - 1; c[i] = Math.tanh(x * 2.5); } sh.curve = c; o.frequency.setValueAtTime(98, t); o.frequency.exponentialRampToValueAtTime(49, t + 0.08); g.gain.setValueAtTime(0.9, t); g.gain.exponentialRampToValueAtTime(0.001, t + 0.7); o.connect(sh).connect(g).connect(out); o.start(t); o.stop(t + 0.75); }];
    let out = null;
    const btn = seq.querySelector('.play'), bpmIn = seq.querySelector('input[type=range]'), bpmOut = seq.querySelector('.bpm b');
    bpmIn.addEventListener('input', () => { bpm = +bpmIn.value; bpmOut.textContent = bpm; });
    const tick = () => {
      while (next < ac.currentTime + 0.12) {
        for (const b of grid.querySelectorAll(`.step[data-s="${step}"]`)) if (b.getAttribute('aria-pressed') === 'true') voices[+b.dataset.r](next);
        const shown = step, at = next;
        setTimeout(() => { for (const b of grid.querySelectorAll('.step.now')) b.classList.remove('now'); for (const b of grid.querySelectorAll(`.step[data-s="${shown}"]`)) b.classList.add('now'); }, Math.max(0, (at - ac.currentTime) * 1000));
        next += 60 / bpm / 4; step = (step + 1) % 16;
      }
    };
    btn.addEventListener('click', async () => {
      try {
        if (!ac) { ac = new (window.AudioContext || window.webkitAudioContext)(); out = ac.createGain(); out.gain.value = 0.6; out.connect(ac.destination); nb = noise(); }
        await ac.resume();
        if (timer) { clearInterval(timer); timer = null; btn.textContent = 'Play'; btn.setAttribute('aria-pressed', false); for (const b of grid.querySelectorAll('.step.now')) b.classList.remove('now'); return; }
        step = 0; next = ac.currentTime + 0.05; timer = setInterval(tick, 25); btn.textContent = 'Stop'; btn.setAttribute('aria-pressed', true);
      } catch (err) { btn.textContent = 'Audio unavailable'; }
    });
    seq.querySelector('.clear').addEventListener('click', () => { for (const b of grid.querySelectorAll('.step')) b.setAttribute('aria-pressed', false); });
  }
}
