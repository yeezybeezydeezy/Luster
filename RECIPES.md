# Recipes

Starting points for common materials. The numbers are from the [library](MATERIALS.md), so you can open the VMT and see the whole thing. They go together with your `$basetexture`, `$bumpmap` and `$luster`.

[Car paint](#car-paint) · [Pearl paint](#pearl-paint) · [Polished gold](#polished-gold) · [Brushed steel](#brushed-steel) · [Heated titanium](#heated-titanium) · [Varnished wood](#varnished-wood) · [Leather](#leather) · [Velvet](#velvet) · [Silk](#silk) · [Jade](#jade) · [Beeswax](#beeswax) · [Clear glass](#clear-glass) · [Frosted glass](#frosted-glass) · [Ruby](#ruby) · [Soap bubble](#soap-bubble) · [Wet ground](#wet-ground)

## Car paint

<img align="right" width="170" src="pictures/materials/candy.jpg">

Flakes in the colour and normal map, clear lacquer on top. The metal is what makes the flakes sparkle.

```
"$lustermetal" "0.75"
"$lusterroughness" "0.34"
"$coat_weight" "1"
"$coat_roughness" "0.03"
```

[`candy.vmt`](luster_library/materials/luster_library/candy.vmt)

<br clear="right">

## Pearl paint

<img align="right" width="170" src="pictures/materials/pearlpaint.jpg">

A thin film below the lacquer. Change the thickness for other colours.

```
"$lustermetal" "0"
"$lusterroughness" "0.38"
"$thin_film_weight" "0.55"
"$thin_film_thickness" "0.36"
"$thin_film_ior" "2.0"
"$coat_weight" "1"
"$coat_roughness" "0.03"
```

[`pearlpaint.vmt`](luster_library/materials/luster_library/pearlpaint.vmt)

<br clear="right">

## Polished gold

<img align="right" width="170" src="pictures/materials/gold.jpg">

The colour does the rest: bright, about (255, 200, 100).

```
"$lustermetal" "1"
"$lusterroughness" "0.1"
```

[`gold.vmt`](luster_library/materials/luster_library/gold.vmt)

<br clear="right">

## Brushed steel

<img align="right" width="170" src="pictures/materials/brushedsteel.jpg">

The normal map has the fine scratches, and the roughness is in the alpha of `$basetexture`.

```
"$lustermetal" "1"
"$specular_roughness_anisotropy" "0.9"
```

[`brushedsteel.vmt`](luster_library/materials/luster_library/brushedsteel.vmt)

<br clear="right">

## Heated titanium

<img align="right" width="170" src="pictures/materials/titanium.jpg">

The alpha of `$lusterlayers` makes the film thicker towards the hot end.

```
"$lustermetal" "1"
"$thin_film_weight" "1"
"$thin_film_thickness" "0.09"
"$thin_film_ior" "2.4"
"$specular_roughness_anisotropy" "0.7"
```

[`titanium.vmt`](luster_library/materials/luster_library/titanium.vmt)

<br clear="right">

## Varnished wood

<img align="right" width="170" src="pictures/materials/parquet.jpg">

A floor, so it has a little parallax too.

```
"$coat_weight" "0.8"
"$coat_roughness" "0.12"
```

[`parquet.vmt`](luster_library/materials/luster_library/parquet.vmt)

<br clear="right">

## Leather

<img align="right" width="170" src="pictures/materials/leather.jpg">

Worn leather has a soft shine on top of a dull body.

```
"$lustermetal" "0"
"$lusterroughness" "0.5"
"$coat_weight" "0.45"
"$coat_roughness" "0.28"
```

[`leather.vmt`](luster_library/materials/luster_library/leather.vmt)

<br clear="right">

## Velvet

<img align="right" width="170" src="pictures/materials/velvetred.jpg">

Very rough, all the light comes from the fuzz.

```
"$lustermetal" "0"
"$lusterroughness" "0.95"
"$fuzz_weight" "1"
"$fuzz_color" "[0.8 0.16 0.26]"
"$fuzz_roughness" "0.35"
```

[`velvetred.vmt`](luster_library/materials/luster_library/velvetred.vmt)

<br clear="right">

## Silk

<img align="right" width="170" src="pictures/materials/silk.jpg">

A bit of metal, a stretched shine and a little fuzz.

```
"$lustermetal" "0.35"
"$lusterroughness" "0.32"
"$specular_roughness_anisotropy" "0.8"
"$specular_color" "[1 0.92 0.8]"
"$fuzz_weight" "0.3"
"$fuzz_color" "[0.9 0.75 0.6]"
```

[`silk.vmt`](luster_library/materials/luster_library/silk.vmt)

<br clear="right">

## Jade

<img align="right" width="170" src="pictures/materials/jade.jpg">

Marble, wax and soap work the same way with another colour.

```
"$lustermetal" "0"
"$lusterroughness" "0.28"
"$subsurface_weight" "1"
"$subsurface_color" "[0.7 1 0.6]"
"$coat_weight" "0.8"
"$coat_roughness" "0.06"
```

[`jade.vmt`](luster_library/materials/luster_library/jade.vmt)

<br clear="right">

## Beeswax

<img align="right" width="170" src="pictures/materials/beeswax.jpg">

```
"$lustermetal" "0"
"$lusterroughness" "0.42"
"$subsurface_weight" "1"
"$subsurface_color" "[1 0.66 0.2]"
"$coat_weight" "0.3"
"$coat_roughness" "0.2"
```

[`beeswax.vmt`](luster_library/materials/luster_library/beeswax.vmt)

<br clear="right">

## Clear glass

<img align="right" width="170" src="pictures/materials/crystal.jpg">

Needs `$lusterarm` and an alpha of about 10 in `$basetexture`.

```
"$translucent" "1"
"$lusterthickness" "16"
"$transmission_weight" "1"
```

[`crystal.vmt`](luster_library/materials/luster_library/crystal.vmt)

<br clear="right">

## Frosted glass

<img align="right" width="170" src="pictures/materials/frosted.jpg">

The same with a rough `$lusterarm`.

```
"$translucent" "1"
"$transmission_color" "[0.8 0.95 0.92]"
"$lusterthickness" "8"
"$transmission_weight" "1"
```

[`frosted.vmt`](luster_library/materials/luster_library/frosted.vmt)

<br clear="right">

## Ruby

<img align="right" width="170" src="pictures/materials/ruby.jpg">

Best on a cut stone with flat faces.

```
"$translucent" "1"
"$specular_ior" "1.77"
"$transmission_color" "[1 0.05 0.1]"
"$lusterthickness" "32"
"$transmission_weight" "1"
```

[`ruby.vmt`](luster_library/materials/luster_library/ruby.vmt)

<br clear="right">

## Soap bubble

<img align="right" width="170" src="pictures/materials/bubble.jpg">

No thickness, so it doesn't bend.

```
"$translucent" "1"
"$specular_ior" "1.33"
"$thin_film_weight" "1"
"$thin_film_thickness" "0.42"
"$thin_film_ior" "1.8"
```

[`bubble.vmt`](luster_library/materials/luster_library/bubble.vmt)

<br clear="right">

## Wet ground

<img align="right" width="170" src="pictures/materials/mud.jpg">

The red of `$lusterlayers` says where the water is.

```
"$lustermetal" "0"
"$lusterroughness" "0.8"
"$coat_weight" "1"
"$coat_roughness" "0.03"
"$coat_ior" "1.33"
```

[`mud.vmt`](luster_library/materials/luster_library/mud.vmt)

<br clear="right">

# How to

## Make a dry floor wet

1. Take a floor that has `$lusterarm` with height.
2. Add water: `"$coat_weight" "1"`, `"$coat_roughness" "0.03"`, `"$coat_ior" "1.33"`.
3. That is wet all over. For puddles make a `$lusterlayers` map: copy the height map, invert it, and raise the contrast until only the low places are white. Put that into red. Leave a little grey everywhere else, about 0.25, so the rest looks damp.
4. Where the water stands, make the normal map flat (128, 128, 255) and the colour a third darker.

`luster_library/world/cobble_wet` and `slate_wet` are made this way.

## Let it change by itself

Proxies work on every number of the layers and on the glow. This lets a floor get wet and dry again:

```
"Proxies"
{
    "Sine"
    {
        "resultvar" "$coat_weight"
        "sinemin" "0"
        "sinemax" "1"
        "sineperiod" "60"
    }
}
```

## Change it from Lua

A key that is in the VMT can be changed on the client while the game runs:

```lua
local mat = Material("mymap/floor")
hook.Add("Think", "myrain", function()
    mat:SetFloat("$coat_weight", math.min(1, (CurTime() - rainStarted) / 30))
end)
```

This works for the layers, `$lusterglowscale` and `$lusterglowtint`, those are read every frame. The key has to be in the VMT already, even if it is 0. Colours need `SetVector`. After changing anything else run `luster_reload`.

## One model, several materials

Give every part its own material in Blender and one VMT each. Luster looks at each of them by itself, so a helmet can have painted, leather and glass parts. See the helmet in the library, it has nine VMTs.

Use one texture set for as much of the model as you can. Every extra material is drawn on its own.

## Weapons

- View models work like everything else, and so does the world model.
- Keep them duller than you think. A roughness below 0.25 on the whole gun looks like plastic when it fills a third of the screen. Keep the low values for edges and polished parts.
- Always add `$bumpmap` as well, so the gun looks right for people without Luster.

## Take it from Blender

Principled BSDF and Luster mean the same things:

| Principled BSDF | Luster |
|---|---|
| Base Color | `$basetexture` |
| Metallic, Roughness | blue and green of `$lusterarm` |
| IOR | `$specular_ior` |
| Anisotropic | `$specular_roughness_anisotropy`. Set `$lusterangle` by eye |
| Subsurface Weight | `$subsurface_weight` |
| Transmission Weight | `$transmission_weight` |
| Coat Weight, Roughness, IOR, Tint | `$coat_weight`, `$coat_roughness`, `$coat_ior`, `$coat_color` |
| Sheen Weight, Roughness, Tint | `$fuzz_weight`, `$fuzz_roughness`, `$fuzz_color` |
| Emission Color, Strength | `$lusterglow`, `$lusterglowscale` |
| Thin Film Thickness, IOR | `$thin_film_thickness` (nanometres divided by 1000), `$thin_film_ior` |

Bake the normal map with **Y** set to **-Y**, that is the DirectX kind.
