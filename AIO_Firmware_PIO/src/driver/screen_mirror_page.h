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
body {
  margin: 0; min-height: 100vh; display: grid; place-content: center;
  background: #0b1015; color: #e5f0f2; font: 16px system-ui, sans-serif;
}
main { width: min(84vw, 520px, max(120px, calc(100vh - 144px))); padding: 24px 0; }
h1 { margin: 0 0 16px; font-size: clamp(19px, 4vw, 26px); }
canvas {
  display: block; width: 100%; aspect-ratio: 1;
  background: #000; border: 1px solid #293840; image-rendering: pixelated;
}
p { min-height: 1.5em; margin: 14px 0 0; color: #9eb2bc; }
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

function showStatus(message, clear = false) {
  if (message !== currentStatus) {
    currentStatus = message;
    status.textContent = message;
  }
  if (clear) context.clearRect(0, 0, canvas.width, canvas.height);
}

function drawFrame(pixels) {
  const side = pixels.length === fullSize * fullSize ? fullSize :
               pixels.length === reducedSize * reducedSize ? reducedSize : 0;
  if (!side) throw new Error('Invalid frame size');
  if (canvas.width !== side) {
    canvas.width = canvas.height = side;
    image = context.createImageData(side, side);
  }
  for (let i = 0, out = 0; i < pixels.length; i++, out += 4) {
    const color = pixels[i];
    image.data[out] = (color >> 5) * 255 / 7;
    image.data[out + 1] = ((color >> 2) & 7) * 255 / 7;
    image.data[out + 2] = (color & 3) * 85;
    image.data[out + 3] = 255;
  }
  context.putImageData(image, 0, 0);
  showStatus(side === fullSize ? '实时画面' : '实时画面 · 省内存模式');
}

async function refresh() {
  if (document.hidden) {
    setTimeout(refresh, 500);
    return;
  }
  const started = performance.now();
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 2500);
  let interval = 125;
  try {
    const response = await fetch('/frame', {cache: 'no-store', signal: controller.signal});
    if (response.status === 204) {
      showStatus('等待主菜单或 Aquarium 鱼缸画面', true);
      interval = 350;
    } else if (response.status === 503) {
      showStatus('小屏暂时无法提供画面，正在重试…', true);
      interval = 600;
    } else {
      if (!response.ok) throw new Error('Frame request failed');
      drawFrame(new Uint8Array(await response.arrayBuffer()));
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
