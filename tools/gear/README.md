# Guns, soldiers, vehicles, trees and street furniture

Turns detailed shapes into something a headset can draw: fewer triangles, and pictures that keep the detail.
The results are in the repository (`render/gear.bin`, `render/soldier.bin`, `render/gear_*.vtex`, `render/gear_names.h`), so you only need this to change a model.

```
python3 -I build.py                 everything
python3 -I build.py rifle soldier   only these groups (see sets.py)
```

| File | What it does |
|---|---|
| `sets.py` | Which models there are, and which share a picture |
| `mesh.py` | Shapes: smoothing, three levels of detail, laying the surface out flat |
| `paint.py` | Pictures from photographed materials, wear, dust and noise |
| `guns.py`, `props.py`, `nature.py`, `soldier.py` | How each kind is made and painted |
| `solid.py`, `flow.py` | Smooth shapes written as distance formulas: turned into triangles, laid out flat and painted |
| `cars.py`, `squad.py`, `chopper.py`, `tank.py` | The parked cars, the jeep, the helicopter and the tank |
| `traffic.py` | Puts the vehicles together, in the parts that can bend or come off |
| `screens.py`, `citymap.cpp` | What the displays in vehicles show; the map is drawn from the game's own city |
| `read_*.py` | Read the model files |
| `simplify.cpp` | Fewer triangles ([meshoptimizer](https://github.com/zeux/meshoptimizer), MIT licence) |
| `texbake.cpp` | Crevices, edges and rounded corners, worked out for every point of a picture |
| `cards.cpp` | Turns thousands of leaves into pictures of twigs |

Needs Python with numpy, scipy and Pillow, and a C++ compiler for the three programs:

```
g++ -O2 -std=c++17 -I$MESHOPT/src simplify.cpp $MESHOPT/src/{simplifier,indexgenerator,vcacheoptimizer,vfetchoptimizer,allocator}.cpp -o $GEAR_BIN/simplify
g++ -O3 -march=native -std=c++17 texbake.cpp -o $GEAR_BIN/texbake -lpthread
g++ -O3 -march=native -std=c++17 cards.cpp -o $GEAR_BIN/cards -lpthread
```

`GEAR_BIN` is where they are, `GEAR_CACHE` a folder for what has been made, `CC0` the folder with the sources. `tools/fetch` takes single
materials and models out of local copies of the public-domain libraries; its first lines say how to get those.
