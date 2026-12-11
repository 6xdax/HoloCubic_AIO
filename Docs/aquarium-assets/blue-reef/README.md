# 蓝光珊瑚礁

这套写实主题将青绿、橙红和紫色珊瑚放在错落的礁石上，右上留出开阔水域。珊瑚礁和蓝光水面、沙底分别用内置 ImageGen 生成，原图见 [珊瑚礁](reef.png) 和 [水面与沙底](water.png)。

编译器把两张图合成当前固件支持的 120 × 120 RGB565 底图，并从珊瑚礁透明度生成同尺寸遮挡蒙版。遮挡轮廓与缸里的攀礁路线对齐。

从 AIO 项目根目录运行以下命令可以重建素材。构建需要 Python 和 Pillow。

```powershell
python Docs/aquarium-assets/blue-reef/build.py "放置到内存卡/aquarium/blue-reef"
```

## 珊瑚礁生成提示

```text
Use case: photorealistic-natural
Asset type: square transparent coral-reef scenery layer for the Realistic aquarium on the HoloCubic 240×240 screen.
Input image 1 is a reference for the actinic blue-violet lighting, living coral forms, natural texture and asymmetrical landscaping. Create a fresh interior reef scene based on that look.
Render only a single grounded aquascape of porous live rock and coral with a true alpha background. Camera straight on at aquarium level, slightly looking down at the reef ledges, no illustration outlines. The square canvas matters: above 34% of the canvas is mostly transparent open water, the dark uneven rocky base stretches from about x=16% to x=87% and rests at y=92%, and the far right side stays open. Make the reef a full continuous rock face between x=39% and x=84% from y=62% to y=92%, with excellent visible uneven ledges for small animals to climb. The tallest coral group is just left of center, and the silhouette slopes naturally to shorter shelves on the right. Avoid symmetry. The mass should be dense and full without becoming a wall.
Under realistic blue aquarium lights, the coral catches fluorescent lime-green and cyan tips. Give the left slope broad sea-green soft coral crowns and a few distinct branching tips. At the middle and bottom place rich violet polyps and a couple of saturated vermilion-orange colonies. On the right, show clearly layered orange and mint plate corals at a lower height, and a small bright grassy green polyp mat close to the foot. Keep some legible charcoal-indigo rock ledges between colonies, add tiny convincing polyps and rock pores, and use strong readable shapes at 120 pixels. Render crisp soft-edged alpha around each coral branch. No glowing outline or scattered dots beyond the reef.
No fish, crabs, snails, bubbles, text, tank frame, pumps, cabinet, water, sand, solid backdrop, gradient backdrop, or checkerboard. Leave all space beyond the single reef structure fully transparent, with genuine alpha.
```

## 水面与沙底生成提示

```text
Use case: photorealistic-natural
Asset type: square full-bleed photographic aquarium water and sand backdrop for a separate foreground reef layer on a 240×240 screen.
Input image 1 is reference only for the deep navy and violet actinic lighting, the blue-lit sand and faint reflections at the water surface. Make an original empty interior scene. The camera looks straight into an illuminated marine home aquarium, slight downward look toward the floor, no visible room or glass frame. Dark open ink-blue water takes up the upper four fifths. At the very top, a narrow band of realistic, horizontally elongated water ripples catches sparse muted teal and violet highlights, occupying only the top 5–7%. The center stays deep navy with a restrained blue-violet falloff and a slight brighter cool glow from the upper right. Bare fine sand is visible only in the bottom fifth, with a soft shadowed horizon near y=80%, naturally lit cobalt-blue texture, subtle small sand ripples and depth, right side a little brighter. Keep the midwater clean and dark, so orange, lime and lavender foreground coral and small fish will read clearly. Maintain enough blue in the shadows to show cleanly on a small LCD.
Square image, realistic underwater glassless interior, no life forms, rocks, plants, coral, aquarium hardware, walls, bubbles, grain floating in water, frames, writing, logos, surface foam, giant god rays, or invented neon light sources. No text.
```
