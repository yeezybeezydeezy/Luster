# Parameter reference

Each row changes one key and nothing else, from the lowest value on the left to the highest on the right. They are in-game renders from [Luster Gallery](https://steamcommunity.com/sharedfiles/filedetails/?id=3865641931). The parameter charts there can be edited live.

The defaults are in the [guide](README.md#7-openpbr-layers), and whole materials to start from in [Recipes](RECIPES.md).

## Base

![Roughness, plastic](pictures/keys/rough.jpg)

`$lusterroughness` or the green of `$lusterarm`. Perceptual roughness, squared for GGX. Nothing real is 0. Polished plastic is about 0.2, painted walls 0.6 to 0.9, cloth and earth above 0.9.

![Roughness, metal](pictures/keys/roughm.jpg)

The same on a metal. A mirror is 0.03, polished gold 0.1, satin 0.3, cast iron 0.6.

![Metalness](pictures/keys/metal.jpg)

`$lustermetal` or the blue of `$lusterarm`. 0 or 1, between the two only for things like dusty metal, flakes in paint or silk.

![Emissive scale](pictures/keys/glow.jpg)

`$lusterglowscale`, multiplied with the emissive map.

## Specular

![Index of refraction](pictures/keys/ior.jpg)

`$specular_ior`. Sets the dielectric F0. Leave it at 1.5 unless it is water (1.33), sapphire and ruby (1.77) or diamond (2.4). Metal ignores it.

![Specular weight](pictures/keys/spec.jpg)

`$specular_weight`. Scales the specular of dielectrics. 0.8 is good for satin vinyl.

![Specular colour](pictures/keys/speccol.jpg)

`$specular_color`. On metals the F82 tint near grazing angles.

![Anisotropy](pictures/keys/aniso.jpg)

`$specular_roughness_anisotropy`. Stretches the GGX lobe, for brushed steel, satin or vinyl records. 0.7 to 0.9 looks right.

![Anisotropy rotation](pictures/keys/angle.jpg)

`$lusterangle`, in degrees. 0 is along U, 90 along V.

## Coat

![Coat](pictures/keys/coat.jpg)

`$coat_weight`. A dielectric clearcoat over the base: lacquer, varnish, water. The base keeps its own roughness.

![Coat roughness](pictures/keys/coatr.jpg)

`$coat_roughness`. 0.03 for car lacquer and water, 0.12 for a waxed floor, 0.3 for old leather.

![Coat colour](pictures/keys/coatc.jpg)

`$coat_color`. Tints the light that passes through the coat. This is how candy paint works.

![Coat IOR](pictures/keys/coati.jpg)

`$coat_ior`. 1.33 for water, 1.5 to 1.6 for lacquer.

![Coat darkening](pictures/keys/coatd.jpg)

`$coat_darkening`. Internal reflection in the coat darkens and saturates the base, like wet stone. 0 turns that off.

## Fuzz

![Fuzz](pictures/keys/fuzz.jpg)

`$fuzz_weight`. Microfiber sheen at grazing angles: velvet, felt, dust, peach skin.

![Fuzz roughness](pictures/keys/fuzzr.jpg)

`$fuzz_roughness`. Low gives a narrow rim, high a soft veil over the whole surface.

![Fuzz colour](pictures/keys/fuzzc.jpg)

`$fuzz_color`. A colour different from the base gives two-tone silk.

## Subsurface

![Subsurface weight](pictures/keys/sss.jpg)

`$subsurface_weight`. Approximated subsurface scattering: wax, marble, milk, leaves. `$subsurface_color` is the scattering colour, usually warmer than the base.

## Thin film

![Thin film](pictures/keys/film.jpg)

`$thin_film_weight`. Thin film interference: oil, soap, heated steel.

![Film thickness](pictures/keys/filmt.jpg)

`$thin_film_thickness`, in micrometres. Sets the interference colours. 0.07 to 0.1 is heated titanium, 0.3 to 0.7 is soap and oil.

![Film IOR](pictures/keys/filmi.jpg)

`$thin_film_ior`. The larger the difference to the base IOR, the stronger the colours. On metal use 2 and more.

## Transmission

![Transmission roughness](pictures/keys/glassr.jpg)

From the green of `$lusterarm`. Rough transmission.

![Transmission thickness](pictures/keys/glasst.jpg)

`$lusterthickness`, in units. Scales the refraction offset. 4 for a pane, 16 for a sphere, 32 for a gem, 0 for thin-walled.

![Transmission colour](pictures/keys/glassc.jpg)

`$transmission_color`. Tints the transmitted light.
