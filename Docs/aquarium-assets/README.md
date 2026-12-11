# 写实鱼缸素材

[realistic-creatures.png](realistic-creatures.png) 是本项目用内置 ImageGen 生成的九种生物透明图集。原有七种鱼和五种水草、珊瑚的默认贴图来自项目内的 TF 素材包。

构建脚本以原图和 TF 素材生成固件的 RGB565 贴图，供写实鱼缸直接从 Flash 使用。重新生成需要 Python 和 Pillow 11.3.0。

```powershell
python AIO_Tool/build_aquarium_sprites.py
```

## 图集生成提示

```text
Use case: photorealistic-natural
Asset type: one original 3-by-3 sprite atlas for a small photorealistic reef aquarium firmware.
Generate exactly nine isolated, small aquarium animals in a precisely evenly spaced 3 column × 3 row grid on a truly transparent RGBA background. Each animal is centered in its own equal square tile with at least 10% clear margin on every edge. Maximum size and very distinct silhouettes, modest saturation, cool aquarium daylight from the upper left, bright enough to read on dark navy water when downsampled to 14–60 pixels. Crisp side profiles, fine scales and fins, complete uncut silhouettes. No water, floor, plants, shadows, text, grid lines, or collection behind the subjects. All heads point to the RIGHT, all animals are upright with dorsal surfaces on top.
Row 1 left to right: (1) yellowtail blue damselfish Chrysiptera parasema, saturated cobalt-blue compact body and entirely golden-yellow tail only; (2) orange-shoulder tang Acanthurus olivaceus, natural smoky slate and yellow-ochre surgeonfish, a distinct short vivid horizontal orange band immediately behind the gill near the shoulder; (3) deep orange vermilion blood parrot cichlid, very round body, blunt beak-like small mouth and dark visible eye.
Row 2 left to right: (4) green tiger barb, medium deep-bodied olive emerald metallic flanks with bold dark bands and orange-tipped fins; (5) orchid-purple strawberry dottyback Pictichromis porphyrea, narrow sleek violet-magenta fish from nose to tail with a black eye; (6) silver arowana, long slender silvery-scaled side profile with slightly upturned jaw, short paired mouth barbels and extended lower and upper rear fins.
Row 3 left to right: (7) emerald mithrax crab, natural mossy-green compact crab in a slightly elevated three-quarter view with all visible legs and round claws, moving right; (8) skunk cleaner shrimp, translucent red and white side profile with white dorsal stripe and fine forward antennae; use a naturally compact pose that shows the body clearly even when the legs are tiny; (9) trochus top snail, conical textured brown and cream banded shell with small grey forward foot extending to the right. Original aquarium animal photography aesthetic.
```

## 正面鱼贴图

[正面图集](realistic-fish-fronts.png) 使用内置 ImageGen 根据原有的 13 种鱼生成。写实渲染在掉头时使用正面视角，平游使用侧身贴图。

```powershell
python AIO_Tool/build_aquarium_sprites.py --fronts
```

```text
Use case: photorealistic-natural
Asset type: 4 by 4 transparent sprite atlas of head-on aquarium fish for brief turning frames in a 240×240 realistic aquarium.
Input image 1 is the exact species, ordering and color reference. Each reference fish is shown sideways. In the output change the view of the same fish to a straight-on front view, looking directly into the fish's face. Both eyes or the outer edges of both eyes flank the head. Mouth at the center. Show the rounded or narrow real cross-section of that species, the upright dorsal fin and prominent paired pectoral fins. The tail and back recede behind the head, with strong front-to-back foreshortening. Never show a side-profile fish. Make individual fins crisp; keep natural, subtle aquarium lighting from upper left and localized shadows that make the head look solid, without rim glow.
Use one square canvas and sixteen equal square cells, evenly spaced at x centers 12.5%, 37.5%, 62.5%, 87.5% and the same y centers. Place exactly one fish centered in each of the first thirteen cells, generously isolated on true transparent alpha, none crossing cell edges. Keep the head upright and exactly centered horizontally within each cell. Fill around 60–70% of each cell height; do not standardize the width: angels and butterflyfish are naturally tall and thin, goldfish, parrot and clownfish are rounder. Keep the last three cells completely empty and transparent.
Row 1 from left to right: slender neon tetra with cyan band and a glimpse of crimson; warm golden-orange goldfish; tall pearly silver freshwater angelfish with natural black bands and threadlike ventral fins; vivid cobalt yellowtail damselfish with yellow tail behind.
Row 2 from left to right: olive-gray orange-shoulder tang with orange at the outer gill shoulder; electric cobalt regal blue tang with dark pattern near the gills and yellow tail behind; cream-white red firefish with very fine extended first dorsal ray; deep orange-red round blood parrot cichlid.
Row 3 from left to right: olive green tiger barb with deep green bars and orange-edged fins; rich magenta strawberry dottyback; black and white ocellaris clownfish, black face with curved white bar behind the eyes; elongated silver arowana severely foreshortened from the front, silvery face and small paired lower lip barbels.
Row 4: first cell is a yellow-edged, creamy silver threadfin butterflyfish with dark eye band and pointed snout. Remaining three cells empty.
Aquarium macro photograph texture, photographic detail and colors close to the supplied reference. No side views, three-quarter side silhouettes, cartoon eyes, scenery, shadows beneath the fish, text, grid lines, borders, circles, matte color, water, glow, background, or fake checkerboard.
```
