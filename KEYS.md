# What every key looks like

Each row changes one key and nothing else, from the lowest value on the left to the highest on the right. They are pictures from the game, taken in [Luster Gallery](https://steamcommunity.com/sharedfiles/filedetails/?id=3865641931). There you can walk along the shelves and change every number with a slider.

The defaults are in the [guide](README.md#7-layers-coat-fuzz-film-and-more), and whole materials to start from in [Recipes](RECIPES.md).

## The basics

![Roughness, plastic](pictures/keys/rough.jpg)

How sharp the shine is. Nothing real is 0. Polished plastic is about 0.2, painted walls 0.6 to 0.9, cloth and earth above 0.9.

![Roughness, metal](pictures/keys/roughm.jpg)

The same on metal, where it matters most. A mirror is 0.03, polished gold 0.1, satin 0.3, cast iron 0.6.

![Metal](pictures/keys/metal.jpg)

0 or 1. Between the two only for things like dusty metal, flakes in paint or silk.

![Glow](pictures/keys/glow.jpg)

Times the glow map.

## The shine itself

![Index of refraction](pictures/keys/ior.jpg)

How much a surface reflects when you look straight at it. Leave it at 1.5 unless it is water (1.33), sapphire and ruby (1.77) or diamond (2.4). Metal ignores it.

![Reflection strength](pictures/keys/spec.jpg)

Turns the shine down on things that aren't metal. 0.8 is good for satin vinyl.

![Edge colour of metal](pictures/keys/speccol.jpg)

On metal: the colour near the edge.

![Brushed](pictures/keys/aniso.jpg)

Stretches the shine, like on brushed steel, satin or a record. 0.7 to 0.9 looks right.

![Brush direction](pictures/keys/angle.jpg)

Which way it is stretched, in degrees. 0 is along the width of the texture, 90 along its height.

## Coat

![Coat](pictures/keys/coat.jpg)

A second, clear layer on top: lacquer, varnish, water. The surface below keeps its own roughness.

![Coat roughness](pictures/keys/coatr.jpg)

0.03 for car lacquer and water, 0.12 for a waxed floor, 0.3 for old leather.

![Coat colour](pictures/keys/coatc.jpg)

The colour of what shines through. This is how candy paint works.

![Coat refraction](pictures/keys/coati.jpg)

1.33 for water, 1.5 to 1.6 for lacquer. More reflects more.

![Coat darkening](pictures/keys/coatd.jpg)

What is under a coat looks darker and richer, like a wet stone. 0 turns that off.

## Fuzz

![Fuzz](pictures/keys/fuzz.jpg)

Tiny fibres that catch the light at the edge: velvet, felt, dust, peach skin.

![Fuzz roughness](pictures/keys/fuzzr.jpg)

Low is a thin bright edge, high is a soft veil over everything.

![Fuzz colour](pictures/keys/fuzzc.jpg)

A colour of its own makes two colour silk.

## Below the surface

![Below the surface](pictures/keys/sss.jpg)

Light that goes in and comes out somewhere else: wax, marble, milk, leaves. `$subsurface_color` is the colour it comes out with, usually warmer than the surface.

## Thin film

![Thin film](pictures/keys/film.jpg)

A layer thinner than a hair that splits light into colours: oil, soap, heated steel.

![Film thickness](pictures/keys/filmt.jpg)

This picks the colours. 0.07 to 0.1 is heated titanium, 0.3 to 0.7 is soap and oil.

![Film refraction](pictures/keys/filmi.jpg)

The further it is from the material's own index, the stronger the colours. On metal use 2 and more.

## Glass

![Glass, roughness](pictures/keys/glassr.jpg)

From the green of `$lusterarm`. Blurs what is behind it.

![Glass, thickness](pictures/keys/glasst.jpg)

How much it bends. 4 for a pane, 16 for a ball, 32 for a gem. 0 doesn't bend.

![Glass, colour](pictures/keys/glassc.jpg)

`$transmission_color`, the colour of the glass.
