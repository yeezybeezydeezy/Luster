# Luster

PBR materials for Garry's Mod: roughness, metal, parallax depth, occlusion and glow, and the layers of OpenPBR: clear coat, fuzz, brushed metal, light below the surface, thin films and glass that bends. On maps, props, people, weapons and glass. Players only subscribe [on the Workshop](https://steamcommunity.com/sharedfiles/filedetails/?id=3865402876), there is nothing else to install.

Luster is a framework. It changes nothing by itself: a material gets it when you mark it.

![Off and on](pictures/hero.gif)

The quickest way to see what it can do is [Luster Gallery](https://steamcommunity.com/sharedfiles/filedetails/?id=3865641931), a map with 174 materials. Look at one to read its keys, press **R** to change them with sliders, and copy them into your own VMT.

**More pages**

- [Material library](MATERIALS.md): 190 materials to download, with a picture of each
- [What every key looks like](KEYS.md): every number from low to high
- [Recipes](RECIPES.md): car paint, velvet, wet ground, glass and others to copy, and how to do common things

**Contents**

1. [Your first material](#1-your-first-material)
2. [With your own maps](#2-with-your-own-maps)
3. [Making the textures](#3-making-the-textures)
4. [Parallax depth](#4-parallax-depth)
5. [Glow](#5-glow)
6. [Glass, fences and blended ground](#6-glass-fences-and-blended-ground)
7. [Layers: coat, fuzz, film and more](#7-layers-coat-fuzz-film-and-more)
8. [Materials that aren't yours (Lua)](#8-materials-that-arent-yours-lua)
9. [All keys](#9-all-keys)
10. [For mappers](#10-for-mappers)
11. [Releasing your addon](#11-releasing-your-addon)
12. [When something doesn't work](#12-when-something-doesnt-work)
13. [Settings and speed](#13-settings-and-speed)
14. [Addons made for ExoPBR](#14-addons-made-for-exopbr)
15. [What it can't do](#15-what-it-cant-do)

The `example` folder has materials for every case below. They come with Luster: look in **spawn menu > Luster** and in the **Material tool** under `luster_example`.

## 1. Your first material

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

Luster uses the textures that are already there. Roughness and metal come from `$surfaceprop`, the bumps from `$bumpmap`, or from the picture if there is none. Without a `$surfaceprop` it goes by words in the material's name, like "brick" or "metal".

Change what you don't like:

```
"$lusterroughness" "0.6"    // 0 mirror, 1 dull
"$lustermetal" "0"          // 0 or 1, rarely anything between
"$lusterdepth" "1"          // only how strong the bumps are here. 0 is none
```

There is no parallax this way. It needs a real height map, see [4](#4-parallax-depth).

## 2. With your own maps

This is how you get the best result:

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
| `$basetexture` | colour | colour | colour | as usual. Without `$lusterarm`: roughness |
| `$luster` | normal X | normal Y | normal Z | height, white is high |
| `$lusterarm` | occlusion | roughness | metal | height |

- With `$lusterarm` the height is taken from **its** alpha, and `$lusterroughness` and `$lustermetal` do nothing.
- Without `$lusterarm` the roughness is the alpha of `$basetexture` times `$lusterroughness`, and `$lustermetal` counts for the whole material.
- `$bumpmap` is optional, but use it. With it the game lights the bumps too, and the material still looks fine for somebody without Luster.

## 3. Making the textures

Most PBR sites and programs give you a colour, a normal, a roughness, a metal, an occlusion and a height picture. You need two or three textures out of that:

1. **Colour**: save as it is.
2. **Normal**: use the **DirectX** version. If you only have the OpenGL one, invert its green channel.
3. **ARM**: put occlusion into red, roughness into green, metal into blue. Some sites have this ready made, called "ARM" or "ORM". No metal picture? Fill blue with black, or with white if all of it is bare metal. No occlusion? Fill red with white.
4. **Height**, only for parallax: put it into the alpha of the ARM texture.

Save them as VTF, for example with VTFEdit:

| | Colour | Normal | ARM |
|---|---|---|---|
| Format | DXT1, or DXT5 if it has an alpha | DXT5 | DXT1, or DXT5 with height |
| Mipmaps | yes | yes | yes |
| Flags | none | Normal Map | none |
| sRGB | the default | **off** | **off** |

Good to know:

- Sizes have to be powers of two: 512, 1024, 2048.
- A glossiness or smoothness picture is roughness inverted.
- The colour should have no light and shadow painted into it.
- Bare metal is bright in the colour texture. Black metal looks broken in every PBR shader.
- When an alpha channel is used, make sure your program doesn't throw away the colour where the alpha is black.

## 4. Parallax depth

Needs a height map: in the alpha of `$lusterarm`, or in the alpha of `$luster` when there is no `$lusterarm`.

```
"$lusterdepth" "2"          // how deep black lies, in units
```

A player is 72 units tall. Start low: 0.3 to 0.5 for metal plates and tiles, 1 to 2 for brick, 2 to 4 for rough stone. If the surface swims when you walk past, it is too deep.

Stretch the height map over the whole range from black to white first, or most of the depth is wasted.

![Brick](pictures/brick.jpg)

## 5. Glow

Needs `$lusterarm`.

```
"$lusterglow"      "mymodel/body_glow"  // colour. The alpha says how much the tint counts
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

Glow doesn't light up what is around it. Use a light for that.

![Glow](pictures/glow.gif)

## 6. Glass, fences and blended ground

**Glass.** `"$luster" "1"` is enough for a `$translucent` pane that is called glass or window, or has the `$surfaceprop` glass. With your own maps it needs `$lusterarm` as well, because the alpha of `$basetexture` already says how clear it is.

**Fences and grates.** `$alphatest` works without anything extra.

**Blended ground** (`WorldVertexTransition`). With `"$luster" "1"` it works as it is. With your own maps both textures need one, each with its height in the alpha:

```
"$luster"  "mymap/dirt_n"
"$luster2" "mymap/rock_n"
```

`$lusterarm` isn't used on blended ground. The roughness is the alpha of `$basetexture` and `$basetexture2`.

## 7. Layers: coat, fuzz, film and more

Roughness and metal are enough for most things. For the rest there are the layers of [OpenPBR](https://academysoftwarefoundation.github.io/OpenPBR/), the open standard that Blender, MaterialX and others use or are close to. The keys have the same names and mean the same, so numbers from there can be copied.

![Layers](pictures/layers.gif)

Add them to any material that has `$luster`. This is car paint:

```
"$lustermetal" "0.6"
"$coat_weight" "1"
"$coat_roughness" "0.03"
```

**Coat.** Lacquer, varnish, wet ground.

| Key | Default | |
|---|---|---|
| `$coat_weight` | 0 | how much of it there is |
| `$coat_roughness` | 0 | |
| `$coat_color` | `[1 1 1]` | colour of what shines through it |
| `$coat_ior` | 1.6 | higher reflects more. Water is 1.33 |
| `$coat_darkening` | 1 | what is under a coat looks darker and richer. 0 turns that off |

**Fuzz.** Velvet, felt, dust.

| Key | Default | |
|---|---|---|
| `$fuzz_weight` | 0 | |
| `$fuzz_color` | `[1 1 1]` | |
| `$fuzz_roughness` | 0.5 | low: only a thin edge |

**The shine itself.**

| Key | Default | |
|---|---|---|
| `$specular_weight` | 1 | less makes it duller, metal stays as it is |
| `$specular_color` | `[1 1 1]` | on metal it is the colour near the edge |
| `$specular_ior` | 1.5 | how strongly it reflects from the front. Water 1.33, diamond 2.4 |
| `$specular_roughness_anisotropy` | 0 | brushed metal: the shine gets long and narrow |
| `$lusterangle` | 0 | which way it gets long, in degrees. 0 is along the width of the texture |

**Light below the surface.** Wax, jade, leaves, skin. For things that aren't see-through.

| Key | Default | |
|---|---|---|
| `$subsurface_weight` | 0 | |
| `$subsurface_color` | `[1 1 1]` | colour of the light that comes out, times `$basetexture` |

**Thin film.** Oil, soap, heated metal.

| Key | Default | |
|---|---|---|
| `$thin_film_weight` | 0 | |
| `$thin_film_thickness` | 0.5 | in micrometres, 0 to 1. This picks the colours |
| `$thin_film_ior` | 1.4 | 1.2 to 2.6. The further from the material's own, the stronger the colours |

**Glass that bends or blurs.** For `$translucent` materials. With your own maps the roughness blurs what is behind it. The alpha of `$basetexture` should be low but not 0, about 0.04 (10 of 255).

| Key | Default | |
|---|---|---|
| `$transmission_weight` | 0 | |
| `$transmission_color` | `[1 1 1]` | |
| `$lusterthickness` | 4 | how thick it is in units, up to 64. More bends more, 0 doesn't bend |

**Only in some places.** `$lusterlayers` is a map for all of them: red is the coat, green the fuzz, blue the light below the surface (or the glass), alpha how thick the film is. Each one times its key. Save it without sRGB, like the other maps.

Pictures of all of them from low to high are in [What every key looks like](KEYS.md), and whole materials in [Recipes](RECIPES.md).

Colours are linear, as in Blender's number fields. Proxies can change every number, so a floor can get wet slowly. `luster_debug 11` shows where the layers are, and the text lists the numbers of what you look at.

A material with layers costs more than one without, on DirectX 9 about twice as much, because it has to be drawn in two steps there. Each glass that bends also copies the picture once, up to 12 a frame.

The examples `carpaint`, `carbon`, `velvet`, `brushed`, `jade`, `titanium`, `frosted`, `crystal` and `bubble` are in the Material tool.

## 8. Materials that aren't yours (Lua)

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
| hook `LusterLoaded` | runs once while the map loads, when every addon is there |

| Setting | Same as |
|---|---|
| `normal` | `$luster` |
| `normal2` | `$luster2` |
| `arm` | `$lusterarm` |
| `roughness`, `metal`, `depth` | `$lusterroughness`, `$lustermetal`, `$lusterdepth` |
| `glow`, `glowscale`, `glowbase` | `$lusterglow`, `$lusterglowscale`, `$lusterglowbase` |
| `glowtint` | `$lusterglowtint`, as a `Vector` |
| `coat_weight`, `fuzz_color` and all others from [7](#7-layers-coat-fuzz-film-and-more) | the key with that name. Colours as a `Vector` |
| `angle`, `thickness`, `layers` | `$lusterangle`, `$lusterthickness`, `$lusterlayers` |

Later than that, for example from a menu, check `if Luster and Luster.Add then` and call it directly.

To find the name of a material, look at it with `luster_debug 10`.

## 9. All keys

| Key | Default | |
|---|---|---|
| `$luster` | none | `1`, or your normal map. `0` or nothing: Luster leaves it alone |
| `$lusterarm` | none | occlusion, roughness, metal, height |
| `$luster2` | none | normal map of the second texture on blended ground |
| `$lusterroughness` | by the kind of surface, or 1 with your own normal map | 0 to 1 |
| `$lustermetal` | by the kind of surface, or 0 with your own normal map | 0 to 1 |
| `$lusterdepth` | by the kind of surface, or 0 with your own normal map | strength of the bumps, or depth in units |
| `$lusterglow` | none | glow map |
| `$lusterglowscale` | 1 | |
| `$lusterglowtint` | `[1 1 1]` | |
| `$lusterglowbase` | 0 | 1: times the colour of `$basetexture` |

The keys of the layers are in [7](#7-layers-coat-fuzz-film-and-more).

`$lusterarm`, `$lusterglow` and `$luster2` only count when `$luster` is a texture.

**Shaders it works with:** LightmappedGeneric, VertexLitGeneric, WorldVertexTransition, WorldTwoTextureBlend, Lightmapped_4WayBlend (first texture), LightmappedReflective, UnlitGeneric, UnlitTwoTexture, Teeth. Refract and the eye shaders get a clear shine on top.

## 10. For mappers

- **Place cubemaps.** Reflections come from them. Put an `env_cubemap` into every room and every different area outside, at about eye height, and run `buildcubemaps` in the game after compiling. Without them reflections are wrong or missing.
- Bigger cubemaps give sharper mirrors: up to 256 wide is used. If they are black, build them again.
- Compile with HDR if you can, and build the cubemaps in HDR as well.
- Luster reads the map's own light, so good lightmaps matter more than anything else. A smaller lightmap scale helps on surfaces that people see up close.
- Doors, lifts and other brush entities work.
- Seal the map and use areaportals. Luster leaves out what the game says can't be seen, so good visibility makes it a lot quicker.
- Your materials can be packed into the BSP as usual.

## 11. Releasing your addon

- Add Luster under **Required items** on your Workshop page, so people get it along with yours.
- Don't put a copy of Luster into your addon. Yours would stay old.
- Somebody without Luster sees your material with the normal game shader. Nothing turns pink or black.
- **Servers:** Luster has to be on the server too. Put it into the server's Workshop collection and add `resource.AddWorkshop("3865402876")` on the server, so that players download it.

## 12. When something doesn't work

Type `luster_debug 10`, look at the thing and read the text. It says what Luster made of the material, or why it left it alone:

| It says | Do this |
|---|---|
| not marked with $luster | the key is missing, or the game uses another VMT than you think. The name is in the line above |
| there is no texture ... | the path is wrong. It starts below `materials/` and has no `.vtf` |
| see-through materials need $lusterarm | add one, or use `"$luster" "1"` |
| blended ground needs $luster2 as well | add it |
| Luster can't work with the shader ... | see the list in [9](#9-all-keys) |
| it is $no_draw or $additive | those are left alone |
| does not work on this renderer | the game runs below DirectX 9 |

![Views](pictures/views.gif)

The other views:

| `luster_debug` | Shows |
|---|---|
| 1 | light |
| 2 | reflections |
| 3 | highlights |
| 4 | bumps |
| 5 | roughness |
| 6 | metal |
| 7 | depth |
| 8 | what is covered, and how |
| 9 | the picture before Luster |
| 10 | only the text |
| 11 | layers: red coat, green fuzz, blue light below the surface or glass |
| 0 | off |

Common mistakes:

- **Changed a VMT and nothing happens:** save it, wait a few seconds, then `luster_reload`. If a changed texture stays old, restart the game.
- **The light comes from the wrong side:** the normal map is an OpenGL one. Invert the green channel.
- **Everything looks wet:** the roughness is too low, or you used a glossiness map.
- **Metal is black:** the map has no cubemaps, or the colour texture is black where the metal is.
- **Roughness or bumps look off all over:** the texture was saved as sRGB.

## 13. Settings and speed

In the game: **spawn menu > Options > Visuals > Luster**.

| Command | Default | |
|---|---|---|
| `luster` | 1 | on or off |
| `luster_strength` | 1 | reflections, 0 to 2 |
| `luster_relief` | 1 | bumps and depth, 0 to 2 |
| `luster_models` | 1 | also on props, people and weapons |
| `luster_range` | 1200 | how far away models still get it, 200 to 5000 |
| `luster_cull` | 1 | leave out what is behind walls |
| `luster_exopbr` | 1 | draw materials made for ExoPBR, from the next map on |
| `luster_debug` | 0 | see above |
| `luster_reload` | | looks at every material again |

What it costs: about 0.5 to 2 ms a frame at 1080p, measured on one PC on a map with 368 Luster materials. A map with nothing marked costs next to nothing. Luster Gallery, where everything you see is marked, takes about 4 to 10 ms, up to 12 on DirectX 9.

Every marked surface is drawn a second time. So mark what people look at, and leave out what is tiny or far away. A shorter `luster_range` is the quickest way to more frames.

On the first visit to a map its cubemaps are copied to `data/luster/cubemaps`, because the game leaves out the small sizes that rough things need. Only the ones of the last map are kept.

It works on the normal DirectX 9 game and on shaderapidx12. Linux and macOS haven't been tried.

## 14. Addons made for ExoPBR

They work, with or without ExoPBR installed, and you don't have to change anything. The flashlight works on them too.

If ExoPBR is installed as well, Luster switches it off and draws its materials. The console says so. `luster_exopbr 0` gives them back to ExoPBR from the next map on.

## 15. What it can't do

- Water, sky, sprites, particles and other addons' shaders stay as they are, apart from ExoPBR's.
- Reflections come from cubemaps. They don't show players or props.
- It adds no new shadows. Light and shadow are the game's own.
- Each thing gets highlights from the sun, one spotlight and three round lights, the ones that light it most. With layers it is two round lights.
- No layers on blended ground.
- From OpenPBR these are missing: `base_diffuse_roughness`, `subsurface_radius`, `transmission_depth` and scattering inside glass, dispersion, and an anisotropic coat.
- Glass bends what is on the screen. What is outside of it can't be seen in the glass.

## Help

Questions, bugs and things you made: [Wellby Home Products on Discord](https://discord.gg/NJQppy68Z9).

The examples are made from [Poly Haven](https://polyhaven.com) assets (CC0). The layers follow [OpenPBR](https://github.com/AcademySoftwareFoundation/OpenPBR), the fuzz uses the fits from [MaterialX](https://github.com/AcademySoftwareFoundation/MaterialX) (both Apache 2.0), and [Remix Plus](https://github.com/RemixPlus/remix-plus) was the inspiration.
