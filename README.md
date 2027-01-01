# Luster

A rendering framework for Garry's Mod, in two parts:

- **Materials.** A metalness/roughness workflow with GGX specular, image-based lighting from cubemaps, parallax occlusion mapping, emissive, and OpenPBR layers: coat, fuzz, anisotropy, subsurface, thin film and transmission. For brushes, displacements, models, viewmodels and glass. Opt-in: only materials with the `$luster` key are rendered by it.
- **Lighting.** Shadow maps for the sun and dynamic lights, contact shadows, volumetric light, ambient occlusion with a colour bounce, screen-space reflections, and experimental caustics, lasers and rain. These cover the whole scene, need no special materials except for SSR, caustics and rain, and are off until the player turns them on.

It runs on the stock DirectX 9 game and on shaderapidx12. Players only subscribe [on the Workshop](https://steamcommunity.com/sharedfiles/filedetails/?id=3865402876), there is nothing else to install.

![Off and on](pictures/hero.gif)

The quickest way to see what it can do is [Luster Gallery](https://steamcommunity.com/sharedfiles/filedetails/?id=3865641931), a map with 174 materials, a room for the lighting features and one for caustics. Look at one to read its keys, press **R** to edit them live, and copy the result as a VMT.

**More pages**

- [Material library](MATERIALS.md): 190 materials to download, with a preview of each
- [Hammer and Hammer++](HAMMER.md): materials in the editor, entities for cubemap boxes, volumetric light, rain and lasers, an example map, compiling and release
- [Parameter reference](KEYS.md): renders of every key across its range
- [Recipes](RECIPES.md): car paint, velvet, wet ground, glass and others to copy, plus proxies, Lua and Blender
- [Luster for Source Filmmaker](sfm/README.md): the materials half as a shader for SFM, with its source

**Contents**

1. [Quick start](#1-quick-start)
2. [Full texture set](#2-full-texture-set)
3. [Texture packing](#3-texture-packing)
4. [Parallax occlusion mapping](#4-parallax-occlusion-mapping)
5. [Emissive](#5-emissive)
6. [Translucent, alpha test and blend materials](#6-translucent-alpha-test-and-blend-materials)
7. [OpenPBR layers](#7-openpbr-layers)
8. [Lua API](#8-lua-api)
9. [VMT keys](#9-vmt-keys)
10. [Notes for mappers](#10-notes-for-mappers)
11. [Shipping your addon](#11-shipping-your-addon)
12. [Material editor](#12-material-editor)
13. [Debugging](#13-debugging)
14. [ConVars and performance](#14-convars-and-performance)
15. [Screen-space reflections (experimental)](#15-screen-space-reflections-experimental)
16. [Shadow maps](#16-shadow-maps)
17. [Volumetric light](#17-volumetric-light)
18. [Ambient occlusion](#18-ambient-occlusion)
19. [Caustics (experimental)](#19-caustics-experimental)
20. [Rain (experimental)](#20-rain-experimental)
21. [ExoPBR compatibility](#21-exopbr-compatibility)
22. [Limitations](#22-limitations)

The `example` folder has materials for every case below. They come with Luster: look in **spawn menu > Luster** and in the **Material tool** under `luster_example`.

## 1. Quick start

Add one line to a VMT:

```
"LightmappedGeneric"
{
    "$basetexture" "mymap/wall"
    "$surfaceprop" "brick"
    "$luster" "1"
}
```

Then type `luster_reload` in the console and look at it.

Luster uses the textures that are already there. Roughness and metalness are derived from `$surfaceprop`, normals from `$bumpmap`, or from the luminance of `$basetexture` if there is none. Without a `$surfaceprop` it goes by words in the material's name, like "brick" or "metal".

Override the derived values:

```
"$lusterroughness" "0.6"    // perceptual roughness, 0 to 1
"$lustermetal" "0"          // metalness, 0 or 1, rarely anything between
"$lusterdepth" "1"          // normal strength only in this mode. 0 is flat
```

There is no POM in this mode. It needs a real height map, see [4](#4-parallax-occlusion-mapping).

## 2. Full texture set

This is the full metalness/roughness workflow:

```
"VertexLitGeneric"
{
    "$basetexture" "mymodel/body"
    "$bumpmap"     "mymodel/body_n"
    "$luster"      "mymodel/body_n"
    "$lusterarm"   "mymodel/body_arm"
}
```

For walls and floors it is the same with `LightmappedGeneric`.

What goes where:

| Texture | Red | Green | Blue | Alpha |
|---|---|---|---|---|
| `$basetexture` | base colour | base colour | base colour | as usual. Without `$lusterarm`: roughness |
| `$luster` | normal X | normal Y | normal Z | height, white is high |
| `$lusterarm` | ambient occlusion | roughness | metalness | height |

- With `$lusterarm` the height is taken from **its** alpha, and `$lusterroughness` and `$lustermetal` do nothing.
- Without `$lusterarm` the roughness is the alpha of `$basetexture` times `$lusterroughness`, and `$lustermetal` counts for the whole material.
- `$bumpmap` is optional, but use it. Source then uses radiosity normal mapping on brushes and bumped vertex lighting on models, and the material still looks right without Luster.

## 3. Texture packing

PBR sources usually come as separate base colour, normal, roughness, metalness, AO and height maps. Pack them into two or three textures:

1. **Base colour** (albedo): save as it is.
2. **Normal**: tangent space, **DirectX** convention (Y-). For OpenGL maps (Y+) invert the green channel.
3. **ARM**: AO in red, roughness in green, metalness in blue. Some sites have this ready made, called "ARM" or "ORM". Without a metalness map fill blue with black, or with white for bare metal. Without AO fill red with white.
4. **Height**, only for POM: goes into the alpha of the ARM texture.

Save them as VTF, for example with VTFEdit:

| | Colour | Normal | ARM |
|---|---|---|---|
| Format | DXT1, or DXT5 if it has an alpha | DXT5 | DXT1, or DXT5 with height |
| Mipmaps | yes | yes | yes |
| Flags | none | Normal Map | none |
| sRGB | the default | **off** | **off** |

Good to know:

- Sizes have to be powers of two: 512, 1024, 2048.
- Glossiness and smoothness maps are inverted roughness.
- Base colour shouldn't have baked lighting in it.
- For metals, base colour is the F0 reflectance, so it is bright. Black metal is wrong in every PBR shader.
- When an alpha channel is used, make sure your program doesn't throw away the colour where the alpha is black.

## 4. Parallax occlusion mapping

Needs a height map: in the alpha of `$lusterarm`, or in the alpha of `$luster` when there is no `$lusterarm`.

```
"$lusterdepth" "2"          // POM depth in units, black is the lowest point
```

A player is 72 units tall. Start low: 0.3 to 0.5 for metal plates and tiles, 1 to 2 for brick, 2 to 4 for rough stone. If the surface swims when you walk past, it is too deep. The marching uses 9 to 26 steps, more at grazing angles, and the sun casts self-shadows.

Normalize the height map to the full 0 to 255 range first, or part of the depth is wasted.

![Brick](pictures/brick.jpg)

## 5. Emissive

Needs `$lusterarm`.

```
"$lusterglow"      "mymodel/body_glow"  // RGB emissive, alpha: tint mask
"$lusterglowscale" "2"
"$lusterglowtint"  "[1 .4 .1]"
"$lusterglowbase"  "1"                  // multiply with the colour of $basetexture
```

The scale and the tint can be changed by proxies, so it can flicker or pulse:

```
"Proxies"
{
    "Sine"
    {
        "resultVar" "$lusterglowscale"
        "sineMin" "0.5"
        "sineMax" "2"
        "sinePeriod" "1.5"
    }
}
```

Emissive surfaces don't light their surroundings. Use a light for that.

![Glow](pictures/glow.gif)

## 6. Translucent, alpha test and blend materials

**Glass.** `"$luster" "1"` is enough for a `$translucent` pane that is called glass or window, or has the `$surfaceprop` glass. With your own maps it needs `$lusterarm` as well, because the alpha of `$basetexture` already says how clear it is.

**Fences and grates.** `$alphatest` works without anything extra.

**Blended ground** (`WorldVertexTransition`). With `"$luster" "1"` it works as it is. With your own maps both textures need one, each with its height in the alpha:

```
"$luster"  "mymap/dirt_n"
"$luster2" "mymap/rock_n"
```

`$lusterarm` isn't used on blended ground. The roughness is the alpha of `$basetexture` and `$basetexture2`.

## 7. OpenPBR layers

Metalness and roughness cover most materials. For the rest there are the layers of [OpenPBR](https://academysoftwarefoundation.github.io/OpenPBR/), the open standard that Blender, MaterialX and others use or are close to. The keys have the same names and mean the same, so numbers from there can be copied.

![Layers](pictures/layers.gif)

Add them to any material that has `$luster`. This is car paint:

```
"$lustermetal" "0.6"
"$coat_weight" "1"
"$coat_roughness" "0.03"
```

**Coat.** Clearcoat for lacquer, varnish, wet ground.

| Key | Default | |
|---|---|---|
| `$coat_weight` | 0 | how much of it there is |
| `$coat_roughness` | 0 | |
| `$coat_color` | `[1 1 1]` | transmittance tint of the coat |
| `$coat_ior` | 1.6 | higher reflects more. Water is 1.33. Up to 12 (F0 0.72), which with a mask in `$lusterlayers` makes chrome trim on a painted texture |
| `$coat_darkening` | 1 | darkens and saturates the base under the coat (internal reflection). 0 turns that off |

**Fuzz.** Microfiber sheen (Zeltner et al. 2022) for velvet, felt, dust.

| Key | Default | |
|---|---|---|
| `$fuzz_weight` | 0 | |
| `$fuzz_color` | `[1 1 1]` | |
| `$fuzz_roughness` | 0.5 | low: narrow lobe at grazing angles |

**Specular.**

| Key | Default | |
|---|---|---|
| `$specular_weight` | 1 | scales dielectric F0, no effect on metals |
| `$specular_color` | `[1 1 1]` | on metals the tint near grazing angles (F82) |
| `$specular_ior` | 1.5 | index of refraction, sets the dielectric F0. Water 1.33, diamond 2.4 |
| `$specular_roughness_anisotropy` | 0 | anisotropic GGX, 0 to 1, for brushed metal |
| `$lusterangle` | 0 | direction of the anisotropy in degrees. 0 is along U |

**Subsurface.** Approximated subsurface scattering for wax, jade, leaves, skin. Opaque materials only.

| Key | Default | |
|---|---|---|
| `$subsurface_weight` | 0 | |
| `$subsurface_color` | `[1 1 1]` | scattering colour, multiplied with `$basetexture` |

**Thin film.** Interference (Belcour and Barla 2017) for oil, soap, heated metal.

| Key | Default | |
|---|---|---|
| `$thin_film_weight` | 0 | |
| `$thin_film_thickness` | 0.5 | in micrometres, 0 to 1. Sets the interference colours |
| `$thin_film_ior` | 1.4 | 1.2 to 2.6. The larger the difference to the base IOR, the stronger the colours |

**Transmission.** Screen-space refraction for `$translucent` materials. With a full texture set the roughness gives rough transmission. The alpha of `$basetexture` should be low but not 0, about 0.04 (10 of 255).

| Key | Default | |
|---|---|---|
| `$transmission_weight` | 0 | |
| `$transmission_color` | `[1 1 1]` | |
| `$lusterflakes` | 0 | metal flakes in the base, for metallic paint. Use it on a metal base under a coat. Needs an own normal map. On DX9 it has no effect together with `$lusterarm` |
| `$lusterthickness` | 4 | thickness in units, up to 64. Scales the refraction offset, 0 is thin-walled |

**Layer mask.** `$lusterlayers` is one packed mask: R coat weight, G fuzz weight, B subsurface or transmission weight, A film thickness. Each is multiplied with its key. Save it as linear, like the other data maps.

Renders of all of them are in the [parameter reference](KEYS.md), and whole materials in [Recipes](RECIPES.md).

Colours are linear, as in Blender's number fields. Proxies can change every number, so a floor can get wet slowly. `luster_debug 11` shows where the layers are, and the text lists the numbers of what you look at.

A material with layers costs more than one without, on DirectX 9 about twice as much, because it has to be drawn in two steps there. Every refracting material also copies the framebuffer once, up to 12 times a frame.

The examples `carpaint`, `carbon`, `velvet`, `brushed`, `jade`, `titanium`, `frosted`, `crystal` and `bubble` are in the Material tool.

## 8. Lua API

Put this into a clientside file. No VMT is changed.

```lua
hook.Add("LusterLoaded", "myaddon", function()
    -- with the textures it has
    Luster.Add("models/props_c17/oil_drum001h", { roughness = .3, metal = .5 })

    -- with your own
    Luster.Add("brick/brickwall003a_construct", {
        normal = "myaddon/brick_n",
        arm = "myaddon/brick_arm",
        depth = 1,
    })
end)
```

| Function | |
|---|---|
| `Luster.Add(name, settings)` | marks a material. Without settings it is the same as `"$luster" "1"` |
| `Luster.Remove(name)` | takes that back |
| `Luster.Cubemap(pos, corner, corner)` | sets the parallax correction box of the `env_cubemap` at `pos`, see [10](#10-notes-for-mappers) |
| `Luster.Volume(corner, corner)` | a box indoors in which volumetric light shows, see [17](#17-volumetric-light) |
| `Luster.Laser(pos, dir, color, power, width, filter)` | a laser for this frame that refracts in glass, see [19](#19-caustics-experimental) |
| `Luster.Rain(amount)` | how wet it is outside, 0 to 1. Without a value the player's setting counts again. Client only, see [20](#20-rain-experimental) |
| hook `LusterLoaded` | runs once while the map loads, when every addon is there |

| Setting | Same as |
|---|---|
| `normal` | `$luster` |
| `normal2` | `$luster2` |
| `arm` | `$lusterarm` |
| `roughness`, `metal`, `depth` | `$lusterroughness`, `$lustermetal`, `$lusterdepth` |
| `glow`, `glowscale`, `glowbase` | `$lusterglow`, `$lusterglowscale`, `$lusterglowbase` |
| `glowtint` | `$lusterglowtint`, as a `Vector` |
| `coat_weight`, `fuzz_color` and all others from [7](#7-openpbr-layers) | the key with that name. Colours as a `Vector` |
| `angle`, `thickness`, `flakes`, `layers` | `$lusterangle`, `$lusterthickness`, `$lusterflakes`, `$lusterlayers` |

Later than that, for example from a menu, check `if Luster and Luster.Add then` and call it directly.

To find the name of a material, look at it with `luster_debug 10`.

## 9. VMT keys

| Key | Default | |
|---|---|---|
| `$luster` | none | `1`, or your normal map. `0` or nothing: Luster leaves it alone |
| `$lusterarm` | none | packed ARM map: AO, roughness, metalness, height |
| `$luster2` | none | normal map of the second texture on blended ground |
| `$lusterroughness` | by the kind of surface, or 1 with your own normal map | 0 to 1 |
| `$lustermetal` | by the kind of surface, or 0 with your own normal map | 0 to 1 |
| `$lusterdepth` | by the kind of surface, or 0 with your own normal map | normal strength, or POM depth in units |
| `$lusterglow` | none | emissive map |
| `$lusterglowscale` | 1 | |
| `$lusterglowtint` | `[1 1 1]` | |
| `$lusterglowbase` | 0 | 1: times the colour of `$basetexture` |

The keys of the layers are in [7](#7-openpbr-layers).

`$lusterarm`, `$lusterglow` and `$luster2` only count when `$luster` is a texture.

**Shaders it works with:** LightmappedGeneric, VertexLitGeneric, WorldVertexTransition, WorldTwoTextureBlend, Lightmapped_4WayBlend (first texture), LightmappedReflective, UnlitGeneric, UnlitTwoTexture, Teeth. Refract and the eye shaders get specular only.

## 10. Notes for mappers

The step-by-step guide for both editors is on its own page: [Luster in Hammer and Hammer++](HAMMER.md).

- **Place cubemaps.** Reflections come from them. Put an `env_cubemap` into every room and every different area outside, at about eye height, and run `buildcubemaps` in the game after compiling. Without them reflections are wrong or missing.
- **Reflections are parallax-corrected.** Each cubemap gets an axis-aligned box from traces to the walls around it, and the reflection vector is intersected with that box. It fits best in rooms that are boxes, with the `env_cubemap` near the middle. Where the measured box is wrong, an L-shaped room for example, give one yourself. From b46 on with a `luster_cubemap` [in Hammer](HAMMER.md#3-cubemaps), or in Lua with the position of the `env_cubemap` and two corners.

  ```lua
  hook.Add("LusterLoaded", "my_map", function()
      if game.GetMap() ~= "my_map" then return end
      Luster.Cubemap(Vector(0, 0, 64), Vector(-256, -128, 0), Vector(256, 128, 192))
  end)
  ```
- Cubemap resolution limits how sharp low roughness gets: up to 256 is used. If they are black, build them again.
- Compile with HDR if you can, and build the cubemaps in HDR as well.
- Diffuse lighting is taken from the map's lightmaps, so their quality matters most. Use a smaller lightmap scale on surfaces that are seen up close.
- Doors, lifts and other brush entities work.
- Seal the map and use areaportals. Luster culls by the game's visibility, so good vis makes it a lot cheaper.
- Your materials can be packed into the BSP as usual.

## 11. Shipping your addon

- Add Luster under **Required items** on your Workshop page, so people get it along with yours.
- Don't put a copy of Luster into your addon. Yours would stay old.
- Somebody without Luster sees your material with the normal game shader. Nothing turns pink or black.
- **Servers:** Luster has to be on the server too. Put it into the server's Workshop collection and add `resource.AddWorkshop("3865402876")` on the server, so that players download it.

## 12. Material editor

`luster_editor`, **spawn menu > Options > Visuals > Luster**, or the context menu of a prop. Edits the material under the crosshair on brushes, displacements, props and the held weapon.

- Every parameter of chapters [1](#1-quick-start) to [7](#7-openpbr-layers) with its range. Changes show at once.
- Hold **Compare** to see the material without your changes. **Reset** drops them, **Restore** brings back the ones from last time.
- **Copy VMT keys** and **Copy Lua** put the keys, or a `Luster.Add` call, on the clipboard.
- **Save VMT** writes the full material to `garrysmod/data/luster_editor/`.

Edits are local to your client and gone after a map change, unless you ship what you copied.

## 13. Debugging

Type `luster_debug 10`, look at the thing and read the text. It says what Luster made of the material, or why it left it alone:

| It says | Do this |
|---|---|
| not marked with $luster | the key is missing, or the game uses another VMT than you think. The name is in the line above |
| there is no texture ... | the path is wrong. It starts below `materials/` and has no `.vtf` |
| see-through materials need $lusterarm | add one, or use `"$luster" "1"` |
| blended ground needs $luster2 as well | add it |
| Luster can't work with the shader ... | see the list in [9](#9-vmt-keys) |
| it is $no_draw or $additive | those are left alone |
| does not work on this renderer | the game runs below DirectX 9 |

![Views](pictures/views.gif)

The other views:

| `luster_debug` | Shows |
|---|---|
| 1 | irradiance |
| 2 | environment reflection (cubemap, SSR) |
| 3 | specular |
| 4 | normals |
| 5 | roughness |
| 6 | metalness |
| 7 | height |
| 8 | coverage and shader type |
| 9 | framebuffer before Luster |
| 10 | text only |
| 11 | layer weights: red coat, green fuzz, blue subsurface or transmission |
| 0 | off |

Common mistakes:

- **Changed a VMT and nothing happens:** save it, wait a few seconds, then `luster_reload`. If a changed texture stays old, restart the game.
- **Lighting looks inverted:** the normal map uses the OpenGL convention. Invert the green channel.
- **Too glossy everywhere:** the roughness is too low, or you used a glossiness map.
- **Metal is black:** the map has no cubemaps, or base colour is black where metalness is 1.
- **Roughness or normals are off all over:** the texture was saved as sRGB instead of linear.

## 14. ConVars and performance

In the game: **spawn menu > Options > Visuals > Luster**. There are presets at the top, and you can save your own.

| Command | Default | |
|---|---|---|
| `luster` | 1 | on or off |
| `luster_strength` | 1 | specular intensity, 0 to 2 |
| `luster_relief` | 1 | normal and parallax scale, 0 to 2 |
| `luster_pcc` | 1 | parallax-corrected cubemaps, see [10](#10-notes-for-mappers) |
| `luster_lamps` | 1 | specular highlights from the lights baked into the map, 0 to 2, 0 is off |
| `luster_ssr` | 0 | screen-space reflections, see [15](#15-screen-space-reflections-experimental) |
| `luster_shadows` | 0 | shadow maps, see [16](#16-shadow-maps) |
| `luster_volumetrics` | 0 | volumetric light, see [17](#17-volumetric-light) |
| `luster_ao` | 0 | ambient occlusion, see [18](#18-ambient-occlusion) |
| `luster_caustics` | 0 | light through glass, see [19](#19-caustics-experimental) |
| `luster_rain` | 0 | wet ground, see [20](#20-rain-experimental) |
| `luster_models` | 1 | render on models: props, NPCs, players, viewmodels |
| `luster_range` | 1200 | draw distance on models in units, 200 to 5000 |
| `luster_cull` | 1 | occlusion culling |
| `luster_maps` | 1 | rain, lasers and tuning set by [map entities](HAMMER.md#4-entities), from b46 on |
| `luster_exopbr` | 1 | render materials made for ExoPBR, from the next map on |
| `luster_debug` | 0 | see above |
| `luster_reload` | | looks at every material again |
| `luster_measure` | | measures the frame time with and without Luster at your position. Takes 4 seconds, stand still |

What it costs: about 0.5 to 2 ms a frame at 1080p, measured on one PC on a map with 368 Luster materials. A map with nothing marked costs next to nothing. Luster Gallery, where everything you see is marked, takes about 4 to 10 ms, up to 12 on DirectX 9.

The lighting features come on top. Rough numbers for Luster Gallery at 1080p on the same PC: shadow maps 2 to 3 ms, volumetric light and ambient occlusion together usually under 1 ms. On DirectX 9 any of them, like SSR, needs a depth pass (`NeedsDepthPass`), so the scene is drawn once more. That pass is shared, it is paid once.

Every marked surface is rendered in an additional pass. Mark what people look at, and leave out what is tiny or far away. Lowering `luster_range` saves the most frame time.

On the first visit to a map its cubemaps are copied to `data/luster/cubemaps`, because the game drops the small mips that rough materials need. Only the ones of the last map are kept.

It works on the normal DirectX 9 game and on shaderapidx12. Linux and macOS haven't been tried.

## 15. Screen-space reflections (experimental)

`luster_ssr 1`, or **spawn menu > Options > Visuals > Luster**. Off by default.

![SSR](pictures/ssr.gif)

The reflection vector is ray marched against the depth buffer and the hit is refined with a binary search. The hit colour is blurred by roughness and distance. SSR fades out towards rough surfaces, at the edges of the screen and where the depth doesn't match, and the parallax-corrected cubemap takes over there.

- With a coat, SSR applies to the coat instead of the base.
- Like all lighting features it is a player setting, there is no VMT key for it. Tune your material with SSR off, so it looks right for everybody.
- Only what is on screen can be reflected. Thin geometry can be missed, and there is some noise.
- The cost depends on resolution and on how much of the screen is reflective: check it on your map with `luster_measure`. DX9 also needs a depth pass (`NeedsDepthPass`), so the scene is drawn once more and large maps cost more.

## 16. Shadow maps

`luster_shadows 1`, or **spawn menu > Options > Visuals > Luster > Dynamic shadows**. Off by default.

![Shadow maps](pictures/shadows.gif)

**Sun.** Four cascades around the player. Players, NPCs, props, doors and other moving things cast into the sunlight that is baked into the map. The map itself is in the shadow maps too, so nothing is darkened twice where a wall already shades it. Penumbras widen with the distance to the caster (contact hardening).

**Dynamic lights.** The ones that matter most in the picture get an omnidirectional shadow map each, and what they add behind an obstacle is taken off again. The game lets these lights shine through walls, with a shadow map they stop there. This covers `light_dynamic`, `gmod_light` and `DynamicLight()`.

**Contact shadows.** For dynamic lights a short ray through the depth buffer fills in what is too small for the shadow map, like the foot of a can.

| Command | Default | |
|---|---|---|
| `luster_shadows_strength` | 1 | opacity, 0 to 1 |
| `luster_shadows_softness` | 1 | penumbra scale, 1 is the real sun, up to 6 |
| `luster_shadows_size` | 1024 | pixels along one cascade: 512, 1024 or 2048 |
| `luster_shadows_range` | 3000 | shadow distance in units, 500 to 8000 |
| `luster_shadows_lights` | 2 | dynamic lights with a shadow map at the same time, 0 to 4 |
| `luster_shadows_contact` | 8 | length of the contact shadows in units, 0 is off |
| `luster_shadows_debug` | 0 | marks every place that is in one of these shadows |

For mappers and addon makers:

- The sun is read from `light_environment`. A map without one has no sun shadows.
- An entity whose bounding box contains the light casts no shadow from it, so a lamp model doesn't block its own bulb. A lampshade that should cast has to be its own entity.
- A moving brush entity keeps the light it was baked with. For something that turns in the sun use a model.

## 17. Volumetric light

`luster_volumetrics 1`. Needs `luster_shadows 1`.

Single scattering, ray marched at half resolution through the shadow maps. Only the sun and dynamic lights that have a shadow map are visible in the air.

It works outdoors. A place counts as outdoors when the sky is above it: the eye for the sun, the lamp itself for a dynamic light. Indoors the air is clear, except in a box that a map or addon asks for:

```lua
hook.Add("LusterLoaded", "MyMap", function()
    Luster.Volume(Vector(-256, -128, 0), Vector(256, 128, 192))
end)
```

| Command | Default | |
|---|---|---|
| `luster_volumetrics_density` | 1 | scattering density, 0 to 5 |
| `luster_volumetrics_indoors` | 0 | 1 turns it on in every room |
| `luster_volumetrics_anisotropy` | 0.6 | Henyey-Greenstein g of the sunlight. 0 is even in all directions, higher is brighter towards the sun |

## 18. Ambient occlusion

`luster_ao 1`.

![Ambient occlusion](pictures/ao.gif)

SSAO from the depth buffer at half resolution with a bilateral blur, plus one directional colour bounce from the occluders (SSDO). It is applied before reflections, so highlights aren't darkened.

| Command | Default | |
|---|---|---|
| `luster_ao_strength` | 1 | intensity, 0 to 2 |
| `luster_ao_radius` | 32 | radius in units, 4 to 96 |
| `luster_ao_bounce` | 0.5 | colour bounce, 0 is plain occlusion |

It comes on top of ambient occlusion that is already baked into the lightmaps. If corners get too dark, lower the strength.

## 19. Caustics (experimental)

`luster_caustics 1`, or 2 for dispersion.

![Caustics](pictures/caustics.jpg)

Rays from the sun and up to three lamps are traced through the triangles of a transparent prop, refracted at each side and collected in a float map for every floor or wall they land on. The colour comes from the glass, and its shadow is part of the map. The penumbra blurs it by the size of the lamp.

- It works on props whose material has `$transmission_weight`, not on glass that is part of the map.
- The rays are traced in Lua, spread over several frames, once for each place a prop comes to rest at. While it moves there are no caustics.
- Up to 10 props at once, within 900 units, and models up to 12000 triangles.
- It lands on flat surfaces. Frosted glass gives caustics as sharp as clear glass.

| Command | Default | |
|---|---|---|
| `luster_caustics_strength` | 1 | intensity, 0 to 3 |
| `luster_caustics_detail` | 64 | rays per axis, 16 to 128 |
| `luster_caustics_fog` | 0 | how much of this light the air scatters, 0 to 5, 0 is off |
| `luster_caustics_fog_glow` | 1 | multiple scattering around beams and lasers, and the light they cast on surfaces, 0 to 3 |

### Caustics in fog

![Caustics in fog and a laser through a prism](pictures/caustics_fog.gif)

`luster_caustics_fog 1` shows the refracted light on its way through the air. Needs `luster_caustics`. Each beam is a volume between four neighbouring rays and its scattering is integrated analytically in the pixel shader, so there is no ray marching and no noise. Beams start a moment after a prop has come to rest.

- The cone of light in front of the glass comes from the shadow map of the lamp, so it needs `luster_shadows 1`.
- The glow is a blurred copy of the beams in screen space. It only knows what is on screen, and it passes through walls.

### Lasers

`Luster.Laser` draws a laser for one frame. Call it every frame on the client. No setting has to be on:

```lua
hook.Add("Think", "myaddon_laser", function()
    if not (Luster and Luster.Laser) then return end
    local ply = LocalPlayer()
    if not IsValid(ply) then return end
    local pos, ent = Luster.Laser(ply:GetShootPos() - Vector(0, 0, 8), ply:GetAimVector(), Color(255, 40, 30), 1, .5, ply)
end)
```

| Argument | Default | |
|---|---|---|
| `pos`, `dir` | | start and direction, as vectors |
| `color` | white | a `Color` |
| `power` | 1 | intensity |
| `width` | 0.5 | width in units |
| `filter` | | what it passes through: an entity or a table of entities |

It returns where the laser ends and the entity it hits there. It refracts in the visible mesh of props with `$transmission_weight`, takes on the colour of the glass, and lights surfaces close to it. With `luster_caustics 2` a prism splits it into a spectrum.

Caustics in fog are inspired by [R3V](https://x.com/Michael_Moroz_/status/2138224635212620226) by Mykhailo Moroz. The code here is our own.

## 20. Rain (experimental)

`luster_rain 0.8`. 0 is dry, 1 is soaked.

Marked ground under the open sky gets darker and glossier, puddles form in the low parts of the height map, and drops make rings in them. Under a roof it stays dry. Props get wet and dry one by one.

Luster draws no falling rain and plays no sound. It is meant to go with a weather addon, which sets the amount from client Lua:

```lua
Luster.Rain(0.8) -- soaked
Luster.Rain(0)   -- dry
Luster.Rain()    -- back to the player's setting
```

`luster_rain_time` is the number of seconds until dry ground is soaked, 12 by default.

- The first time it rains on a map, the materials are loaded again to find out what lies under the sky.
- Only marked materials get wet. On a map with few of them it looks half dry.
- Glass doesn't get wet, and there are no streaks on walls.
- On DirectX 9 layered materials get wet without the drop rings.

## 21. ExoPBR compatibility

Materials made for ExoPBR work, with or without ExoPBR installed, and you don't have to change anything. The flashlight works on them too.

If ExoPBR is installed as well, Luster switches it off and draws its materials. The console says so. `luster_exopbr 0` gives them back to ExoPBR from the next map on.

## 22. Limitations

- Water, sky, sprites, particles and other addons' shaders stay as they are, apart from ExoPBR's.
- Ambient specular comes from static cubemaps. Players and props only show up with [`luster_ssr 1`](#15-screen-space-reflections-experimental).
- Static `light` and `light_spot` entities light surfaces through the lightmaps. `luster_lamps` adds their specular highlights as if each lamp were a round bulb.
- Shadow maps cover the sun and dynamic lights. Static `light` and `light_spot` entities stay baked, flashlights and `env_projectedtexture` keep the game's own shadows.
- Volumetric light needs a shadow map, so lights without one aren't visible in the air.
- Ambient occlusion, contact shadows and SSR only know what is on screen.
- There is no real-time global illumination. The colour bounce of the ambient occlusion only reaches as far as its radius.
- Analytic specular per object: the sun, one spotlight and the three strongest point lights. With layers it is two point lights.
- No OpenPBR layers on blend materials.
- From OpenPBR these are missing: `base_diffuse_roughness`, `subsurface_radius`, `transmission_depth` and scattering inside glass, dispersion, and an anisotropic coat.
- Refraction samples the framebuffer. What is off screen can't be refracted.

## Help

Questions, bugs and things you made: [Wellby Home Products on Discord](https://discord.gg/NJQppy68Z9).

The examples are made from [Poly Haven](https://polyhaven.com) assets (CC0). The layers follow [OpenPBR](https://github.com/AcademySoftwareFoundation/OpenPBR), and the fuzz uses the fits from [MaterialX](https://github.com/AcademySoftwareFoundation/MaterialX) (both Apache 2.0).
