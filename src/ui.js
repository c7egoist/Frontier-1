import { SPECIES } from './species.js';

/* Builds the library cards, info panel, controls and hover tip.
   Returns a small API the app drives each frame. */

export function initUI(handlers) {
  const cardsEl = document.getElementById('cards');
  const infoEl = document.getElementById('info');
  const tipEl = document.getElementById('tip');
  const hintEl = document.getElementById('hint');

  /* ------------------------- species cards ------------------------ */
  const cardMap = new Map();
  for (const sp of SPECIES) {
    const el = document.createElement('div');
    el.className = 'card';
    el.dataset.id = sp.id;
    const primaryTag = sp.tags[0];
    const tagClass =
      primaryTag === 'school' ? 'school' : primaryTag === 'solitary' ? 'solitary' : '';
    el.innerHTML = `
      <img class="thumb" src="${sp.ref}" alt="${sp.name}" loading="lazy" />
      <div class="meta">
        <div class="n">${sp.name}</div>
        <div class="s">${sp.sci}</div>
        <div class="tags">
          <span class="tag ${tagClass}">${primaryTag}</span>
          <span class="tag count">×${sp.count}</span>
        </div>
      </div>`;
    el.addEventListener('click', () => handlers.onSelect(sp.id));
    cardsEl.appendChild(el);
    cardMap.set(sp.id, el);
  }

  /* --------------------------- labels ----------------------------- */
  const labelBox = document.createElement('div');
  labelBox.id = 'labels';
  Object.assign(labelBox.style, {
    position: 'fixed',
    inset: '0',
    pointerEvents: 'none',
    zIndex: '14',
  });
  document.body.appendChild(labelBox);
  const labelEls = new Map();
  for (const sp of SPECIES) {
    const l = document.createElement('div');
    Object.assign(l.style, {
      position: 'absolute',
      transform: 'translate(-50%, -130%)',
      padding: '4px 10px',
      borderRadius: '999px',
      fontSize: '0.66rem',
      letterSpacing: '0.08em',
      whiteSpace: 'nowrap',
      background: 'rgba(4,18,30,0.78)',
      border: '1px solid rgba(120,220,255,0.35)',
      color: '#bfeaff',
      opacity: '0',
      transition: 'opacity .2s',
      textTransform: 'uppercase',
      fontWeight: '650',
    });
    l.textContent = sp.name;
    labelBox.appendChild(l);
    labelEls.set(sp.id, l);
  }

  /* --------------------------- controls --------------------------- */
  const btnPlay = document.getElementById('btnPlay');
  const playLabel = document.getElementById('playLabel');
  const btnBehavior = document.getElementById('btnBehavior');
  const btnLabels = document.getElementById('btnLabels');
  const btnOverview = document.getElementById('btnOverview');
  const rng = document.getElementById('rngSpeed');
  const speedVal = document.getElementById('speedVal');

  const setRangeFill = () => {
    const p = ((rng.value - rng.min) / (rng.max - rng.min)) * 100;
    rng.style.setProperty('--fill', `${p}%`);
  };
  setRangeFill();

  let playing = true;
  btnPlay.addEventListener('click', () => {
    playing = !playing;
    btnPlay.classList.toggle('on', playing);
    btnPlay.querySelector('.ico').textContent = playing ? '⏸' : '▶';
    playLabel.textContent = playing ? 'Pause sim' : 'Resume sim';
    handlers.onPause(!playing);
  });

  let behavior = true;
  btnBehavior.addEventListener('click', () => {
    behavior = !behavior;
    btnBehavior.classList.toggle('on', behavior);
    handlers.onBehavior(behavior);
  });

  let labels = false;
  btnLabels.addEventListener('click', () => {
    labels = !labels;
    btnLabels.classList.toggle('on', labels);
    handlers.onLabels(labels);
  });

  btnOverview.addEventListener('click', () => handlers.onOverview());

  rng.addEventListener('input', () => {
    setRangeFill();
    speedVal.textContent = `${Number(rng.value).toFixed(2).replace(/0$/, '')}×`;
    handlers.onSpeed(Number(rng.value));
  });

  document.getElementById('infoClose').addEventListener('click', () => handlers.onRelease());

  setTimeout(() => hintEl.classList.add('hide'), 9000);

  /* ----------------------------- API ------------------------------ */
  return {
    setActive(id) {
      for (const [k, el] of cardMap) el.classList.toggle('active', k === id);
    },
    showInfo(sp, followText) {
      document.getElementById('infoImg').src = sp.ref;
      document.getElementById('infoName').textContent = sp.name;
      document.getElementById('infoSci').textContent = sp.sci;
      document.getElementById('infoOrigin').textContent = sp.origin;
      document.getElementById('infoSize').textContent = sp.size;
      document.getElementById('infoTemp').textContent = sp.temper;
      document.getElementById('infoPop').textContent = `${sp.count} individuals`;
      document.getElementById('infoBlurb').textContent = sp.blurb;
      document.getElementById('infoBehavior').textContent = sp.behavior;
      document.getElementById('infoFollow').textContent = followText;
      infoEl.classList.add('show');
    },
    updateFollow(text) {
      document.getElementById('infoFollow').textContent = text;
    },
    hideInfo() {
      infoEl.classList.remove('show');
    },
    showTip(x, y, html) {
      tipEl.innerHTML = html;
      tipEl.style.left = `${x}px`;
      tipEl.style.top = `${y}px`;
      tipEl.classList.add('show');
    },
    hideTip() {
      tipEl.classList.remove('show');
    },
    setLabels(on) {
      labelBox.style.display = on ? 'block' : 'none';
    },
    /** Project species centroid labels; called each frame when labels are on. */
    updateLabels(camera, fishes, w, h) {
      const cent = new Map();
      for (const f of fishes) {
        let c = cent.get(f.sp.id);
        if (!c) {
          c = { x: 0, y: 0, z: 0, n: 0 };
          cent.set(f.sp.id, c);
        }
        c.x += f.group.position.x;
        c.y += f.group.position.y;
        c.z += f.group.position.z;
        c.n++;
      }
      for (const sp of SPECIES) {
        const el = labelEls.get(sp.id);
        const c = cent.get(sp.id);
        if (!c || !c.n) {
          el.style.opacity = '0';
          continue;
        }
        const v = { x: c.x / c.n, y: c.y / c.n + 1.4, z: c.z / c.n };
        // project manually (avoid importing three here)
        const m = camera.matrixWorldInverse.elements;
        const pm = camera.projectionMatrix.elements;
        const x = v.x, y = v.y, z = v.z;
        const vx = m[0] * x + m[4] * y + m[8] * z + m[12];
        const vy = m[1] * x + m[5] * y + m[9] * z + m[13];
        const vz = m[2] * x + m[6] * y + m[10] * z + m[14];
        const cx = pm[0] * vx + pm[4] * vy + pm[8] * vz + pm[12];
        const cy = pm[1] * vx + pm[5] * vy + pm[9] * vz + pm[13];
        const cw = pm[3] * vx + pm[7] * vy + pm[11] * vz + pm[15];
        if (cw <= 0.01) {
          el.style.opacity = '0';
          continue;
        }
        const sx = ((cx / cw) * 0.5 + 0.5) * w;
        const sy = ((-cy / cw) * 0.5 + 0.5) * h;
        el.style.left = `${sx}px`;
        el.style.top = `${sy}px`;
        el.style.opacity = cw > 60 ? '0.25' : '1';
      }
    },
    setFps(v) {
      document.getElementById('chipFps').textContent = String(v);
    },
    setCount(v) {
      document.getElementById('chipCount').textContent = String(v);
    },
    hideLoader() {
      document.getElementById('loader').classList.add('hide');
      setTimeout(() => document.getElementById('loader').remove(), 900);
    },
    setLoad(pct, msg) {
      document.querySelector('#loadbar i').style.width = `${pct}%`;
      if (msg) document.getElementById('loadMsg').textContent = msg;
    },
  };
}
