# Render settings

Everything on the **Render** tab of the window. Press **Turn on** first, for this shot or for all of them. Every setting is then also a slider of the animation set **Render**, to be keyed there. **Turn off** takes all of it out again.

There are two ways to render. **Fast, like Eevee** is for working in the viewport. **Path traced, like Cycles** follows light for every pixel and takes several times as long. A look changes several settings at once. Pick one, press **Use**, and adjust it from there. Settings with keys of their own stay as they are.

SFM only exports with 8, 16, 32 and so on samples. 32 with denoising is a good start.

### Denoising

| Setting | Key | Range | Default | |
|---|---|---|---|---|
| Strength | `$denoise` | 0 to 3 | 0.4 | Smooths the noise of the samples and leaves edges and textures alone. It measures how much every pixel still changes, so it does less the more samples there are |
| Single bright points | `$fireflies` | 0 to 1 | 0 | Tones down points far brighter than all around them, before the samples are mixed. Glitter and flakes lose some of theirs too |
| Stop when clean | `$enough` | 0 to 4 | 1 | Exports leave out samples that would change nothing any more, which can be most of them. This is how far off a pixel may be, in steps of 255. 0 takes every sample |

### Engine

Looks: Fast, like Eevee, Path traced, like Cycles.

| Setting | Key | Range | Default | |
|---|---|---|---|---|
| Path traced | `$engine` | 0 to 1 | 0 | 0 is fast: a quarter of the rays for bounce light, which is enough when it is smoothed. 1 follows light for every pixel, and lights what mirrors show with bounce light too |
| Bounces | `$bounces` | 1 to 3 | 1 | How often light goes on from one surface to the next. More of them fill dark corners and take longer |
| Light of glowing things | `$glowing` | 0 to 20 | 1 | What shines by itself in the map lights what is around it |

The rays need SFM's ambient occlusion to be on. To hide the effect itself, set its strength to 0 on the camera. They see up to 400,000 triangles of models: above that, the heaviest are left out of reflections and bounce light.

### Lights

Sun, point, spot and area lights with the units of Blender, in the **Lights** tab. Each is an animation set of its own: SFM's manipulators move and turn it, and every setting is a slider that can have keyframes.

- **Add** puts a light where the viewport looks from, shining where it looks. It switches Render on for the shot, as the lights need it
- **Aim** waits for a click on what the light should shine at. **Place** waits for a click on a wall, floor or ceiling and puts the light in front of it, facing away
- **Power** is in watts and a sun's **Strength** in watts for each square metre, as in Blender. Sizes are in SFM's units, of which 39.37 are a metre
- **Influence** sets how much a light gives to colours, highlights, fog and bounce light, and can switch off its shadow
- Shadows are as soft as the light is large. Every sample asks for one place on each light, so large lights want 64 samples or more
- Up to 64 lights shine in a shot. An exact copy in the same place as another doesn't count twice
- The lights are not seen themselves, only what they shine on

Measured next to EEVEE in Blender 5.3, the picture is 0.5 to 3% brighter for each kind of light.

### Bounce light

| Setting | Key | Range | Default | |
|---|---|---|---|---|
| Strength | `$bounce` | 0 to 4 | 1 | Light goes on from what it falls on and takes its colour along. Rays look for it in the whole map, also behind the camera |
| Saturation | `$bouncesaturation` | 0 to 3 | 1 |  |
| Shade in corners | `$bounceshade` | 0 to 1 | 0.3 | Darkens where things are close to each other. SFM's own ambient occlusion counts as well |
| Size of the shade | `$bounceshadesize` | 1 to 200 | 20 | In units |
| Smoothing | `$bouncesmooth` | 0 to 1 | 0.5 | Takes out the noise of the rays. Textures stay sharp, as only the light is smoothed |
| Only the light | `$onlybounce` | 0 to 1 | 0 | To see what the settings do |

### Contact shadows

| Setting | Key | Range | Default | |
|---|---|---|---|---|
| Strength | `$contact` | 0 to 1 | 1 | Small shadows where things touch or nearly do, which the shadows of lamps are too coarse for. For every lamp that casts shadows, on everything |
| Length | `$contactreach` | 0.5 to 100 | 10 | In units. Long ones miss what is not on the screen |
| Thickness | `$contactthickness` | 0.1 to 50 | 3 | How thick things are taken to be. Lower it if there are shadows where none should be |

### Reflections

Looks: None, Polished floor, Waxed floor, Mirror floor, Damp, After the rain, In the rain, Everything varnished.

| Setting | Key | Range | Default | |
|---|---|---|---|---|
| Strength | `$reflect` | 0 to 1 | 0 | Rays look for what is mirrored in the whole map, also behind the camera. SFM's own maps and models mirror as well. |
| Luster materials | `$reflectmaterials` | 0 to 1 | 1 | Rays also look for what Luster's own materials mirror, each with its own roughness, metal and coat. 0 leaves them the cubemap they have |
| Straight ahead | `$reflectahead` | 0 to 1 | 0.08 | How much is mirrored where the camera looks right at a surface. All of them mirror more at a flat angle. 0.04 is varnish, 1 is a mirror |
| Roughness | `$reflectrough` | 0 to 1 | 0.25 | 0 is as clear as glass |
| Only floors | `$reflectfloors` | 0 to 1 | 1 | Leaves out all that doesn't face up |
| Flatten floors | `$reflectflat` | 0 to 1 | 0 | Takes the bumps out of what floors mirror |
| Follow the texture | `$reflecttexture` | 0 to 1 | 0.5 | Dark parts like gaps between tiles mirror less |
| Sky | `$reflectaround` | 0 to 4 | 1 | How bright the sky is where it is mirrored. It is the sky of the map |
| Wet ground | `$wet` | 0 to 1 | 0 | Darker and shinier, as after rain |
| Puddles | `$puddles` | 0 to 1 | 0 | How much of the ground is under water |
| Size of the puddles | `$puddlesize` | 10 to 1000 | 90 | In units |
| Raindrops | `$ripples` | 0 to 1 | 0 | Rings of drops falling into the puddles |
| Only the reflections | `$onlyreflect` | 0 to 1 | 0 | To see what the settings do |

### Fog

Looks: None, Hazy room, Smoke, Thick fog, Mist on the ground, Dusty light, Under water.

| Setting | Key | Range | Default | |
|---|---|---|---|---|
| Thickness | `$fog` | 0 to 20 | 0 | Fog all through the scene that lamps shine into, with beams and the shadows of everything in them. 1 is a hazy room, 5 is thick |
| Light of lamps | `$foglamps` | 0 to 10 | 1 | How bright the beams are |
| Own brightness | `$fogbrightness` | 0 to 1 | 0.02 | Light in the fog from everywhere. Raise it for daylight, as only lamps light the fog |
| Tint hue | `$foghue` | 0 to 360 | 210 | 0 red, 60 yellow, 120 green, 240 blue |
| Tint | `$fogtint` | 0 to 1 | 0 | How much of that colour |
| Forward scattering | `$fogforward` | -0.9 to 0.9 | 0.4 | Above 0 beams are brightest when they come towards the camera, as in real fog |
| Ground | `$fogground` | -4000 to 4000 | 0 | Height in the map above which it gets thinner |
| Height | `$fogheight` | 0 to 2000 | 0 | How far above the ground a third of it is left. 0 for fog that is as thick everywhere |
| Clouds | `$fogclouds` | 0 to 1 | 0 | How uneven it is. Seen in the beams of lamps |
| Size of the clouds | `$fogcloudsize` | 5 to 1000 | 60 | In units |
| Wind | `$fogwind` | -200 to 200 | 8 | How fast the clouds move, in units per second |
| How far | `$fogreach` | 100 to 30000 | 6000 | There is none further away than this, so the sky stays |
| Steps | `$fogsteps` | 4 to 64 | 16 | More have less noise in the viewport and take longer. Exports with many samples are smooth with few |

### Glow

Looks under **Bloom**, which also set the rays and some of the lens: Natural, Subtle, Dream, Haze, Anamorphic, Star filter, Neon night, Old lens. SFM's own bloom settings do nothing in a shot that has this.

| Setting | Key | Range | Default | |
|---|---|---|---|---|
| Strength | `$bloomstrength` | 0 to 2 | 0.35 | How bright the glow is |
| Threshold | `$bloomthreshold` | 0 to 4 | 0.8 | What is darker than this doesn't glow. 1 is white, lamps and glints are far above it. At 0 everything glows a little, like in fog |
| Soft start | `$bloomsoftness` | 0 to 1 | 0.7 | How gently the glow sets in around the threshold |
| Size | `$bloomsize` | 0 to 1 | 0.5 | From a thin edge to the whole picture |
| Mix of sizes | `$bloomspread` | 0 to 1 | 0.6 | 0 is one size only. Higher has a bright middle and a wide, faint rim at once, as in a real lens |
| Stretch | `$bloomstretch` | -1 to 1 | 0 | Above 0 it is wide, below 0 it is tall |
| Saturation | `$bloomsaturation` | 0 to 2 | 1 |  |
| Tint hue | `$bloomhue` | 0 to 360 | 30 | 0 red, 60 yellow, 120 green, 240 blue |
| Tint | `$bloomtint` | 0 to 1 | 0 | How much of that colour |
| Colour spread | `$bloomrainbow` | 0 to 1 | 0.15 | Red reaches further out than blue |
| Brightest | `$bloomlimit` | 1 to 100 | 30 | Lights count as no brighter than this. Lower it if small lamps glow too much |
| Steadiness | `$bloomsteady` | 0 to 4 | 0.5 | Keeps tiny glints from flickering |

### Rays

| Setting | Key | Range | Default | |
|---|---|---|---|---|
| Strength | `$rays` | 0 to 2 | 0 | Rays out of every light, like a star filter |
| Lines | `$rayscount` | 1 to 8 | 2 | 1 is a single line through the light, 2 a cross, 3 a star of six |
| Length | `$rayslength` | 0 to 1 | 0.4 |  |
| Angle | `$raysangle` | 0 to 180 | 45 | 0 is level |
| Threshold | `$raysthreshold` | 0 to 8 | 1 | What is darker than this has none. It counts on top of the threshold of the glow |
| Tint hue | `$rayshue` | 0 to 360 | 210 | 0 red, 60 yellow, 120 green, 240 blue |
| Tint | `$raystint` | 0 to 1 | 0 | How much of that colour |
| Colour spread | `$raysrainbow` | 0 to 1 | 0.3 | Ends in other colours than it starts |

### Lens

| Setting | Key | Range | Default | |
|---|---|---|---|---|
| Ghosts | `$ghosts` | 0 to 1 | 0 | Reflections inside the lens, across the middle of the picture from each light |
| Ghost distance | `$ghostsspread` | 0.2 to 2 | 1 |  |
| Halo | `$halo` | 0 to 1 | 0 | A ring from strong lights |
| Halo size | `$halosize` | 0.2 to 1.5 | 0.8 |  |
| Colour fringes | `$flarerainbow` | 0 to 1 | 0.5 | How far the colours of ghosts and halo part |
| Dirt | `$dirt` | 0 to 2 | 0 | Specks and smears that show where the glow falls on them |
| Dirt size | `$dirtsize` | 0.2 to 4 | 1 |  |
| Vignette | `$vignette` | 0 to 2 | 0 | Darker corners |
| Fringing | `$fringe` | 0 to 1 | 0 | Red and blue part towards the corners |
| Distortion | `$distortion` | -1 to 1 | 0 | Above 0 the picture bulges like through a wide lens, below 0 it is pinched |
| Sharpness | `$sharpen` | 0 to 2 | 0 |  |
| Grain | `$grain` | 0 to 1 | 0 | Of film, strongest in the middle tones. Another one in every frame |
| Grain size | `$grainsize` | 0.5 to 4 | 1.2 | In pixels of a picture 1080 high |

### Picture

| Setting | Key | Range | Default | |
|---|---|---|---|---|
| Exposure | `$exposure` | -3 to 3 | 0 | In stops |
| Highlight roll-off | `$rolloff` | 0 to 1 | 0.4 | Bright parts run softly into white where SFM cuts them off. 0 cuts them off as well |
| Highlights to white | `$rollwhite` | 0 to 1 | 0.3 | Very bright colours lose their colour, as on film |
| Black bars | `$bars` | 0 to 3 | 0 | The shape of the picture, width by height: 2.39 for cinema, 1.33 for old television. 0 for none |
| Only the bloom | `$onlybloom` | 0 to 1 | 0 | To see what the settings do |

### Colour

A LUT is a `.cube` file, opened with **Open...** on the tab.

Looks: As it is, AgX, AgX, punchy, Cinema, Print film, Cold night, Hot desert, Bleached, Black and white.

| Setting | Key | Range | Default | |
|---|---|---|---|---|
| AgX | `$agx` | 0 to 1 | 0 | The view Blender uses. Bright colours turn to white the way they do on film and nothing clips. Raise the exposure a little with it |
| LUT strength | `$lut` | 0 to 1 | 1 | How much of the LUT, if there is one. It comes after all else in this group |
| Film contrast | `$film` | 0 to 1 | 0 | Deeper shadows and richer middle tones |
| Temperature | `$temperature` | -1 to 1 | 0 | Below 0 cold, above 0 warm |
| Green to pink | `$greenpink` | -1 to 1 | 0 |  |
| Contrast | `$contrast` | -1 to 1 | 0 |  |
| Saturation | `$saturation` | 0 to 2 | 1 |  |
| Vibrance | `$vibrance` | -1 to 1 | 0 | Saturation for dull colours only |
| Blacks | `$blacks` | -1 to 1 | 0 | Above 0 they are faded, below 0 crushed |
| Middle tones | `$middles` | -1 to 1 | 0 |  |
| Shadow hue | `$shadowhue` | 0 to 360 | 215 | 0 red, 60 yellow, 120 green, 240 blue |
| Shadow tint | `$shadowtint` | 0 to 1 | 0 |  |
| Highlight hue | `$lighthue` | 0 to 360 | 35 | 0 red, 60 yellow, 120 green, 240 blue |
| Highlight tint | `$lighttint` | 0 to 1 | 0 |  |
