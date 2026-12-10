#ifndef SCREEN_MIRROR_PAGE_H
#define SCREEN_MIRROR_PAGE_H

static const char screen_mirror_page[] = R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>HoloCubic 小屏镜像</title>
<style>
html { color-scheme: dark; }
* { box-sizing: border-box; }
body {
  margin: 0; min-height: 100vh; display: grid; place-items: center; padding: 16px;
  background: #111417; color: #edf2f3; font: 14px system-ui, sans-serif;
}
main {
  width: min(100%, 514px, max(170px, calc(100vh - 70px))); padding: 16px;
  background: #1b2024; border: 1px solid #343b42; border-radius: 16px;
}
h1 { margin: 0 0 12px; font-size: 16px; font-weight: 600; letter-spacing: .01em; }
canvas {
  display: block; width: 100%; aspect-ratio: 1;
  background: #000; border-radius: 7px; image-rendering: pixelated;
}
p { display: flex; align-items: baseline; gap: 8px; margin: 12px 0 0; color: #b5c0c7; }
p::before { content: ''; width: 6px; height: 6px; flex: 0 0 6px; border-radius: 50%; background: #a0aab1; }
p[data-live]::before { background: #69d6aa; }
</style>
</head>
<body>
<main>
  <h1>HoloCubic 小屏镜像</h1>
  <canvas width="240" height="240" aria-label="HoloCubic 屏幕画面"></canvas>
  <p id="status" role="status">正在连接小屏…</p>
</main>
<script>
const canvas = document.querySelector('canvas');
const context = canvas.getContext('2d', {alpha: false});
const status = document.querySelector('#status');
const fullSize = 240;
const reducedSize = 120;
let image = context.createImageData(fullSize, fullSize);
let currentStatus = '';

function showStatus(message, clear = false, live = false) {
  if (message !== currentStatus) {
    currentStatus = message;
    status.textContent = message;
    status.toggleAttribute('data-live', live);
  }
  if (clear) context.clearRect(0, 0, canvas.width, canvas.height);
}

function drawFrame(pixels, rgb565) {
  const stride = rgb565 ? 2 : 1;
  const count = pixels.length / stride;
  const side = count === fullSize * fullSize ? fullSize :
               !rgb565 && count === reducedSize * reducedSize ? reducedSize : 0;
  if (!side) throw new Error('Invalid frame size');
  if (canvas.width !== side) {
    canvas.width = canvas.height = side;
    image = context.createImageData(side, side);
  }
  for (let i = 0, out = 0; i < pixels.length; i += stride, out += 4) {
    if (rgb565) {
      const color = pixels[i] | (pixels[i + 1] << 8);
      image.data[out] = (color >> 11) * 255 / 31;
      image.data[out + 1] = ((color >> 5) & 63) * 255 / 63;
      image.data[out + 2] = (color & 31) * 255 / 31;
    } else {
      const color = pixels[i];
      image.data[out] = (color >> 5) * 255 / 7;
      image.data[out + 1] = ((color >> 2) & 7) * 255 / 7;
      image.data[out + 2] = (color & 3) * 85;
    }
    image.data[out + 3] = 255;
  }
  context.putImageData(image, 0, 0);
  showStatus(`${rgb565 ? 'USB' : 'Wi-Fi'} · ${side} × ${side}`, false, true);
}

async function refresh() {
  if (document.hidden) {
    setTimeout(refresh, 500);
    return;
  }
  const started = performance.now();
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 3500);
  let interval = 125;
  try {
    const response = await fetch('/frame', {cache: 'no-store', signal: controller.signal});
    if (response.status === 202) {
      showStatus('正在同步小屏…');
      interval = 45;
    } else if (response.status === 204) {
      showStatus('等待主菜单或 Aquarium 鱼缸画面', true);
      interval = 350;
    } else if (response.status === 503) {
      showStatus('小屏暂时无法提供画面，正在重试…');
      interval = 600;
    } else {
      if (!response.ok) throw new Error('Frame request failed');
      const rgb565 = response.headers.get('X-Frame-Format') === 'RGB565';
      drawFrame(new Uint8Array(await response.arrayBuffer()), rgb565);
      interval = rgb565 ? 55 : 125;
    }
  } catch {
    showStatus('连接中断，正在重试…', true);
    interval = 750;
  } finally {
    clearTimeout(timeout);
    setTimeout(refresh, Math.max(20, interval - (performance.now() - started)));
  }
}

refresh();
</script>
</body>
</html>
)HTML";

#endif
