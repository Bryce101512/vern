# Surfaces and skies

| File | What it does |
|---|---|
| `surfaces.py` | Makes the 36 materials of the city (`render/surfaces_*.vtex`, `render/skins.h`) from photographed CC0 materials |
| `sky.py` | Makes the four skies, what shiny things mirror, and the light of each hour (`render/sky.vtex`, `render/around.vtex`, `render/sky_light.h`) |
| `noise.py` | Makes the unevenness of smoke and mist: a block of numbers that repeats in every direction (`render/noise.vox`) |
| `squeeze.cpp` | Packs pictures as ASTC, the format the headset's GPU reads directly |
| `vtex.py` | The file format: a short header, then every size of every layer |

The order of the materials is fixed: shaders use their numbers. Add new ones at the end.
