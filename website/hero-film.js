(() => {
  const DURATION = 22.0;
  const VW = 1280;
  const VH = 720;

  const CHAPTERS = [
    { id: 0, start: 0.0,  end: 3.2,  label: '01 · Alt+D 唤醒' },
    { id: 1, start: 3.2,  end: 6.6,  label: '02 · 液态聚焦与微工具' },
    { id: 2, start: 6.6,  end: 10.0, label: '03 · 剪贴板与 F3 贴图' },
    { id: 3, start: 10.0, end: 13.0, label: '04 · 液态取色器' },
    { id: 4, start: 13.0, end: 16.6, label: '05 · 连点器与系统套件' },
    { id: 5, start: 16.6, end: 19.4, label: '06 · 多维热力图' },
    { id: 6, start: 19.4, end: 22.0, label: '07 · 2.38 MB 终场' }
  ];

  const clamp = (v, a, b) => Math.max(a, Math.min(b, v));
  const lerp = (a, b, t) => a + (b - a) * t;
  const invLerp = (a, b, v) => clamp((v - a) / (b - a), 0, 1);
  const easeOutExpo = t => (t >= 1 ? 1 : 1 - Math.pow(2, -10 * t));
  const easeOutCubic = t => 1 - Math.pow(1 - t, 3);
  const easeInOutCubic = t => (t < 0.5 ? 4 * t * t * t : 1 - Math.pow(-2 * t + 2, 3) / 2);
  const easeOutBack = t => {
    const c1 = 1.35, c3 = c1 + 1;
    return 1 + c3 * Math.pow(t - 1, 3) + c1 * Math.pow(t - 1, 2);
  };

  function rrect(ctx, x, y, w, h, r) {
    const rad = Math.min(r, w * 0.5, h * 0.5);
    ctx.beginPath();
    ctx.moveTo(x + rad, y);
    ctx.arcTo(x + w, y, x + w, y + h, rad);
    ctx.arcTo(x + w, y + h, x, y + h, rad);
    ctx.arcTo(x, y + h, x, y, rad);
    ctx.arcTo(x, y, x + w, y, rad);
    ctx.closePath();
  }

  class FoleyEngine {
    constructor() {
      this.ctx = null;
      this.muted = true;
      this.lastCue = -1;
    }
    setMuted(m) {
      this.muted = m;
      if (!m && !this.ctx) {
        const AC = window.AudioContext || window.webkitAudioContext;
        if (AC) this.ctx = new AC();
      }
      if (!m && this.ctx && this.ctx.state === 'suspended') this.ctx.resume();
    }
    trigger(t) {
      if (this.muted || !this.ctx) return;
      const cues = [
        { id: 1, at: 1.32, type: 'impact' },
        { id: 2, at: 3.30, type: 'glass' },
        { id: 3, at: 7.75, type: 'whoosh' },
        { id: 4, at: 11.70, type: 'snap' },
        { id: 5, at: 13.15, type: 'pulse' },
        { id: 6, at: 15.20, type: 'rapid' },
        { id: 7, at: 16.70, type: 'swell' },
        { id: 8, at: 19.50, type: 'finale' }
      ];
      if (t < 0.15) this.lastCue = -1;
      for (const c of cues) {
        if (t >= c.at && t < c.at + 0.14 && this.lastCue !== c.id) {
          this.lastCue = c.id;
          this.play(c.type);
        }
      }
    }
    play(type) {
      const now = this.ctx.currentTime;
      const playTone = (oscType, f0, f1, dur, peak, delay = 0) => {
        const osc = this.ctx.createOscillator();
        const gain = this.ctx.createGain();
        osc.type = oscType;
        osc.frequency.setValueAtTime(f0, now + delay);
        osc.frequency.exponentialRampToValueAtTime(Math.max(20, f1), now + delay + dur);
        gain.gain.setValueAtTime(0.001, now + delay);
        gain.gain.linearRampToValueAtTime(peak, now + delay + Math.min(0.03, dur * 0.25));
        gain.gain.exponentialRampToValueAtTime(0.0008, now + delay + dur);
        osc.connect(gain);
        gain.connect(this.ctx.destination);
        osc.start(now + delay);
        osc.stop(now + delay + dur + 0.03);
      };
      if (type === 'impact') {
        playTone('sine', 120, 34, 0.55, 0.28);
        playTone('triangle', 680, 140, 0.09, 0.16);
      } else if (type === 'glass') {
        playTone('sine', 528, 792, 0.36, 0.08);
        playTone('sine', 1056, 1320, 0.28, 0.04, 0.06);
      } else if (type === 'whoosh') {
        playTone('sine', 180, 520, 0.26, 0.12);
        playTone('triangle', 420, 880, 0.22, 0.06, 0.05);
      } else if (type === 'snap') {
        playTone('triangle', 920, 310, 0.08, 0.14);
        playTone('sine', 1320, 1760, 0.24, 0.07, 0.04);
      } else if (type === 'pulse') {
        playTone('sine', 140, 62, 0.24, 0.16);
      } else if (type === 'rapid') {
        for (let i = 0; i < 4; i++) playTone('triangle', 540 + i * 45, 220, 0.05, 0.09, i * 0.09);
      } else if (type === 'swell') {
        playTone('sine', 96, 192, 0.55, 0.12);
        playTone('sine', 288, 432, 0.55, 0.06, 0.05);
      } else {
        playTone('sine', 110, 55, 0.85, 0.22);
        playTone('sine', 220, 440, 0.85, 0.10, 0.05);
        playTone('sine', 330, 660, 0.90, 0.07, 0.12);
      }
    }
  }

  function createBackdrop() {
    const off = document.createElement('canvas');
    off.width = VW;
    off.height = VH;
    const c = off.getContext('2d');

    const sky = c.createLinearGradient(0, 0, VW * 0.9, VH);
    sky.addColorStop(0, '#04070e');
    sky.addColorStop(0.42, '#0a1428');
    sky.addColorStop(0.78, '#101d3a');
    sky.addColorStop(1, '#050811');
    c.fillStyle = sky;
    c.fillRect(0, 0, VW, VH);

    const glow1 = c.createRadialGradient(280, 140, 10, 280, 140, 660);
    glow1.addColorStop(0, 'rgba(56, 189, 248, 0.22)');
    glow1.addColorStop(0.5, 'rgba(37, 99, 235, 0.09)');
    glow1.addColorStop(1, 'rgba(0, 0, 0, 0)');
    c.fillStyle = glow1;
    c.fillRect(0, 0, VW, VH);

    const glow2 = c.createRadialGradient(1020, 520, 10, 1020, 520, 620);
    glow2.addColorStop(0, 'rgba(139, 92, 246, 0.20)');
    glow2.addColorStop(0.55, 'rgba(16, 185, 129, 0.07)');
    glow2.addColorStop(1, 'rgba(0, 0, 0, 0)');
    c.fillStyle = glow2;
    c.fillRect(0, 0, VW, VH);

    c.strokeStyle = 'rgba(148, 163, 184, 0.045)';
    c.lineWidth = 1;
    for (let x = 0; x <= VW; x += 80) {
      c.beginPath(); c.moveTo(x, 0); c.lineTo(x, VH); c.stroke();
    }
    for (let y = 0; y <= VH; y += 80) {
      c.beginPath(); c.moveTo(0, y); c.lineTo(VW, y); c.stroke();
    }
    return off;
  }

  function drawAnamorphicFlare(ctx, cx, cy, intensity, tint = '56, 189, 248') {
    if (intensity <= 0.01) return;
    ctx.save();
    ctx.globalCompositeOperation = 'screen';
    const streak = ctx.createLinearGradient(0, cy, VW, cy);
    streak.addColorStop(0, `rgba(${tint}, 0)`);
    streak.addColorStop(clamp(cx / VW - 0.28, 0, 1), `rgba(${tint}, ${(0.18 * intensity).toFixed(3)})`);
    streak.addColorStop(clamp(cx / VW, 0, 1), `rgba(255, 255, 255, ${(0.72 * intensity).toFixed(3)})`);
    streak.addColorStop(clamp(cx / VW + 0.28, 0, 1), `rgba(${tint}, ${(0.18 * intensity).toFixed(3)})`);
    streak.addColorStop(1, `rgba(${tint}, 0)`);
    ctx.fillStyle = streak;
    ctx.fillRect(0, cy - 2.4 * intensity, VW, 4.8 * intensity);

    const halo = ctx.createRadialGradient(cx, cy, 2, cx, cy, 340);
    halo.addColorStop(0, `rgba(255, 255, 255, ${(0.52 * intensity).toFixed(3)})`);
    halo.addColorStop(0.22, `rgba(${tint}, ${(0.28 * intensity).toFixed(3)})`);
    halo.addColorStop(1, `rgba(${tint}, 0)`);
    ctx.fillStyle = halo;
    ctx.fillRect(0, 0, VW, VH);
    ctx.restore();
  }

  function drawBokehField(ctx, t, alpha = 1) {
    ctx.save();
    ctx.globalCompositeOperation = 'screen';
    for (let i = 0; i < 16; i++) {
      const seed = i * 73.13;
      const x = ((Math.sin(seed) * 0.5 + 0.5) * VW + Math.sin(t * 0.45 + i) * 24 + VW) % VW;
      const y = ((Math.cos(seed * 1.7) * 0.5 + 0.5) * VH - t * (8 + (i % 5) * 4) + VH * 4) % VH;
      const r = (i % 4 === 0) ? 24 : 6;
      const a = ((i % 4 === 0) ? 0.09 : 0.26) * alpha * (0.65 + 0.35 * Math.sin(t * 2.1 + i));
      const col = i % 3 === 0 ? `rgba(56,189,248,${a.toFixed(3)})`
        : (i % 3 === 1 ? `rgba(167,139,250,${a.toFixed(3)})` : `rgba(255,255,255,${a.toFixed(3)})`);
      const g = ctx.createRadialGradient(x, y, 0, x, y, r);
      g.addColorStop(0, col);
      g.addColorStop(1, 'rgba(0,0,0,0)');
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(x, y, r, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.restore();
  }

  function drawLiquidGlassPanel(ctx, x, y, w, h, r, sweepProgress = -1, accent = '56, 189, 248') {
    ctx.save();
    ctx.shadowColor = 'rgba(0, 0, 0, 0.62)';
    ctx.shadowBlur = 42;
    ctx.shadowOffsetY = 20;
    rrect(ctx, x, y, w, h, r);
    const fill = ctx.createLinearGradient(x, y, x + w, y + h);
    fill.addColorStop(0, 'rgba(26, 36, 56, 0.84)');
    fill.addColorStop(0.5, 'rgba(15, 22, 36, 0.90)');
    fill.addColorStop(1, 'rgba(11, 16, 28, 0.94)');
    ctx.fillStyle = fill;
    ctx.fill();
    ctx.shadowColor = 'transparent';

    ctx.save();
    rrect(ctx, x, y, w, h, r);
    ctx.clip();

    const men = ctx.createLinearGradient(x, y, x, y + h * 0.42);
    men.addColorStop(0, 'rgba(255, 255, 255, 0.14)');
    men.addColorStop(1, 'rgba(255, 255, 255, 0)');
    ctx.fillStyle = men;
    ctx.fillRect(x, y, w, h * 0.42);

    if (sweepProgress >= 0 && sweepProgress <= 1) {
      const sx = lerp(x - w * 0.4, x + w * 1.4, sweepProgress);
      const beam = ctx.createLinearGradient(sx - w * 0.18, y, sx + w * 0.18, y + h);
      beam.addColorStop(0, 'rgba(255,255,255,0)');
      beam.addColorStop(0.5, 'rgba(255,255,255,0.22)');
      beam.addColorStop(1, 'rgba(255,255,255,0)');
      ctx.fillStyle = beam;
      ctx.fillRect(x, y, w, h);
    }
    ctx.restore();

    const rim = ctx.createLinearGradient(x, y, x + w, y + h);
    rim.addColorStop(0, 'rgba(255, 255, 255, 0.72)');
    rim.addColorStop(0.32, `rgba(${accent}, 0.58)`);
    rim.addColorStop(0.68, 'rgba(255, 255, 255, 0.14)');
    rim.addColorStop(1, 'rgba(167, 139, 250, 0.58)');
    rrect(ctx, x + 0.75, y + 0.75, w - 1.5, h - 1.5, r);
    ctx.strokeStyle = rim;
    ctx.lineWidth = 1.6;
    ctx.stroke();
    ctx.restore();
  }

  function drawCinemaOverlay(ctx, eyebrow, title, alpha, pos = 'bottom') {
    const vig = ctx.createRadialGradient(VW * 0.5, VH * 0.5, 360, VW * 0.5, VH * 0.5, 920);
    vig.addColorStop(0, 'rgba(0,0,0,0)');
    vig.addColorStop(1, 'rgba(2,4,9,0.56)');
    ctx.fillStyle = vig;
    ctx.fillRect(0, 0, VW, VH);

    const barH = 44;
    ctx.fillStyle = 'rgba(3, 5, 10, 0.90)';
    ctx.fillRect(0, 0, VW, barH);
    ctx.fillRect(0, VH - barH, VW, barH);

    if (alpha <= 0.01 || !title) return;
    ctx.save();
    ctx.globalAlpha = clamp(alpha, 0, 1);
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    const yBase = pos === 'top' ? 92 : 626;
    ctx.font = '700 13px "Segoe UI", sans-serif';
    ctx.fillStyle = '#38BDF8';
    ctx.fillText(eyebrow, VW * 0.5, yBase - 26);

    ctx.font = '700 29px "Microsoft YaHei UI", "Segoe UI", sans-serif';
    ctx.fillStyle = '#F8FAFC';
    ctx.shadowColor = 'rgba(0,0,0,0.82)';
    ctx.shadowBlur = 18;
    ctx.fillText(title, VW * 0.5, yBase + 4);
    ctx.restore();
  }

  function drawCutFlash(ctx, lt) {
    if (lt > 0.22) return;
    const a = (1 - lt / 0.22) * 0.22;
    ctx.save();
    ctx.fillStyle = `rgba(186, 230, 253, ${a.toFixed(3)})`;
    ctx.fillRect(0, 0, VW, VH);
    ctx.restore();
  }

  class HeroFilmPlayer {
    constructor(canvas, ui) {
      this.canvas = canvas;
      this.ctx = canvas.getContext('2d');
      this.ui = ui;
      this.foley = new FoleyEngine();
      this.t = 0;
      this.playing = true;
      this.lastTs = null;
      this.backdrop = createBackdrop();
      this.logoReady = false;
      this.logoImg = new Image();
      this.logoImg.onload = () => { this.logoReady = true; };
      this.logoImg.src = 'assets/logo.svg?v=2.0.0';

      this.resize();
      window.addEventListener('resize', () => this.resize());
      this.bindUi();
      requestAnimationFrame(ts => this.tick(ts));
    }

    resize() {
      const rect = this.canvas.getBoundingClientRect();
      const dpr = Math.min(window.devicePixelRatio || 1, 2);
      this.canvas.width = Math.max(640, Math.round(rect.width * dpr));
      this.canvas.height = Math.max(360, Math.round(rect.height * dpr));
    }

    bindUi() {
      const { playBtn, muteBtn, replayBtn, chapters } = this.ui;
      if (playBtn) {
        playBtn.addEventListener('click', () => {
          this.playing = !this.playing;
          playBtn.textContent = this.playing ? '暂停' : '播放';
        });
      }
      if (muteBtn) {
        muteBtn.addEventListener('click', () => {
          const nextMuted = !this.foley.muted;
          this.foley.setMuted(nextMuted);
          muteBtn.textContent = nextMuted ? '开启音效' : '静音';
        });
      }
      if (replayBtn) {
        replayBtn.addEventListener('click', () => {
          this.t = 0;
          this.playing = true;
          if (playBtn) playBtn.textContent = '暂停';
        });
      }
      chapters.forEach((btn, i) => {
        btn.addEventListener('click', () => {
          if (CHAPTERS[i]) {
            this.t = CHAPTERS[i].start + 0.01;
            this.playing = true;
            if (playBtn) playBtn.textContent = '暂停';
          }
        });
      });
    }

    tick(ts) {
      if (this.lastTs === null) this.lastTs = ts;
      const dt = Math.min(0.05, (ts - this.lastTs) / 1000);
      this.lastTs = ts;
      if (this.playing) {
        this.t = (this.t + dt) % DURATION;
        this.foley.trigger(this.t);
      }
      this.render(this.t);
      this.syncHud(this.t);
      requestAnimationFrame(n => this.tick(n));
    }

    syncHud(t) {
      const { progressBar, timecode, chapters } = this.ui;
      if (progressBar) progressBar.style.width = `${(t / DURATION) * 100}%`;
      if (timecode) timecode.textContent = `${t.toFixed(1)}s / ${DURATION.toFixed(1)}s`;
      const activeIdx = CHAPTERS.findIndex(c => t >= c.start && t < c.end);
      chapters.forEach((b, i) => b.classList.toggle('is-active', i === activeIdx));
    }

    // Draw the authentic official logo.svg inside a crisp specular hero aura
    drawOfficialLogo(ctx, cx, cy, size, sweep = -1) {
      ctx.save();
      const glow = ctx.createRadialGradient(cx, cy, size * 0.12, cx, cy, size * 0.95);
      glow.addColorStop(0, 'rgba(56, 189, 248, 0.36)');
      glow.addColorStop(0.5, 'rgba(139, 92, 246, 0.16)');
      glow.addColorStop(1, 'rgba(0, 0, 0, 0)');
      ctx.fillStyle = glow;
      ctx.beginPath();
      ctx.arc(cx, cy, size * 0.95, 0, Math.PI * 2);
      ctx.fill();

      const x = cx - size * 0.5, y = cy - size * 0.5;
      ctx.shadowColor = 'rgba(0, 0, 0, 0.65)';
      ctx.shadowBlur = 38;
      ctx.shadowOffsetY = 18;
      if (this.logoReady) {
        ctx.drawImage(this.logoImg, x, y, size, size);
      } else {
        drawLiquidGlassPanel(ctx, x, y, size, size, size * 0.24, sweep, '56, 189, 248');
      }
      ctx.shadowColor = 'transparent';

      // Specular sweep across the authentic logo
      if (sweep >= 0 && sweep <= 1) {
        ctx.save();
        rrect(ctx, x, y, size, size, size * 0.24);
        ctx.clip();
        const sx = lerp(x - size * 0.5, x + size * 1.5, sweep);
        const beam = ctx.createLinearGradient(sx - 34, y, sx + 34, y + size);
        beam.addColorStop(0, 'rgba(255,255,255,0)');
        beam.addColorStop(0.5, 'rgba(255,255,255,0.34)');
        beam.addColorStop(1, 'rgba(255,255,255,0)');
        ctx.fillStyle = beam;
        ctx.fillRect(x, y, size, size);
        ctx.restore();
      }
      ctx.restore();
    }

    render(t) {
      const ctx = this.ctx;
      const sx = this.canvas.width / VW;
      const sy = this.canvas.height / VH;
      ctx.setTransform(sx, 0, 0, sy, 0, 0);
      ctx.drawImage(this.backdrop, 0, 0, VW, VH);

      if (t < 3.2) {
        this.drawShot1Wake(ctx, t);
      } else if (t < 6.6) {
        this.drawShot2SpotlightDev(ctx, t - 3.2);
      } else if (t < 10.0) {
        this.drawShot3ClipPin(ctx, t - 6.6);
      } else if (t < 13.0) {
        this.drawShot4ColorPicker(ctx, t - 10.0);
      } else if (t < 16.6) {
        this.drawShot5PowerMontage(ctx, t - 13.0);
      } else if (t < 19.4) {
        this.drawShot6Heatmap(ctx, t - 16.6);
      } else {
        this.drawShot7Finale(ctx, t - 19.4);
      }
    }

    // SHOT 1: Volumetric Spotlight Beam + 3D Alt+D Keycap Impact + Shockwave
    drawShot1Wake(ctx, lt) {
      const dolly = lerp(1.0, 1.12, easeOutCubic(lt / 3.2));
      const press = easeOutExpo(invLerp(1.22, 1.44, lt));
      const impact = invLerp(1.30, 2.35, lt);
      const shake = (lt >= 1.30 && lt < 1.65) ? Math.sin(lt * 95) * (1 - (lt - 1.30) / 0.35) * 8 : 0;

      ctx.save();
      ctx.translate(VW * 0.5 + shake, VH * 0.5 + shake * 0.5);
      ctx.scale(dolly, dolly);
      ctx.translate(-VW * 0.5, -VH * 0.5);

      ctx.save();
      ctx.globalCompositeOperation = 'screen';
      const beam = ctx.createLinearGradient(160, 0, 820, 620);
      beam.addColorStop(0, 'rgba(56, 189, 248, 0.26)');
      beam.addColorStop(0.55, 'rgba(99, 102, 241, 0.10)');
      beam.addColorStop(1, 'rgba(0, 0, 0, 0)');
      ctx.beginPath();
      ctx.moveTo(64, 0); ctx.lineTo(540, 0); ctx.lineTo(1060, VH); ctx.lineTo(320, VH);
      ctx.closePath();
      ctx.fillStyle = beam;
      ctx.fill();
      ctx.restore();

      drawBokehField(ctx, lt, 0.9);

      if (impact > 0) {
        for (let i = 0; i < 2; i++) {
          const p = clamp(impact * 1.25 - i * 0.16, 0, 1);
          if (p <= 0) continue;
          const rad = lerp(64, 560, easeOutExpo(p));
          ctx.save();
          ctx.strokeStyle = i === 0
            ? `rgba(56, 189, 248, ${((1 - p) * 0.85).toFixed(3)})`
            : `rgba(167, 139, 250, ${((1 - p) * 0.55).toFixed(3)})`;
          ctx.lineWidth = lerp(5, 1, p);
          ctx.beginPath();
          ctx.arc(VW * 0.5, 330, rad, 0, Math.PI * 2);
          ctx.stroke();
          ctx.restore();
        }
      }

      const drawKey = (kx, ky, kw, kh, label, downAmt) => {
        const dy = downAmt * 10;
        const depth = Math.max(4, 16 - downAmt * 10);
        rrect(ctx, kx, ky + dy + depth, kw, kh, 18);
        ctx.fillStyle = '#070b14';
        ctx.fill();
        drawLiquidGlassPanel(ctx, kx, ky + dy, kw, kh, 18, invLerp(0.3, 1.3, lt), downAmt > 0.2 ? '56, 189, 248' : '148, 163, 184');
        ctx.font = '700 36px "Segoe UI", sans-serif';
        ctx.fillStyle = downAmt > 0.3 ? '#7DD3FC' : '#F8FAFC';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText(label, kx + kw * 0.5, ky + dy + kh * 0.5);
      };

      const kw = 172, kh = 136;
      const enter = easeOutBack(invLerp(0.12, 0.88, lt));
      const yOff = lerp(46, 0, enter);
      drawKey(VW * 0.5 - kw - 36, 260 + yOff, kw, kh, 'Alt', press);
      drawKey(VW * 0.5 + 36, 260 + yOff, kw, kh, 'D', press);

      ctx.font = '700 32px "Segoe UI", sans-serif';
      ctx.fillStyle = 'rgba(148, 163, 184, 0.85)';
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText('+', VW * 0.5, 328 + yOff);

      // Authentic official logo badge subtly floating above keycaps
      this.drawOfficialLogo(ctx, VW * 0.5, 152 + yOff * 0.4, 72, invLerp(0.2, 1.4, lt));
      ctx.restore();

      const flare = Math.sin(clamp(invLerp(1.26, 2.25, lt), 0, 1) * Math.PI);
      drawAnamorphicFlare(ctx, VW * 0.5, 330, flare * 1.15);

      const capAlpha = invLerp(0.25, 0.7, lt) * (1 - invLerp(2.75, 3.15, lt));
      drawCinemaOverlay(ctx, 'LIGHTLAUNCHPAD V2.0 · NATIVE C++17', '轻若无物 · 液态玻璃 2.0 与跨浏览器加密密码库', capAlpha, 'bottom');
    }

    // SHOT 2: Hero Close-Up Liquid Glass Spotlight + Offline Dev Micro-Tools
    drawShot2SpotlightDev(ctx, lt) {
      const zoom = lerp(0.95, 1.05, easeOutCubic(lt / 3.4));
      const panX = lerp(24, -18, easeInOutCubic(lt / 3.4));

      ctx.save();
      ctx.translate(VW * 0.5 + panX, VH * 0.5);
      ctx.scale(zoom, zoom);
      ctx.translate(-VW * 0.5, -VH * 0.5);

      drawBokehField(ctx, lt + 3.2, 0.7);

      const pw = 760, ph = 340;
      const px = (VW - pw) * 0.5, py = 148;
      const enter = easeOutBack(invLerp(0.0, 0.55, lt));
      ctx.globalAlpha = clamp(enter, 0, 1);

      drawLiquidGlassPanel(ctx, px, py, pw, ph, 24, invLerp(0.4, 2.8, lt), '56, 189, 248');

      const phase2 = lt >= 1.75;
      const fullQuery = phase2 ? '2048 mb to gb' : '=sha256 light';
      const typeT = phase2 ? invLerp(1.75, 2.35, lt) : invLerp(0.25, 1.05, lt);
      const shownQuery = fullQuery.slice(0, Math.max(1, Math.round(fullQuery.length * typeT)));

      ctx.font = '600 26px "Consolas", "Segoe UI", monospace';
      ctx.fillStyle = '#F8FAFC';
      ctx.textAlign = 'left';
      ctx.textBaseline = 'middle';
      ctx.fillText('⌕  ' + shownQuery + (Math.floor(lt * 4) % 2 === 0 ? '|' : ''), px + 28, py + 44);

      rrect(ctx, px + pw - 156, py + 26, 130, 34, 17);
      ctx.fillStyle = 'rgba(56, 189, 248, 0.22)';
      ctx.fill();
      ctx.font = '600 13px "Microsoft YaHei UI", sans-serif';
      ctx.fillStyle = '#7DD3FC';
      ctx.textAlign = 'center';
      ctx.fillText(phase2 ? '实时单位换算' : '离线开发微工具', px + pw - 91, py + 43);

      ctx.strokeStyle = 'rgba(255,255,255,0.10)';
      ctx.beginPath(); ctx.moveTo(px + 22, py + 80); ctx.lineTo(px + pw - 22, py + 80); ctx.stroke();

      const resAlpha = phase2 ? easeOutExpo(invLerp(2.15, 2.55, lt)) : easeOutExpo(invLerp(0.85, 1.25, lt));
      ctx.save();
      ctx.globalAlpha = resAlpha;
      rrect(ctx, px + 20, py + 96, pw - 40, 82, 14);
      ctx.fillStyle = 'rgba(56, 189, 248, 0.16)';
      ctx.fill();
      ctx.strokeStyle = 'rgba(125, 211, 252, 0.45)';
      ctx.lineWidth = 1.2;
      ctx.stroke();

      ctx.font = '700 22px "Consolas", monospace';
      ctx.fillStyle = '#FFFFFF';
      ctx.textAlign = 'left';
      ctx.fillText(phase2 ? '2 GB  (2,048 MB)' : '6f4b6612125fb3a0daecd2799dfd6c9c...', px + 38, py + 125);
      ctx.font = '500 14px "Microsoft YaHei UI", sans-serif';
      ctx.fillStyle = '#94A3B8';
      ctx.fillText(phase2 ? '回车复制纯数值 · 支持 °C/°F、px/rem、0b/0x、=ts' : 'Windows CNG 原生瞬算 · 回车复制 · 支持 =uuid / =b64 / =json', px + 38, py + 155);
      ctx.restore();

      const subRows = [
        { badge: 'WIN', col: '#8B5CF6', title: 'w code  ·  Visual Studio Code — LightLaunchpad', sub: '窗口瞬切 · 直达已打开窗口' },
        { badge: 'EV',  col: '#10B981', title: 'f 架构设计.pdf  ·  Everything 本地秒搜 < 3ms', sub: '零 DLL 依赖 · WM_COPYDATA 原生直连' }
      ];
      subRows.forEach((row, i) => {
        const ry = py + 194 + i * 64;
        rrect(ctx, px + 34, ry + 10, 48, 30, 8);
        ctx.fillStyle = row.col; ctx.fill();
        ctx.font = '700 12px "Segoe UI", sans-serif';
        ctx.fillStyle = '#FFF'; ctx.textAlign = 'center';
        ctx.fillText(row.badge, px + 58, ry + 25);

        ctx.textAlign = 'left';
        ctx.font = '600 16px "Microsoft YaHei UI", sans-serif';
        ctx.fillStyle = '#E2E8F0';
        ctx.fillText(row.title, px + 96, ry + 18);
        ctx.font = '400 13px "Microsoft YaHei UI", sans-serif';
        ctx.fillStyle = '#64748B';
        ctx.fillText(row.sub, px + 96, ry + 39);
      });

      ctx.restore();
      drawAnamorphicFlare(ctx, 920, 230, Math.sin(invLerp(0.4, 2.4, lt) * Math.PI) * 0.55);
      drawCutFlash(ctx, lt);
      drawCinemaOverlay(ctx, '02 · LIQUID GLASS SPOTLIGHT & DEV MICRO-TOOLS', '离线开发微工具 · 单位换算 · 窗口瞬切', invLerp(0.15, 0.55, lt) * (1 - invLerp(3.0, 3.35, lt)), 'bottom');
    }

    // SHOT 3: Zero-Overlap Side-by-Side Alt+V Clipboard -> F3 Detached Floating Pin
    drawShot3ClipPin(ctx, lt) {
      const detach = easeOutExpo(invLerp(0.85, 1.85, lt));
      const zoomScale = lerp(0.96, 1.12, easeInOutCubic(invLerp(1.85, 3.1, lt)));

      ctx.save();
      drawBokehField(ctx, lt + 6.6, 0.65);

      // Left stage (strictly x: 96..576, zero overlap with right stage!)
      const cw = 480, ch = 396;
      const cx = lerp(400, 96, detach);
      const cy = 124;
      drawLiquidGlassPanel(ctx, cx, cy, cw, ch, 20, invLerp(0.1, 1.3, lt), '139, 92, 246');

      ctx.font = '700 16px "Microsoft YaHei UI", sans-serif';
      ctx.fillStyle = '#F8FAFC'; ctx.textAlign = 'left'; ctx.textBaseline = 'middle';
      ctx.fillText('⌕  Alt+V 液态玻璃剪贴板', cx + 22, cy + 34);

      const cards = [
        { tag: 'IMG',  col: '#8B5CF6', title: '设计稿_v14.png · 1920×1080', meta: 'WIC 压缩 · 支持 OCR & F3 贴图', active: true },
        { tag: '#3B8', col: '#3B82F6', title: '#3B82F6 · 实时色块卡片', meta: 'Figma · 刚刚', active: false },
        { tag: 'URL',  col: '#0EA5E9', title: 'lightlaunchpad.thomasthzh.top', meta: 'Chrome · 2 分钟前 · ★ 已置顶', active: false }
      ];
      cards.forEach((c, i) => {
        const ry = cy + 66 + i * 102;
        rrect(ctx, cx + 18, ry, cw - 36, 86, 12);
        ctx.fillStyle = c.active ? 'rgba(139, 92, 246, 0.24)' : 'rgba(255, 255, 255, 0.045)';
        ctx.fill();
        ctx.strokeStyle = c.active ? 'rgba(196, 181, 253, 0.65)' : 'rgba(255,255,255,0.08)';
        ctx.lineWidth = 1.2; ctx.stroke();

        rrect(ctx, cx + 30, ry + 20, 52, 46, 10);
        ctx.fillStyle = c.col; ctx.fill();
        ctx.font = '700 13px "Segoe UI", sans-serif';
        ctx.fillStyle = '#FFF'; ctx.textAlign = 'center';
        ctx.fillText(c.tag, cx + 56, ry + 43);

        ctx.save();
        ctx.beginPath();
        ctx.rect(cx + 94, ry + 8, c.active ? (cw - 232) : (cw - 122), 70);
        ctx.clip();
        ctx.textAlign = 'left';
        ctx.font = '600 15px "Microsoft YaHei UI", sans-serif';
        ctx.fillStyle = '#F8FAFC';
        ctx.fillText(c.title, cx + 94, ry + 32);
        ctx.font = '400 12px "Microsoft YaHei UI", sans-serif';
        ctx.fillStyle = '#94A3B8';
        ctx.fillText(c.meta, cx + 94, ry + 56);
        ctx.restore();

        if (c.active) {
          rrect(ctx, cx + cw - 126, ry + 27, 48, 32, 8);
          ctx.fillStyle = 'rgba(139, 92, 246, 0.45)'; ctx.fill();
          ctx.fillStyle = '#EDE9FE'; ctx.textAlign = 'center';
          ctx.font = '700 12px "Microsoft YaHei UI", sans-serif';
          ctx.fillText('贴图', cx + cw - 102, ry + 43);

          rrect(ctx, cx + cw - 72, ry + 27, 44, 32, 8);
          ctx.fillStyle = 'rgba(16, 185, 129, 0.34)'; ctx.fill();
          ctx.fillStyle = '#6EE7B7';
          ctx.fillText('OCR', cx + cw - 50, ry + 43);
        }
      });

      // Right stage: F3 Detached Topmost Pin Window (strictly x >= 632, never overlaps left panel!)
      if (detach > 0.02) {
        const pinW = 450 * zoomScale;
        const pinH = 290 * zoomScale;
        const targetCx = 918;
        const targetCy = 322;
        const fx = lerp(cx + cw + 40, targetCx - pinW * 0.5, detach);
        const fy = targetCy - pinH * 0.5;

        // Luminous motion link arrow between clipboard & pinned image
        ctx.save();
        ctx.globalAlpha = detach * 0.75;
        ctx.strokeStyle = '#A78BFA';
        ctx.lineWidth = 2;
        ctx.setLineDash([6, 6]);
        ctx.beginPath();
        ctx.moveTo(cx + cw + 6, cy + 110);
        ctx.lineTo(fx - 10, targetCy - 40);
        ctx.stroke();
        ctx.restore();

        ctx.save();
        ctx.globalAlpha = clamp(detach * 1.25, 0, 1);
        drawLiquidGlassPanel(ctx, fx, fy, pinW, pinH, 16, invLerp(1.6, 3.0, lt), '56, 189, 248');

        const artGrad = ctx.createLinearGradient(fx + 10, fy + 10, fx + pinW - 10, fy + pinH - 10);
        artGrad.addColorStop(0, '#0f294a');
        artGrad.addColorStop(0.5, '#1e1b4b');
        artGrad.addColorStop(1, '#064e3b');
        rrect(ctx, fx + 10, fy + 10, pinW - 20, pinH - 20, 10);
        ctx.fillStyle = artGrad; ctx.fill();

        // Crisp mini UI wireframe preview inside pinned screenshot
        rrect(ctx, fx + 28, fy + 28, pinW - 56, 34, 8);
        ctx.fillStyle = 'rgba(255,255,255,0.09)'; ctx.fill();
        ctx.fillStyle = '#38BDF8';
        ctx.beginPath(); ctx.arc(fx + 48, fy + 45, 6, 0, Math.PI * 2); ctx.fill();
        ctx.fillStyle = '#A78BFA';
        ctx.beginPath(); ctx.arc(fx + 68, fy + 45, 6, 0, Math.PI * 2); ctx.fill();
        ctx.fillStyle = '#10B981';
        ctx.beginPath(); ctx.arc(fx + 88, fy + 45, 6, 0, Math.PI * 2); ctx.fill();

        rrect(ctx, fx + 28, fy + 76, (pinW - 72) * 0.52, pinH - 134, 10);
        ctx.fillStyle = 'rgba(56, 189, 248, 0.22)'; ctx.fill();
        rrect(ctx, fx + 44 + (pinW - 72) * 0.52, fy + 76, (pinW - 72) * 0.48, pinH - 134, 10);
        ctx.fillStyle = 'rgba(167, 139, 250, 0.22)'; ctx.fill();

        const pct = Math.round(zoomScale * 100);
        rrect(ctx, fx + pinW - 206, fy + pinH - 40, 190, 26, 13);
        ctx.fillStyle = 'rgba(8, 12, 20, 0.86)'; ctx.fill();
        ctx.font = '600 12px "Microsoft YaHei UI", sans-serif';
        ctx.fillStyle = '#E2E8F0'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
        ctx.fillText(`${pct}% · F3 置顶贴图 · Esc关闭`, fx + pinW - 111, fy + pinH - 27);
        ctx.restore();
      }

      ctx.restore();
      drawAnamorphicFlare(ctx, 918, 322, Math.sin(invLerp(0.95, 2.0, lt) * Math.PI) * 0.85, '167, 139, 250');
      drawCutFlash(ctx, lt);
      drawCinemaOverlay(ctx, '03 · LIQUID CLIPBOARD & F3 PIN-TO-SCREEN', 'Alt+V 液态剪贴板 · 离线 OCR · F3 一键屏幕贴图', invLerp(0.15, 0.5, lt) * (1 - invLerp(3.0, 3.35, lt)), 'bottom');
    }

    // SHOT 4: Macro Close-Up Liquid Glass Screen Color Picker (>color)
    drawShot4ColorPicker(ctx, lt) {
      const zoom = lerp(1.0, 1.09, easeOutCubic(lt / 3.0));
      ctx.save();
      ctx.translate(VW * 0.5, VH * 0.5);
      ctx.scale(zoom, zoom);
      ctx.translate(-VW * 0.5, -VH * 0.5);

      const swatches = ['#0F172A', '#1E3A8A', '#2563EB', '#3B82F6', '#06B6D4', '#10B981', '#8B5CF6', '#EC4899'];
      const swW = VW / swatches.length;
      swatches.forEach((hex, i) => {
        ctx.fillStyle = hex;
        ctx.globalAlpha = 0.28;
        ctx.fillRect(i * swW, 110, swW + 1, 470);
      });
      ctx.globalAlpha = 1;

      const moveT = easeInOutCubic(invLerp(0.1, 1.65, lt));
      const mx = lerp(310, 640, moveT);
      const my = lerp(360, 290, moveT) + Math.sin(moveT * Math.PI) * -42;
      const snapped = lt >= 1.68;

      const lensR = 132;
      const grid = 9;
      const cell = (lensR * 2) / grid;

      ctx.save();
      ctx.shadowColor = 'rgba(0,0,0,0.72)';
      ctx.shadowBlur = 42;
      ctx.beginPath(); ctx.arc(mx, my, lensR, 0, Math.PI * 2);
      ctx.fillStyle = '#0b1020'; ctx.fill();
      ctx.shadowColor = 'transparent';

      ctx.beginPath(); ctx.arc(mx, my, lensR, 0, Math.PI * 2);
      ctx.clip();
      for (let dy = 0; dy < grid; dy++) {
        for (let dx = 0; dx < grid; dx++) {
          const idx = clamp(Math.floor(((mx + (dx - 4) * 28) / VW) * swatches.length), 0, swatches.length - 1);
          ctx.fillStyle = (dx === 4 && dy === 4) ? '#3B82F6' : swatches[idx];
          ctx.fillRect(mx - lensR + dx * cell, my - lensR + dy * cell, cell, cell);
        }
      }
      ctx.strokeStyle = 'rgba(255,255,255,0.16)';
      ctx.lineWidth = 1;
      for (let i = 1; i < grid; i++) {
        ctx.beginPath(); ctx.moveTo(mx - lensR + i * cell, my - lensR); ctx.lineTo(mx - lensR + i * cell, my + lensR); ctx.stroke();
        ctx.beginPath(); ctx.moveTo(mx - lensR, my - lensR + i * cell); ctx.lineTo(mx + lensR, my - lensR + i * cell); ctx.stroke();
      }
      ctx.strokeStyle = '#FFFFFF';
      ctx.lineWidth = 2.6;
      ctx.strokeRect(mx - cell * 0.5, my - cell * 0.5, cell, cell);
      ctx.restore();

      ctx.strokeStyle = snapped ? '#7DD3FC' : 'rgba(255,255,255,0.88)';
      ctx.lineWidth = snapped ? 4.5 : 3;
      ctx.beginPath(); ctx.arc(mx, my, lensR, 0, Math.PI * 2); ctx.stroke();

      const pillW = 286, pillH = 44;
      const pillX = mx - pillW * 0.5, pillY = my + lensR + 18;
      drawLiquidGlassPanel(ctx, pillX, pillY, pillW, pillH, 22, snapped ? invLerp(1.68, 2.5, lt) : -1, '56, 189, 248');

      ctx.fillStyle = '#3B82F6';
      ctx.beginPath(); ctx.arc(pillX + 24, pillY + pillH * 0.5, 11, 0, Math.PI * 2); ctx.fill();
      ctx.strokeStyle = '#FFF'; ctx.lineWidth = 1.5; ctx.stroke();

      ctx.font = '700 17px "Consolas", monospace';
      ctx.fillStyle = '#F8FAFC'; ctx.textAlign = 'left'; ctx.textBaseline = 'middle';
      ctx.fillText(snapped ? '#3B82F6  ✓ 已复制' : '#3B82F6  59,130,246', pillX + 46, pillY + pillH * 0.5);

      ctx.restore();
      if (snapped) {
        drawAnamorphicFlare(ctx, 640, 290, Math.sin(invLerp(1.68, 2.5, lt) * Math.PI) * 0.95);
      }
      drawCutFlash(ctx, lt);
      drawCinemaOverlay(ctx, '04 · LIQUID GLASS COLOR PICKER (>color)', '11×11 像素微距放大镜 · 一键吸色直入剪贴板', invLerp(0.15, 0.5, lt) * (1 - invLerp(2.65, 2.95, lt)), 'bottom');
    }

    // SHOT 5: High-Energy 4-Card Montage (Window Snap, Keep Awake, DDC/CI Brightness, Ctrl+Alt+D Auto Clicker)
    drawShot5PowerMontage(ctx, lt) {
      ctx.save();
      drawBokehField(ctx, lt + 13.0, 0.55);

      const gap = 22;
      const gw = 500, gh = 186;
      const gx0 = (VW - (gw * 2 + gap)) * 0.5;
      const gy0 = 132;

      const cards = [
        { x: gx0,            y: gy0,            delay: 0.0, accent: '56, 189, 248',  cmd: '>left / >right / >top', title: '极速窗口分屏与置顶',   sub: '跨屏移窗 · >alpha 80 透明' },
        { x: gx0 + gw + gap, y: gy0,            delay: 0.3, accent: '245, 158, 11',  cmd: '>awake 60',             title: '咖啡因防休眠模式',     sub: '定时防息屏锁屏 · 0 常驻开销' },
        { x: gx0,            y: gy0 + gh + gap, delay: 0.6, accent: '167, 139, 250', cmd: '>bright 75',            title: '外接屏 DDC/CI 亮度',   sub: '直控显示器硬件亮度 · 免按OSD' },
        { x: gx0 + gw + gap, y: gy0 + gh + gap, delay: 0.9, accent: '16, 185, 129',  cmd: 'Ctrl+Alt+D · >click',   title: '原生高频鼠标连点器',   sub: '10–5000ms · 顶部穿透防误触胶囊' }
      ];

      cards.forEach((c, idx) => {
        const p = easeOutBack(invLerp(c.delay, c.delay + 0.55, lt));
        if (p <= 0.01) return;
        ctx.save();
        ctx.translate(c.x + gw * 0.5, c.y + gh * 0.5);
        ctx.scale(lerp(0.88, 1.0, p), lerp(0.88, 1.0, p));
        ctx.translate(-(c.x + gw * 0.5), -(c.y + gh * 0.5));
        ctx.globalAlpha = clamp(p, 0, 1);

        drawLiquidGlassPanel(ctx, c.x, c.y, gw, gh, 18, invLerp(c.delay + 0.2, c.delay + 1.4, lt), c.accent);

        rrect(ctx, c.x + 24, c.y + 24, 210, 30, 15);
        ctx.fillStyle = `rgba(${c.accent}, 0.22)`; ctx.fill();
        ctx.font = '700 13px "Consolas", monospace';
        ctx.fillStyle = `rgb(${c.accent})`; ctx.textAlign = 'left'; ctx.textBaseline = 'middle';
        ctx.fillText(c.cmd, c.x + 36, c.y + 39);

        ctx.font = '700 22px "Microsoft YaHei UI", sans-serif';
        ctx.fillStyle = '#F8FAFC';
        ctx.fillText(c.title, c.x + 24, c.y + 88);

        ctx.font = '400 14px "Microsoft YaHei UI", sans-serif';
        ctx.fillStyle = '#94A3B8';
        ctx.fillText(c.sub, c.x + 24, c.y + 124);

        const vx = c.x + gw - 74, vy = c.y + gh * 0.54;
        if (idx === 0) {
          rrect(ctx, vx - 40, vy - 26, 36, 52, 6);
          ctx.fillStyle = 'rgba(56, 189, 248, 0.35)'; ctx.fill();
          rrect(ctx, vx + 2, vy - 26, 36, 52, 6);
          ctx.strokeStyle = 'rgba(56, 189, 248, 0.78)'; ctx.lineWidth = 1.8; ctx.stroke();
        } else if (idx === 1) {
          ctx.strokeStyle = '#F59E0B'; ctx.lineWidth = 3.2;
          ctx.beginPath(); ctx.arc(vx, vy, 26, -Math.PI * 0.5, -Math.PI * 0.5 + Math.PI * 1.65); ctx.stroke();
          ctx.font = '700 13px "Segoe UI", sans-serif';
          ctx.fillStyle = '#FDE68A'; ctx.textAlign = 'center';
          ctx.fillText('60m', vx, vy);
        } else if (idx === 2) {
          const fillW = lerp(20, 74, easeInOutCubic(invLerp(0.8, 2.6, lt)));
          rrect(ctx, vx - 42, vy - 8, 84, 16, 8);
          ctx.fillStyle = 'rgba(255,255,255,0.12)'; ctx.fill();
          rrect(ctx, vx - 42, vy - 8, fillW, 16, 8);
          ctx.fillStyle = '#A78BFA'; ctx.fill();
        } else if (idx === 3) {
          const beat = (lt * 4.2) % 1;
          ctx.strokeStyle = `rgba(16, 185, 129, ${(1 - beat).toFixed(2)})`;
          ctx.lineWidth = 2.6;
          ctx.beginPath(); ctx.arc(vx, vy, lerp(8, 36, beat), 0, Math.PI * 2); ctx.stroke();
          ctx.fillStyle = '#10B981';
          ctx.beginPath(); ctx.arc(vx, vy, 8, 0, Math.PI * 2); ctx.fill();
        }
        ctx.restore();
      });

      if (lt > 1.35) {
        const hp = easeOutExpo(invLerp(1.35, 1.85, lt));
        const hw = 370, hh = 36;
        const hx = (VW - hw) * 0.5, hy = lerp(-40, 68, hp);
        rrect(ctx, hx, hy, hw, hh, 18);
        ctx.fillStyle = 'rgba(12, 18, 28, 0.94)'; ctx.fill();
        ctx.strokeStyle = '#34D399'; ctx.lineWidth = 1.4; ctx.stroke();
        ctx.fillStyle = '#10B981';
        ctx.beginPath(); ctx.arc(hx + 20, hy + hh * 0.5, 5, 0, Math.PI * 2); ctx.fill();
        ctx.font = '600 13px "Microsoft YaHei UI", sans-serif';
        ctx.fillStyle = '#ECFDF5'; ctx.textAlign = 'left'; ctx.textBaseline = 'middle';
        ctx.fillText('连点中 · 左键 · 100ms (10/s) · Ctrl+Alt+D 停', hx + 34, hy + hh * 0.5);
      }

      ctx.restore();
      drawCutFlash(ctx, lt);
      drawCinemaOverlay(ctx, '05 · ALL-IN-ONE NATIVE POWER SUITE', '连点器 · 分屏置顶 · 咖啡因防休眠 · 硬件亮度直控', invLerp(0.15, 0.5, lt) * (1 - invLerp(3.2, 3.55, lt)), 'bottom');
    }

    // SHOT 6: Multi-Dimensional Keyboard Heatmap + 64x36 Screen Spatial Click Nebula
    drawShot6Heatmap(ctx, lt) {
      const zoom = lerp(0.96, 1.03, easeOutCubic(lt / 2.8));
      ctx.save();
      ctx.translate(VW * 0.5, VH * 0.5);
      ctx.scale(zoom, zoom);
      ctx.translate(-VW * 0.5, -VH * 0.5);

      const cw = 1020, ch = 416;
      const cx = (VW - cw) * 0.5, cy = 114;
      drawLiquidGlassPanel(ctx, cx, cy, cw, ch, 22, invLerp(0.2, 1.6, lt), '16, 185, 129');

      const prog = easeOutExpo(invLerp(0.05, 1.4, lt));
      const kpis = [
        { k: '今日敲击', v: Math.round(lerp(4200, 12860, prog)).toLocaleString(), c: '#38BDF8' },
        { k: '峰值 KPM', v: `${Math.round(lerp(64, 148, prog))}/min`, c: '#10B981' },
        { k: '鼠标行程', v: `${lerp(48.0, 118.4, prog).toFixed(1)} m`, c: '#A855F7' },
        { k: '快捷键效率', v: `${Math.round(lerp(120, 468, prog))} 次`, c: '#F59E0B' }
      ];
      const kw = (cw - 76) / 4;
      kpis.forEach((m, i) => {
        const kx = cx + 22 + i * (kw + 10);
        rrect(ctx, kx, cy + 20, kw, 70, 12);
        ctx.fillStyle = 'rgba(255,255,255,0.045)'; ctx.fill();
        rrect(ctx, kx + 14, cy + 30, 26, 3.5, 2);
        ctx.fillStyle = m.c; ctx.fill();
        ctx.font = '500 13px "Microsoft YaHei UI", sans-serif';
        ctx.fillStyle = '#94A3B8'; ctx.textAlign = 'left'; ctx.textBaseline = 'middle';
        ctx.fillText(m.k, kx + 14, cy + 48);
        ctx.font = '700 22px "Segoe UI", sans-serif';
        ctx.fillStyle = '#F8FAFC';
        ctx.fillText(m.v, kx + 14, cy + 72);
      });

      const kbX = cx + 22, kbY = cy + 108, kbW = 580, kbH = ch - 130;
      const rows = [
        ['1','2','3','4','5','6','7','8','9','0','Bksp'],
        ['Q','W','E','R','T','Y','U','I','O','P'],
        ['A','S','D','F','G','H','J','K','L','Enter'],
        ['Shift','Z','X','C','V','B','N','M','Ctrl'],
        ['Alt','Space','Alt']
      ];
      const hot = new Set(['E','A','S','D','C','V','Space','Enter','Bksp','Shift','Ctrl']);
      const rh = (kbH - 24) / 5;
      rows.forEach((row, r) => {
        const uw = (kbW - (row.length - 1) * 6) / row.length;
        row.forEach((k, c) => {
          const kx = kbX + c * (uw + 6), ky = kbY + r * (rh + 6);
          const pulse = Math.sin(lt * 3.2 + r * 0.8 + c * 0.5) * 0.5 + 0.5;
          rrect(ctx, kx, ky, uw, rh, 6);
          ctx.fillStyle = k === 'Space' ? 'rgba(239, 68, 68, 0.90)'
            : hot.has(k) ? (pulse > 0.5 ? 'rgba(245, 158, 11, 0.88)' : 'rgba(234, 88, 12, 0.86)')
            : ((r + c) % 3 === 0 ? 'rgba(14, 165, 233, 0.55)' : 'rgba(255,255,255,0.08)');
          ctx.fill();
          ctx.font = '600 12px "Segoe UI", sans-serif';
          ctx.fillStyle = '#F8FAFC'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
          ctx.fillText(k, kx + uw * 0.5, ky + rh * 0.5);
        });
      });

      const sx = kbX + kbW + 20, sy = kbY, sw = cw - kbW - 64, sh = kbH;
      rrect(ctx, sx, sy, sw, sh, 12);
      ctx.fillStyle = 'rgba(6, 10, 18, 0.76)'; ctx.fill();
      ctx.strokeStyle = 'rgba(255,255,255,0.09)'; ctx.lineWidth = 1; ctx.stroke();

      const spots = [
        { fx: 0.25, fy: 0.30, r: 0.32, col: 'rgba(239, 68, 68, 0.78)' },
        { fx: 0.52, fy: 0.52, r: 0.38, col: 'rgba(245, 158, 11, 0.75)' },
        { fx: 0.78, fy: 0.26, r: 0.26, col: 'rgba(56, 189, 248, 0.72)' },
        { fx: 0.68, fy: 0.78, r: 0.28, col: 'rgba(16, 185, 129, 0.68)' }
      ];
      ctx.save();
      rrect(ctx, sx, sy, sw, sh, 12); ctx.clip();
      ctx.globalCompositeOperation = 'screen';
      spots.forEach((sp, i) => {
        const pulse = 0.85 + 0.15 * Math.sin(lt * 2.8 + i);
        const px = sx + sp.fx * sw, py = sy + sp.fy * sh, rad = sp.r * sw * pulse;
        const g = ctx.createRadialGradient(px, py, 2, px, py, rad);
        g.addColorStop(0, sp.col);
        g.addColorStop(1, 'rgba(0,0,0,0)');
        ctx.fillStyle = g;
        ctx.fillRect(sx, sy, sw, sh);
      });
      ctx.restore();
      ctx.font = '600 13px "Microsoft YaHei UI", sans-serif';
      ctx.fillStyle = '#CBD5E1'; ctx.textAlign = 'left'; ctx.textBaseline = 'middle';
      ctx.fillText('64×36 屏幕点击空间热力图 · 一键导出海报', sx + 14, sy + sh - 18);

      ctx.restore();
      drawCutFlash(ctx, lt);
      drawCinemaOverlay(ctx, '06 · MULTI-DIMENSIONAL LOCAL PRIVACY TELEMETRY', '多维键鼠热力图 · 空间点击星云 · 100% 本地零上传', invLerp(0.15, 0.45, lt) * (1 - invLerp(2.45, 2.75, lt)), 'bottom');
    }

    // SHOT 7: 2.38 MB Hero Slam + Authentic Official Logo Convergence
    drawShot7Finale(ctx, lt) {
      const bg = ctx.createRadialGradient(VW * 0.5, VH * 0.45, 10, VW * 0.5, VH * 0.45, 760);
      bg.addColorStop(0, '#132242');
      bg.addColorStop(0.55, '#070c17');
      bg.addColorStop(1, '#03050a');
      ctx.fillStyle = bg;
      ctx.fillRect(0, 0, VW, VH);
      drawBokehField(ctx, lt + 19.4, 0.85);

      if (lt < 1.15) {
        const slam = easeOutExpo(invLerp(0.0, 0.45, lt));
        const fadeOut = 1 - invLerp(0.88, 1.15, lt);
        ctx.save();
        ctx.globalAlpha = clamp(slam * fadeOut, 0, 1);
        ctx.translate(VW * 0.5, VH * 0.46);
        ctx.scale(lerp(1.42, 1.0, slam), lerp(1.42, 1.0, slam));
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.font = '800 122px "Segoe UI", sans-serif';
        const tg = ctx.createLinearGradient(0, -64, 0, 64);
        tg.addColorStop(0, '#FFFFFF');
        tg.addColorStop(1, '#38BDF8');
        ctx.fillStyle = tg;
        ctx.fillText('2.38 MB', 0, -14);

        ctx.font = '600 22px "Microsoft YaHei UI", sans-serif';
        ctx.fillStyle = '#94A3B8';
        ctx.fillText('全套液态玻璃与 10+ 效率神器 · 单文件原生 C++ · 零依赖', 0, 74);
        ctx.restore();

        drawAnamorphicFlare(ctx, VW * 0.5, 326, Math.sin(invLerp(0.0, 0.9, lt) * Math.PI) * 1.25);
      } else {
        const bt = lt - 1.15;
        const enter = easeOutExpo(invLerp(0.0, 0.65, bt));
        const size = lerp(144, 192, enter);
        this.drawOfficialLogo(ctx, VW * 0.5, 278, size, invLerp(0.25, 1.25, bt));

        ctx.save();
        ctx.globalAlpha = easeOutExpo(invLerp(0.2, 0.8, bt));
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.font = '800 58px "Segoe UI", "Microsoft YaHei UI", sans-serif';
        ctx.fillStyle = '#FFFFFF';
        ctx.fillText('LightLaunchpad', VW * 0.5, 456);

        ctx.font = '500 21px "Microsoft YaHei UI", sans-serif';
        ctx.fillStyle = '#94A3B8';
        ctx.fillText('Windows 原生液态玻璃启动台 · 单文件 2.38 MB · V2.0', VW * 0.5, 514);
        ctx.restore();
        drawAnamorphicFlare(ctx, VW * 0.5, 278, Math.sin(invLerp(0.0, 1.2, bt) * Math.PI) * 0.85);
      }

      drawCutFlash(ctx, lt);
      drawCinemaOverlay(ctx, '', '', 0);
    }
  }

  window.addEventListener('DOMContentLoaded', () => {
    const canvas = document.getElementById('hero-film-canvas');
    if (!canvas) return;
    new HeroFilmPlayer(canvas, {
      playBtn: document.getElementById('film-play'),
      muteBtn: document.getElementById('film-mute'),
      replayBtn: document.getElementById('film-replay'),
      progressBar: document.getElementById('film-progress-fill'),
      timecode: document.getElementById('film-timecode'),
      chapters: Array.from(document.querySelectorAll('.film-chapter'))
    });
  });
})();
