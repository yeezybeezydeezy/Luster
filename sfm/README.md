# Luster for Source Filmmaker

The materials half of Luster as a shader for SFM, with a window to use it from. The lighting half (shadow maps, volumetric light, rain) stays in Garry's Mod: SFM has its own lights, shadows and ambient occlusion.

- The `Luster` shader: metalness/roughness, GGX, coat, fuzz, brushed metal, subsurface, thin film, glass and parallax, for models and for brushes
- The same 190 materials as the [library](../MATERIALS.md)
- Eight surroundings to reflect, because many maps have no cubemaps and metal is black without them
- The `PBR` shader of [ficool2's sfm_pbr](https://github.com/ficool2/sfm_pbr), so models made for it work without any other addon

## Using it

[Subscribe on the Workshop](https://steamcommunity.com/sharedfiles/filedetails/?id=3866628734), start SFM and press OK when it offers the download. Start SFM once more and open **Scripts > wellby > luster**. Pick a model in the shot, then one of its materials.

| Button | |
|---|---|
| Use Luster | Keeps the textures of the material and gives it the new shader |
| A picture in the library | Makes it of that instead |
| Original | Puts it back as it was |

Every slider shows at once. A changed material is a `.vmt` in `usermod/materials` under its old name, so it stays after a restart and in other sessions. If you had a file of your own there, it is kept next to it as `.before_luster` and comes back with Original.

SFM shares a material between all models that wear it. The window says which others will change too.

### Animating a value

Add an override material to the model in the Element Viewer, give it the `$` key you want to move and animate that attribute. `$lusterroughen`, `$color2`, `$coat_weight` and `$lusterglowscale` are good ones to start with.

## Writing a material by hand

```
"Luster"
{
    "$model"        "1"
    "$basetexture"  "models/me/thing"
    "$luster"       "models/me/thing_n"
    "$lusterarm"    "models/me/thing_arm"
    "$envmap"       "luster_surroundings/studio"
}
```

`$luster` is the normal map. `$lusterarm` holds occlusion, roughness and metal in red, green and blue. Leave `$model` out for brushes. The rest of the keys are in the [parameter reference](../KEYS.md).

`"$luster" "1"` works as in Garry's Mod: the material keeps its own textures, with `$bumpmap` as the normal map.

Faces keep their wrinkle maps: `$compress` and `$stretch` for the colour, `$bumpcompress` and `$bumpstretch` for the normal map.

Three things differ from Garry's Mod: the shader is named `Luster` and not `VertexLitGeneric`, `$envmap` has to be there, and `$lustergem` turns on the inside of cut stones. `tool/luster.py` changes a folder of Garry's Mod materials over:

```
python tool/luster.py <addon folder> <folder to write to>
```

The other surroundings are `tubes`, `loft`, `day`, `overcast`, `sunset`, `street` and `neon`.

## Building

You need Visual Studio 2022 with the C++ desktop workload, a Windows 10 or 11 SDK and Python 3.

```
git clone https://github.com/ficool2/sfm_pbr
python plugin/build.py
```

That makes `luster.dll` and the shaders in `plugin/bin`. In `SourceFilmmaker/game/usermod` the DLL goes to `addons`, the `.vcs` files to `shaders/fxc`, and the contents of `scripts` to `scripts`. `tool/surroundings.py <materials folder>` makes the surroundings.

The window takes its library from one file. This makes it from [luster_library.zip](https://github.com/yeezybeezydeezy/Luster/releases/latest/download/luster_library.zip), unzipped:

```
python tool/luster.py luster_library made
python tool/pack.py made/materials/luster_library scripts/sfm/luster/library.zip
```

The one on the Workshop also has finer normal maps for everything that shines.

`python plugin/build.py plugin` only builds the DLL, `python plugin/build.py shaders luster_ps30` one shader.

## How it loads

SFM has no way to add a shader. `plugin.cpp` is loaded as a server plugin, or by the script with `ctypes`, and passes its own file to SFM's shader system as one more shader library. No file of SFM is changed. ficool2 found the way to do this in [sfm_plugins](https://github.com/ficool2/sfm_plugins).

## Credits and licence

- `plugin/pbr` is ficool2's shader for SFM, adapted from [Zombie Master: Reborn](https://github.com/zm-reborn/zmr-game). What changed is noted at the top of `pbr.cpp`.
- Both shaders are built on Valve's Source 1 SDK and are under its [licence](LICENSE). It has to stay free of charge. Valve's notices for third-party code are in [thirdpartylegalnotices.txt](thirdpartylegalnotices.txt).
