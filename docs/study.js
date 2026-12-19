"use strict";

const { locks, frames, fps } = HAIR_TRACE;
const colors = ["#7aded0", "#f5bd79", "#c0a8fe"];
const guides = document.querySelector("#guides");
const strands = document.querySelector("#strands");
const timeline = document.querySelector("#time");
const play = document.querySelector("#play");
const rest = document.querySelector("#rest");
const planes = document.querySelector("#planes");
const clock = document.querySelector("#clock");
const values = document.querySelector("#values");

timeline.max = String(frames.length - 1);
const legend = document.querySelector("#legend");
for (const [index, lock] of locks.entries()) {
  const label = document.createElement("span");
  label.className = "key";
  const dot = document.createElement("i");
  dot.style.backgroundColor = colors[index];
  label.append(dot, "Lock " + lock.id);
  legend.append(label);
}

document.querySelector("#metrics").textContent =
  HAIR_TRACE.label + " · " + HAIR_TRACE.segments.toLocaleString() + " source segments · " +
  HAIR_TRACE.longLocks + " rear locks that extend below the shoulder threshold · " +
  HAIR_TRACE.peakMm.toFixed(1) + " mm peak solver tip swing across all locks.";

const add = (p, d) => p.map((value, axis) => value + d[axis]);
const bounds = { x: 0, zMin: Infinity, zMax: -Infinity };
for (const lock of locks) {
  for (const path of lock.strands) {
    for (const [x, , z] of path) {
      bounds.x = Math.max(bounds.x, Math.abs(x));
      bounds.zMin = Math.min(bounds.zMin, z);
      bounds.zMax = Math.max(bounds.zMax, z);
    }
  }
}

function draw(canvas, frame, followers) {
  const edge = Math.max(1, Math.round(canvas.clientWidth * window.devicePixelRatio));
  if (canvas.width !== edge || canvas.height !== edge) {
    canvas.width = edge;
    canvas.height = edge;
  }
  const ctx = canvas.getContext("2d");
  const size = 500;
  ctx.setTransform(edge / size, 0, 0, edge / size, 0, 0);
  ctx.fillStyle = "#121925";
  ctx.fillRect(0, 0, size, size);
  ctx.lineWidth = 1;
  ctx.strokeStyle = "#253447";
  const s = Math.min(190 / (bounds.x + .08), 420 / (bounds.zMax - bounds.zMin + .14));
  const midpoint = (bounds.zMin + bounds.zMax) / 2;
  const project = ([x, , z]) => [size / 2 + x * s, size / 2 - (z - midpoint) * s];
  const line = (path, color, width) => {
    ctx.beginPath();
    for (const [index, point] of path.entries()) {
      const [x, y] = project(point);
      if (index === 0) ctx.moveTo(x, y);
      else ctx.lineTo(x, y);
    }
    ctx.strokeStyle = color;
    ctx.lineWidth = width;
    ctx.stroke();
  };
  for (let i = -.6; i <= .6; i += .05) {
    line([[i, 0, -.8], [i, 0, .6]], "#253447", .7);
    line([[-.6, 0, i], [.6, 0, i]], "#253447", .7);
  }
  for (const [index, lock] of locks.entries()) {
    const shift = frame[index];
    const color = colors[index];
    if (followers) {
      for (const path of lock.strands) {
        const moved = path.map((point, station) => {
          const a = Math.min(7, Math.floor(station / 4));
          const t = station / 4 - a;
          return add(point, shift[a].map((v, axis) => v * (1 - t) + shift[a + 1][axis] * t));
        });
        line(moved, color + "9b", 1.2);
      }
    }
    if (rest.checked) line(lock.rest, "#9eb0c1", 1);
    const moved = lock.rest.map((point, node) => add(point, shift[node]));
    line(moved, color, followers ? 1.1 : 2.4);
    for (const [node, point] of moved.entries()) {
      if (followers) break;
      const [x, y] = project(point);
      ctx.beginPath();
      ctx.arc(x, y, node === 0 ? 5 : 3.5, 0, Math.PI * 2);
      ctx.fillStyle = color;
      ctx.fill();
      if (planes.checked && lock.planes[node]) {
        ctx.beginPath();
        ctx.arc(x, y, 6 + Math.min(8, lock.planes[node] * .35), 0, Math.PI * 2);
        ctx.strokeStyle = "white";
        ctx.lineWidth = 1.2;
        ctx.stroke();
      }
    }
  }
}

function render(index) {
  const frame = frames[index];
  draw(guides, frame, false);
  draw(strands, frame, true);
  const seconds = index / fps;
  const phase = seconds < .2 ? "Rest" : seconds < .85 ? "Run" : seconds < 1.3 ? "Stop" :
    seconds < 2 ? "Turn" : seconds < 2.52 ? "Jump" : "Settle";
  clock.textContent = seconds.toFixed(2) + " s · " + phase;
  values.replaceChildren(...locks.map((lock, group) => {
    const row = document.createElement("tr");
    const mm = (v) => (1000 * Math.hypot(...v)).toFixed(2) + " mm";
    [lock.id, lock.count, lock.planes.reduce((a, b) => a + b, 0), mm(frame[group][0]), mm(frame[group][8])]
      .forEach((number) => { row.insertCell().textContent = number; });
    return row;
  }));
}

let running = false;
let start = 0;
let animation = 0;
function stop() {
  running = false;
  cancelAnimationFrame(animation);
  play.textContent = "Play replay";
}
function animate(now) {
  if (!running) return;
  const index = Math.min(frames.length - 1, Math.floor((now - start) * fps / 1000));
  if (Number(timeline.value) !== index) {
    timeline.value = String(index);
    render(index);
  }
  if (index < frames.length - 1) animation = requestAnimationFrame(animate);
  else stop();
}
play.addEventListener("click", () => {
  if (running) { stop(); return; }
  const index = Number(timeline.value);
  start = performance.now() - (index === frames.length - 1 ? 0 : index * 1000 / fps);
  running = true;
  play.textContent = "Pause replay";
  animation = requestAnimationFrame(animate);
});
timeline.addEventListener("input", () => { stop(); render(Number(timeline.value)); });
for (const control of [rest, planes]) control.addEventListener("change", () => render(Number(timeline.value)));
new ResizeObserver(() => render(Number(timeline.value))).observe(guides);
render(0);
