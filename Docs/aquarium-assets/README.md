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
