# Luster in Hammer and Hammer++

How to build a map with Luster's materials and entities. [Back to the guide](README.md)

![The example map in Hammer++](pictures/hammer/editor.jpg)

| Part | Needs |
| --- | --- |
| Materials, cubemaps, compiling | any version of Luster |
| The entities in `luster.fgd` | **Luster b46 or newer.** The Workshop version shows its number with `luster_debug 1`. On an older one the map loads and the entities do nothing |

Hammer shows a plain preview: base texture, normal map and translucency. Specular, parallax, coat and the other layers are only rendered in the game.

## 1. Install

1. Subscribe to [Luster](https://steamcommunity.com/sharedfiles/filedetails/?id=3865402876), to see the result in the game.
2. Download [luster_library.zip](https://github.com/yeezybeezydeezy/Luster/releases/latest/download/luster_library.zip) and unzip the folder into `GarrysMod/garrysmod/addons`, so that there is a `garrysmod/addons/luster_library/materials`. Hammer, Hammer++ and the compilers read unpacked folders in there. They don't read Workshop subscriptions or `.gma` files, so your own materials have to be unpacked too.
3. Download [luster.fgd](hammer/luster.fgd) and put it into `GarrysMod/bin`, next to `garrysmod.fgd`.
4. In the editor: **Tools > Options > Game Configurations**, press **Add** next to the list of game data files, pick `luster.fgd`, and restart the editor. Keep `garrysmod.fgd` in the list.

**Hammer** is `GarrysMod/bin/hammer.exe` or `GarrysMod/bin/win64/hammer.exe`. **Hammer++** is a [separate download](https://ficool2.github.io/HammerPlusPlus-Website/download.html) and goes into `GarrysMod/bin`. It keeps a game configuration of its own, so add the FGD there as well if you use both. Use the build 8873 hotfix of 29 December 2026 or later: older ones don't start with the current main branch of Garry's Mod.

## 2. Materials

Type `luster` into **Keywords** in the texture browser. With a comma you can narrow it down: `luster,glass`, `luster,metal`, `luster,cloth`, `luster,scans`. The names are in the [material library](MATERIALS.md).

![Keywords in the texture browser](pictures/hammer/browser.jpg)

- On brushes and displacements use the ones in `luster_library/world/`. The others are for models.
- Scanned materials are 2048 pixels wide. At the default scale of 0.25 they are 512 units wide, which is too large for most of them. Brick looks right at about 0.04, floors and concrete at 0.06 to 0.09.
- For your own materials, add `"%keywords" "luster,yourmap"` to the VMT and they are found the same way.
- Glass is translucent in the preview and has no refraction. Make panes `func_detail` or a brush entity, because translucent brushes don't block visibility anyway.

## 3. Cubemaps

Put an `env_cubemap` into every room and every different area outside, at about eye height. Reflections are parallax-corrected: each cubemap has a box, and the reflection is projected onto it. Without further help the box is measured with traces, which fits rectangular rooms.

Where it doesn't fit, such as an L-shaped room or one with large pillars, use a `luster_cubemap`:

1. Make a brush that fills the room, textured with `tools/toolstrigger`. Its sides should lie on the walls, the floor and the ceiling.
2. **Tie to Entity** (Ctrl+T) and choose `luster_cubemap`.

Every `env_cubemap` inside gets that box. An L-shaped room takes two brushes, each with its own `env_cubemap`. If a brush has no cubemap in it, the game's console says so and where.

![Reflections in the example's hall](pictures/hammer/hall.jpg)

## 4. Entities

Entities can't turn on shadows, volumetric light or anything else that costs much. That stays with each player, in **Options > Visuals > Luster**. `luster_maps 0` also lets a player ignore the rain, the lasers and the tuning of a map.

`luster_volume`, `luster_rain` and `luster_laser` have the inputs `Enable`, `Disable` and `Toggle`, a **Start Disabled** setting, and the outputs `OnEnabled` and `OnDisabled`.

### luster_cubemap (brush)

The parallax box described above. Read from the map file, so it has no inputs.

### luster_volume (brush)

Indoors, volumetric light is only visible inside of these. Outdoors it works without. Seen by players who turned on volumetric light, and it needs the sun or a dynamic light, for example an `env_projectedtexture`. The light of a normal `light` is baked and doesn't show in the air.

### luster_rain

Wets Luster materials under the open sky: puddles, darker ground and drop rings. It draws no falling rain and plays no sound, so combine it with `func_precipitation` and `ambient_generic`. Its position doesn't matter. With several, the strongest one that is on counts.

| Key | Input | Default | |
| --- | --- | --- | --- |
| Amount | `SetAmount` | 0.8 | 0 is dry, 1 is soaked |
| Soak Time | `SetSoakTime` | 12 | seconds until dry ground is soaked |

![Before and after](pictures/hammer/rain.jpg)

### luster_laser

A beam in the direction of its angles, until it hits something. Glass props with a Luster material refract it, and a prism splits it for players with `luster_caustics 2`. It is only visual: no damage, no trigger. It can be parented.

| Key | Input | Default | |
| --- | --- | --- | --- |
| Color | `SetColor` | 255 40 25 | |
| Power | `SetPower` | 1 | intensity |
| Width | `SetWidth` | 0.5 | in units |

On DirectX 9, refraction needs a depth pass. The entity doesn't force one: it stays a straight beam until the player has shadows, ambient occlusion, volumetric light or screen-space reflections on.

![Keys of luster_laser](pictures/hammer/laser.jpg)
![A laser through the prism, with caustics on 2](pictures/hammer/prism.jpg)

### luster_settings

One per map, optional. Multiplies what the player has set.

| Key | Input | Default | |
| --- | --- | --- | --- |
| Volumetric Density | `SetDensity` | 1 | times `luster_volumetrics_density` |
| Highlights From Baked Lights | `SetLamps` | 1 | times `luster_lamps` |

The flags say which lighting the map was made with. A player who has it off gets one line in the chat that says where the settings are.

## 5. Example map

[luster_example.vmf](hammer/luster_example.vmf) has one of each: a hall and a wing that form an L, a laser on a prism, and a yard that gets wet. The red button toggles the laser, the blue one next to the door the rain. It needs the library from step 1.

## 6. Compile

1. Compile with the normal VBSP, VVIS and VRAD. Luster needs no special compiler or parameters. `-both -final` on VRAD gives HDR and the better lightmaps.
2. Lower the **lightmap scale** of surfaces that are seen up close, to 8 for example. Diffuse light comes from the lightmaps.
3. Start the map in the game and build the cubemaps for both kinds of light. `buildcubemaps` writes them into the BSP:

   ```
   mat_hdr_level 2
   map yourmap
   buildcubemaps
   mat_hdr_level 0
   map yourmap
   buildcubemaps
   ```

4. Set `mat_hdr_level 2` again and restart the game.

Seal the map and use areaportals. Luster culls by the game's visibility.

## 7. Release

- Add Luster under **Required items** on the Workshop page of your map.
- Pack the materials and models you used into the BSP, with the packing option of your compile tool or BSPZIP, or put them into the map's addon. Players don't have `luster_library`. The library is free to use in maps, and every VMT has to come with all textures it names, including the ones in `$luster` and `$lusterarm`.
- Don't pack Luster itself.
- Without Luster, people see the map with the normal shaders. The console prints `Attempted to create unknown entity type luster_...` once for each entity, and nothing else happens.
- **Servers** need Luster too, for the entities: see [Shipping your addon](README.md#11-shipping-your-addon).
