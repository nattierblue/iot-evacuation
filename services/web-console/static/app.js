const CELL = 44;
const STATE_KO = {
  NORMAL: "정상",
  OBSTACLE: "장애물",
  FIRE: "화재",
  UNKNOWN: "확인 불가",
};
const STATE_CSS = {
  NORMAL: "normal",
  OBSTACLE: "obstacle",
  FIRE: "fire",
  UNKNOWN: "unknown",
};
const STATE_COLOR = {
  NORMAL: "#45c7a2",
  OBSTACLE: "#f2a93b",
  FIRE: "#ff6a5c",
  UNKNOWN: "#93a0ad",
};
const ARROW = { up: "↑", down: "↓", left: "←", right: "→", none: "✕" };
const PHASE_KO = {
  BOOT: "시작 중",
  SELFTEST: "자가 점검",
  STANDBY: "대기 (감지 장치 확인 중)",
  ACTIVE: "운영",
  TEST: "점검 모드",
  SHUTDOWN: "종료 중",
};
const MODE_KO = { normal: "정상", alert: "경보", degraded: "저하" };

let last = null;
let lastAt = 0;
let picking = false;
let picked = null;
let soundOn = false;
let audio = null;

const $ = (id) => document.getElementById(id);

async function refresh() {
  try {
    const res = await fetch("/api/status");
    if (!res.ok) throw new Error("node");
    last = await res.json();
    lastAt = Date.now();
    draw(last);
  } catch (err) {
    showLost();
  }
}

async function loadHistory() {
  try {
    const res = await fetch("/api/history?n=30");
    if (res.ok) drawHistory(await res.json());
  } catch (err) {}
}

async function control(path, body) {
  $("result").textContent = "보내는 중...";
  try {
    const res = await fetch(path, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(body || {}),
    });
    const ans = await res.json();
    $("result").textContent = ans.ok
      ? "완료"
      : "거절됨: " + (ans.msg || ans.error);
  } catch (err) {
    $("result").textContent = "보내지 못함 (서버와 연결 끊김)";
  }
  refresh();
  loadHistory();
}

function showLost() {
  const sec = lastAt ? Math.round((Date.now() - lastAt) / 1000) : null;
  document.body.classList.add("stale");
  $("phase").textContent = "상태 모름";
  $("phase").className = "chip unknown";
  $("link").textContent = "● 노드 연결 끊김";
  $("link").className = "link bad";
  $("lost").hidden = false;
  $("lost").innerHTML =
    "경로·안내 노드와 연결이 끊겼습니다" +
    "<small>" +
    (sec === null
      ? "아직 한 번도 받지 못했습니다."
      : "아래 내용은 " + sec + "초 전의 것입니다.") +
    " 유도등은 노드가 스스로 계속 안내합니다. 노드와 네트워크를 확인하세요.</small>";
  $("alert").hidden = true;
  $("check").hidden = true;
}

function draw(st) {
  document.body.classList.remove("stale");
  $("lost").hidden = true;
  $("link").textContent = "● 노드 연결됨";
  $("link").className = "link ok";
  $("clock").textContent = st.time.slice(0, 8);

  const c = st.tests;
  const service = c.ok < c.total ? "시운전" : "운영";
  $("phase").textContent =
    st.phase === "ACTIVE"
      ? service + " · " + MODE_KO[st.mode]
      : PHASE_KO[st.phase] || st.phase;
  $("phase").className =
    "chip " +
    (st.phase !== "ACTIVE"
      ? "unknown"
      : st.mode === "alert"
        ? "fire"
        : st.mode === "degraded"
          ? "unknown"
          : "normal");
  $("meta").textContent =
    "현장 점검 " +
    c.ok +
    "/" +
    c.total +
    " 확인" +
    (c.ok < c.total ? " (전부 확인되면 운영)" : "");

  $("check").hidden = st.phase !== "TEST";

  drawAlert(st);
  drawMap(st);
  drawPoints(st);
  drawGuides(st);
  drawCameras(st);
  $("admin").textContent = st.admin.length
    ? "관리자 차단 " + st.admin.length + "곳"
    : "관리자 차단 없음";
  $("clear").disabled = st.admin.length === 0;
}

function drawAlert(st) {
  const fire = st.points.filter((p) => p.state === "FIRE");
  const obstacle = st.points.filter((p) => p.state === "OBSTACLE");
  const box = $("alert");
  if (st.phase === "TEST" || (fire.length === 0 && obstacle.length === 0)) {
    box.hidden = true;
    return;
  }
  const where = (list) => list.map((p) => p.id + " " + p.name).join(", ");
  const shown = st.guides.filter((g) => g.installed !== false);
  const changed = shown.filter((g) => g.changed).length;
  let text = "";
  if (fire.length) text += "화재  " + where(fire);
  if (obstacle.length)
    text += (text ? "   /   " : "") + "통로 막힘  " + where(obstacle);
  box.hidden = false;
  box.className = "banner alert" + (fire.length ? "" : " obstacle");
  box.innerHTML =
    esc(text) +
    "<small>안내 지점 " +
    shown.length +
    "곳 중 " +
    changed +
    "곳이 평소와 다른 방향을 가리키고 있습니다.</small>";
  beep(fire.length > 0);
}

function drawMap(st) {
  const W = st.map[0].length,
    H = st.map.length;
  const svg = $("map");
  svg.setAttribute("viewBox", "0 0 " + W * CELL + " " + H * CELL);
  svg.classList.toggle("picking", picking);
  $("map-title").textContent =
    "건물 지도 (" + W + " × " + H + "칸, 한 칸 " + st.cell_m + " m)";
  let out = "";

  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) {
      if (st.map[y][x] === "#") continue;
      const sel = picked && picked.x === x && picked.y === y ? " picked" : "";
      out +=
        '<rect class="cell' +
        sel +
        '" data-x="' +
        x +
        '" data-y="' +
        y +
        '" x="' +
        (x * CELL + 1) +
        '" y="' +
        (y * CELL + 1) +
        '" width="' +
        (CELL - 2) +
        '" height="' +
        (CELL - 2) +
        '" rx="3"></rect>';
    }
  }

  for (const [x1, y1, x2, y2] of st.admin) {
    const mx = ((x1 + x2 + 1) / 2) * CELL,
      my = ((y1 + y2 + 1) / 2) * CELL;
    const half = CELL / 2 - 3;
    out +=
      x1 === x2
        ? line(mx - half, my, mx + half, my)
        : line(mx, my - half, mx, my + half);
  }

  for (const e of st.exits) {
    const cx = e.x * CELL + CELL / 2,
      cy = e.y * CELL + CELL / 2;
    out +=
      '<rect x="' +
      (e.x * CELL + 3) +
      '" y="' +
      (e.y * CELL + 3) +
      '" width="' +
      (CELL - 6) +
      '" height="' +
      (CELL - 6) +
      '" rx="4" fill="none" stroke="#45c7a2" stroke-width="3" pointer-events="none"></rect>' +
      label(cx, cy + 5, "출구", "#45c7a2", 14) +
      (e.x > W / 2
        ? label(
            e.x * CELL - 8,
            cy + 5,
            e.id + " " + e.name,
            "#e8edf2",
            14,
            "end",
          )
        : label(
            e.x * CELL + CELL + 8,
            cy + 5,
            e.id + " " + e.name,
            "#e8edf2",
            14,
            "start",
          ));
  }

  for (const p of st.points) {
    const cx = p.x * CELL + CELL / 2,
      cy = p.y * CELL + CELL / 2,
      col = STATE_COLOR[p.state];
    out +=
      '<circle cx="' +
      cx +
      '" cy="' +
      cy +
      '" r="15" fill="' +
      col +
      '" pointer-events="none"></circle>' +
      label(cx, cy + 5, p.id, "#10151a", 13) +
      label(cx + CELL * 0.6, cy - CELL * 0.5, p.text, col, 13, "start");
  }

  for (const g of st.guides) {
    const cx = g.x * CELL + CELL / 2,
      cy = g.y * CELL + CELL / 2;
    if (g.installed === false) {
      out +=
        '<rect x="' +
        (g.x * CELL + 6) +
        '" y="' +
        (g.y * CELL + 6) +
        '" width="' +
        (CELL - 12) +
        '" height="' +
        (CELL - 12) +
        '" rx="6" fill="none" stroke="#93a0ad" stroke-width="1.5" stroke-dasharray="4 4" pointer-events="none"></rect>' +
        label(cx, cy + 4, g.id, "#93a0ad", 12);
      continue;
    }
    const col =
      g.dir === "none" ? "#ff6a5c" : g.changed ? "#6fb4ff" : "#e8edf2";
    out +=
      '<rect x="' +
      (g.x * CELL + 4) +
      '" y="' +
      (g.y * CELL + 4) +
      '" width="' +
      (CELL - 8) +
      '" height="' +
      (CELL - 8) +
      '" rx="6" fill="#10151a" stroke="' +
      col +
      '" stroke-width="' +
      (g.changed ? 3 : 2) +
      '" pointer-events="none"></rect>' +
      label(cx, cy + 8, ARROW[g.dir], col, 24) +
      label(
        cx,
        g.y > 1 ? g.y * CELL - 6 : g.y * CELL + CELL + 16,
        g.id,
        col,
        13,
      );
  }
  svg.innerHTML = out;
}

function line(x1, y1, x2, y2) {
  return (
    '<line x1="' +
    x1 +
    '" y1="' +
    y1 +
    '" x2="' +
    x2 +
    '" y2="' +
    y2 +
    '" stroke="#ff6a5c" stroke-width="6" stroke-linecap="round" pointer-events="none"></line>'
  );
}

function label(x, y, text, color, size, anchor) {
  return (
    '<text x="' +
    x +
    '" y="' +
    y +
    '" text-anchor="' +
    (anchor || "middle") +
    '" font-size="' +
    size +
    '" font-weight="700" fill="' +
    color +
    '" pointer-events="none">' +
    esc(text) +
    "</text>"
  );
}

function drawPoints(st) {
  let out = "";
  for (const p of st.points) {
    out +=
      '<div class="row"><span class="id">' +
      esc(p.id) +
      '</span><span class="name">' +
      esc(p.name) +
      "</span>" +
      (p.unstable ? '<span class="note">통신 불안정</span>' : "") +
      '<span class="chip ' +
      STATE_CSS[p.state] +
      '">' +
      esc(p.text) +
      "</span>" +
      (p.kept_fire
        ? '<button class="small" type="button" data-reset="' +
          esc(p.id) +
          '">화재 유지 해제</button>'
        : "");
    for (const d of p.devices) {
      const state = !d.lost
        ? STATE_KO[d.state]
        : d.recovering >= 0
          ? "복구 확인 중 (" + d.recovering + "/" + d.need + "초)"
          : "확인 불가 (" + d.cause + ", " + d.age + "초 전 마지막 수신)";
      out +=
        '<span class="dev">' +
        esc(d.id) +
        " · " +
        esc(d.desc) +
        " · " +
        esc(state) +
        (d.value ? " · " + esc(d.value) : "") +
        "</span>";
    }
    out += "</div>";
  }
  $("points").innerHTML = out;
}

function drawGuides(st) {
  let out = "";
  for (const g of st.guides) {
    if (g.installed === false) {
      out +=
        '<div class="row absent"><span class="id">' +
        esc(g.id) +
        '</span><span class="name">' +
        esc(g.name) +
        '</span><span class="chip">미설치</span></div>';
      continue;
    }
    const to = g.dir === "none" ? "경로 없음" : ARROW[g.dir] + " " + g.exit;
    out +=
      '<div class="row' +
      (g.changed ? " changed" : "") +
      '"><span class="id">' +
      esc(g.id) +
      '</span><span class="name">' +
      esc(g.name) +
      "</span>" +
      (g.changed ? '<span class="note">평소와 다름</span>' : "") +
      '<span class="dir">' +
      esc(to) +
      "</span>" +
      (g.dir === "none"
        ? ""
        : '<span class="muted">약 ' + g.seconds + "초</span>") +
      "</div>";
  }
  $("guides").innerHTML = out;
}

let camKey = "";
const isPhoto = (url) => /\.(jpe?g|png)(\?.*)?$/i.test(url);

function drawCameras(st) {
  const cams = [];
  for (const p of st.points) {
    for (const c of p.cameras || []) cams.push({ point: p, cam: c });
  }
  $("cam-panel").hidden = cams.length === 0;
  const key = cams.map((x) => x.cam.id + "@" + x.cam.url).join("|");
  if (key !== camKey) {
    camKey = key;
    $("cams").innerHTML = cams
      .map(
        (x) =>
          '<figure class="cam" data-point="' +
          esc(x.point.id) +
          '">' +
          '<img alt="' +
          esc(x.cam.id) +
          " 장면" +
          '" data-url="' +
          esc(x.cam.url) +
          '" src="' +
          esc(x.cam.url) +
          '">' +
          '<div class="off" hidden>영상을 받을 수 없음<br>' +
          esc(x.cam.url) +
          "</div>" +
          "<figcaption><b>" +
          esc(x.point.id) +
          "</b> " +
          esc(x.point.name) +
          ' · <span class="muted">' +
          esc(x.cam.id) +
          "</span></figcaption></figure>",
      )
      .join("");
    for (const img of $("cams").querySelectorAll("img")) {
      img.addEventListener("error", () => {
        img.hidden = true;
        img.nextElementSibling.hidden = false;
      });
      img.addEventListener("load", () => {
        img.hidden = false;
        img.nextElementSibling.hidden = true;
      });
    }
  }
  for (const fig of $("cams").children) {
    const p = st.points.find((q) => q.id === fig.dataset.point);
    fig.className =
      "cam" +
      (p && p.state === "FIRE"
        ? " fire"
        : p && p.state === "OBSTACLE"
          ? " obstacle"
          : "");
  }
}

function reloadCameras() {
  const now = Date.now();
  for (const img of $("cams").querySelectorAll("img")) {
    const url = img.dataset.url;
    const failed = img.hidden;
    if (isPhoto(url) || (failed && Math.floor(now / 1000) % 5 === 0)) {
      img.src = url + (url.includes("?") ? "&" : "?") + "t=" + now;
    }
  }
}

function drawHistory(list) {
  let out = "";
  for (const e of list) {
    out +=
      '<div class="row"><span class="time">' +
      esc(e.at.slice(11, 23)) +
      '</span><span class="msg">' +
      esc(e.msg) +
      '</span><span class="muted">' +
      esc(e.guides) +
      "</span></div>";
  }
  $("history").innerHTML = out || '<p class="muted">기록 없음</p>';
}

function esc(text) {
  return String(text).replace(
    /[&<>"']/g,
    (ch) => "&#" + ch.charCodeAt(0) + ";",
  );
}

$("blockmode").addEventListener("click", () => {
  picking = !picking;
  picked = null;
  $("blockmode").classList.toggle("on", picking);
  $("pick").hidden = !picking;
  $("pick").textContent =
    "차단하거나 해제할 구간의 첫 칸을 누르세요 (복도 칸).";
  if (last) drawMap(last);
});

$("map").addEventListener("click", (ev) => {
  if (!picking || !ev.target.classList.contains("cell")) return;
  const x = Number(ev.target.dataset.x),
    y = Number(ev.target.dataset.y);
  if (!picked) {
    picked = { x, y };
    $("pick").textContent =
      "(" + x + "," + y + ") 선택됨. 이웃한 다음 칸을 누르세요.";
  } else if (Math.abs(picked.x - x) + Math.abs(picked.y - y) !== 1) {
    picked = { x, y };
    $("pick").textContent =
      "이웃한 칸이 아닙니다. (" +
      x +
      "," +
      y +
      ") 를 첫 칸으로 다시 잡았습니다.";
  } else {
    const edge = { x1: picked.x, y1: picked.y, x2: x, y2: y };
    const blocked = last.admin.some(
      ([a, b, c, d]) =>
        (a === edge.x1 && b === edge.y1 && c === edge.x2 && d === edge.y2) ||
        (a === edge.x2 && b === edge.y2 && c === edge.x1 && d === edge.y1),
    );
    control(blocked ? "/api/unblock" : "/api/block", edge);
    picked = null;
    $("pick").textContent =
      "차단하거나 해제할 구간의 첫 칸을 누르세요 (복도 칸).";
  }
  drawMap(last);
});

$("clear").addEventListener("click", () => control("/api/clear"));

$("points").addEventListener("click", (ev) => {
  const point = ev.target.dataset.reset;
  if (point) control("/api/reset", { point });
});

$("sound").addEventListener("click", () => {
  soundOn = !soundOn;
  if (soundOn && !audio) audio = new AudioContext();
  $("sound").textContent = soundOn ? "경보음 끄기" : "경보음 켜기";
  $("sound").classList.toggle("on", soundOn);
});

function beep(fire) {
  if (!soundOn || !audio) return;
  const osc = audio.createOscillator(),
    gain = audio.createGain();
  osc.frequency.value = fire ? 880 : 440;
  gain.gain.value = 0.2;
  osc.connect(gain).connect(audio.destination);
  osc.start();
  osc.stop(audio.currentTime + 0.25);
}

refresh();
loadHistory();
setInterval(refresh, 1000);
setInterval(loadHistory, 3000);
setInterval(reloadCameras, 1000);
