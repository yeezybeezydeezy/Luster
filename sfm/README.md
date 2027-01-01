# Luster for Source Filmmaker

Ray tracing, materials, fog and camera effects for SFM, with a window to use them from. It began as the materials half of Luster. The light, the reflections and the look of the picture are made for SFM and are not the ones from Garry's Mod.

- The `Luster` shader: metalness/roughness, GGX, coat, fuzz, brushed metal, subsurface, thin film, glass and parallax, for models and for brushes
- The same 190 materials as the [library](../MATERIALS.md)
- Sun, point, spot and area lights with the units of Blender, with ray traced soft shadows: see [render settings](RENDER.md)
- Ray traced bounce light and reflections of the whole scene, contact shadows, fog, wet ground, bloom, lens and colour: see [render settings](RENDER.md)
- Any surface of a map, weather and wear over any material, and render passes
- Eight surroundings to reflect, because many maps have no cubemaps and metal is black without them
- The `PBR` shader of [ficool2's sfm_pbr](https://github.com/ficool2/sfm_pbr), so models made for it work without any other addon
- Materials of [LUX Shaders](https://steamcommunity.com/sharedfiles/filedetails/?id=3749980470) can be changed like SFM's own

## Using it

[Subscribe on the Workshop](https://steamcommunity.com/sharedfiles/filedetails/?id=3866628734), start SFM and press OK when it offers the download. Start SFM once more and open **Scripts > wellby > luster**. Pick a model in the shot, then one of its materials.

### First steps

The same steps are in the **Help** tab of the window.

1. Load a map and add a model, as for any shot. In **Materials**, choose the model and one of its materials. Press **Refresh** if it isn't in the list
2. Click a picture in the library, or press **Use Luster** to keep the model's own textures. Then move the sliders. **Original** puts it back
3. For ray tracing, fog, bloom and colour, open **Render** and press **Turn on**. Work in Fast and change to Path traced before the export
4. In **Lights**, choose a kind and press **Add**. **Aim** and **Place** wait for a click in the viewport, **Fly** looks through the light and moves it like a camera
5. Export with File > Export > Movie, with 64 samples or more

### Removing it

SFM leaves the files of every addon in its folders when you unsubscribe. Unsubscribe first, then press **Remove Luster** in the **Help** tab. All models get their old materials back, and what Luster has put into `workshop` and `usermod` is deleted. It asks whether to keep what you made yourself.

By hand, for versions without that button: close SFM and delete `usermod/addons/luster.vdf`, `workshop/addons/luster.bin`, every `workshop/addons/luster_*.dll` and `workshop/metadata/3866628734.dat`. Changed materials are the `.vmt` files in `usermod/materials` that begin with `// Made with Luster for SFM`.

### The buttons

| Button | |
|---|---|
| Use Luster | Keeps the textures of the material and gives it the new shader |
| A picture in the library | Makes it of that instead |
| Original | Puts it back as it was |
| Undo, Redo | Up to 100 steps back, until SFM is closed |
| Copy, Paste | From one material to another. A library material is copied whole. Otherwise the other keeps its textures and takes the values |
| Save | Keeps the material under a name in My materials, for every session. The files are in `usermod/luster_saved` |
| Capture from the shot | Looks around from the middle of the model and lists what it saw under Reflects |

Every slider shows at once. A changed material is a `.vmt` in `usermod/materials` under its old name, so it stays after a restart and in other sessions. If you had a file of your own there, it is kept next to it as `.before_luster` and comes back with Original.

### Only one character

SFM shares a material between all models that wear it, in every session. The window says which others will change too. Set **Changes** to **Only this character** to give one its own materials, in all shots of the session. It gets a copy of its model file with other material names in `usermod/models/luster_own` and `usermod/materials/luster_own`. Send both folders along when you give the session to someone else. Bones, face sliders and animation stay as they are.

### Animating a value

Choose it under **Keyframes** and press **Add slider**. The slider is in the animation set of the model, in the group Luster, and is keyed like any other. It moves that one model only, also where the material is shared. While it has no keyframes it follows the window.

Colours have no slider. Add an override material to the model in the Element Viewer, give it the `$` key and animate that attribute.

### Reflections of the set

**Capture from the shot** needs a viewport that shows the shot's camera. It hides the model, takes six pictures at two exposures and puts everything back. The picture stays as it is when the set or the lights change, so capture again then. The files are in `usermod/materials/luster_surroundings/mine`.

### The map

Press **Pick on the map** and click a floor, a wall or the ground in the viewport. It then works like a material of a model: use it, give it one from the library, adjust it, undo it. **The map** at the end of the Model list has all of them by name.

**Whole map** makes every plain material of the map a Luster one with its own textures. Blends of two textures, glass and what glows stay as they are. One Undo takes all of it back.

The change is a `.vmt` too, so every session on a map with that material shows it. Water, the sky and props can't be picked, props that belong to the shot are in the Model list. Values of map materials can't have keyframes.

### Normal maps from before 31 December 2026

They were lit inside out: bumps looked like dents. That is fixed, so bumpy Luster materials look different in older sessions, and a lamp may need a small turn.

### Weather and wear

Wet, snow, dust, blood, scratches, burnt and embers go over any material, in patches that grow with the value. **Add slider** makes a character get soaked or a car catch fire during the shot. Dust colour also makes mud or ash, blood colour oil or slime. The patches stick to the model when it moves.

| Key | |
|---|---|
| `$lusterwet`, `$lustersnow`, `$lusterdust`, `$lusterblood`, `$lusterscratches`, `$lusterburnt` | 0 to 1 |
| `$lusterembers` | How bright the burnt parts glow, 0 to 10 |
| `$lusterdustcolor`, `$lusterbloodcolor` | Colours |
| `$lusterpatches` | How large the patches are |

### Live reflections

**Live** under Surroundings (`$lusterlive`) reflects what is on the screen: characters, what moves, and lights where they fall. SFM's samples smooth it out, so look at a finished frame or render, not at the viewport while you drag. What the camera doesn't see can't be there, so the surroundings fill in at the edges and behind things. It works on everything but glass and faces with wrinkle maps.

Press **Whole map** first. SFM's own shader for plain walls and floors doesn't write their depth, so they can only be reflected live once they are Luster materials.

### Render passes

At the end of the window. They go to a folder, numbered by frame:

| Pass | |
|---|---|
| Picture | PNG, what the viewport shows |
| Depth | EXR, 16 bit float. 1 is the distance set under **Depth ends at**, further away is above 1 |
| Normals | EXR. Red is right, green up, blue towards the camera, with the middle at 0.5 |
| Mask | PNG for each character, with soft edges |
| Reflections | PNG. The picture is this added to the picture without it. Only for Luster materials |

SFM now and then shows black where there is a picture. Such a frame is drawn again up to three times, and what stays black is named when the export is done. They have the size of the viewport's picture. Depth, normals and masks have no motion blur or depth of field, so that those can be made from them.

### Light warps

Materials from TF2, LUX and ficool2's PBR often have a `$lightwarptexture`, a strip of colours from shadow to light. Luster keeps it.

| Key | |
|---|---|
| `$lusterwarp` | How much of it, 0 to 1. **Light warp** in the window |
| `$lusterwarplamps` | The same in the light of SFM's lamps. SFM's own shaders only warp the light of the map, LUX and PBR both, and each starts out the way it was |
| `$lusterwarplux` | 1: lamps warp as in LUX, not doubled, and the warp decides how dark the side away from the lamp is. **Use Luster** sets it on LUX materials |

Bounce light and what mirrors show are without the warp. A material that was changed with an older version gets it with **Original** and then **Use Luster**.

### LUX materials

**Use Luster** reads them like SFM's own, as they have the same keys under a `LUX_` name. They are also seen by the rays while they are still LUX. The model needs LUX installed for as long as any of its materials use it. Eyes, water and other special shaders have no counterpart in Luster and stay as they are.

This was made from the source of LUX and tested with materials written for that, not yet with the addon itself.

### Placing the textures

| Key | |
|---|---|
| `$lustersize` | 2 makes the pattern twice as large |
| `$lusterspin` | Turns it, in degrees |
| `$lustermovex`, `$lustermovey` | Moves it. 1 is a whole texture |

They come on top of `$basetexturetransform` and are only in the SFM version.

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
git clone https://github.com/ficool2/sfm_pbr ref/sfm_pbr
python plugin/build.py
```

That makes `luster.dll` and the shaders in `plugin/bin`. In `SourceFilmmaker/game/usermod` the DLL goes to `addons` as `luster.bin`, the `.vcs` files to `shaders/fxc`, and `scripts`, `models` and `materials` go there as they are. `tool/surroundings.py <materials folder>` makes the surroundings.

The window takes its library from one file. This makes it from [luster_library.zip](https://github.com/yeezybeezydeezy/Luster/releases/latest/download/luster_library.zip), unzipped:

```
python tool/luster.py luster_library made
python tool/pack.py made/materials/luster_library scripts/sfm/luster/library.zip
```

The one on the Workshop also has finer normal maps for everything that shines.

The script copies `luster.bin` to a DLL named after its contents and SFM loads that copy. SFM can't replace a DLL it has loaded, so an update from the Workshop would stop there.

`python plugin/build.py plugin` only builds the DLL, `python plugin/build.py shaders luster_ps30` one shader.

## How it loads

SFM has no way to add a shader. `plugin.cpp` is loaded as a server plugin, or by the script with `ctypes`, and passes its own file to SFM's shader system as one more shader library. No file of SFM is changed. ficool2 found the way to do this in [sfm_plugins](https://github.com/ficool2/sfm_plugins).

## Credits and licence

- `plugin/pbr` is ficool2's shader for SFM, adapted from [Zombie Master: Reborn](https://github.com/zm-reborn/zmr-game). What changed is noted at the top of `pbr.cpp`.
- Both shaders are built on Valve's Source 1 SDK and are under its [licence](LICENSE). It has to stay free of charge. Valve's notices for third-party code are in [thirdpartylegalnotices.txt](thirdpartylegalnotices.txt).
