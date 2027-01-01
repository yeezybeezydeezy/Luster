-- Puts the materials into the Material tool and the models into the spawn menu
AddCSLuaFile()
for _, n in ipairs({
	"candy", "flip", "pearlpaint", "bigflake", "wrap", "hammertone", "chipped", "chrome", "blackchrome", "brushedsteel",
	"engineturned", "copper", "verdigris", "damascus", "goldleaf", "zinc", "meteorite", "rosegold", "gunmetal", "titanium",
	"anodised", "bismuth", "oilslick", "beetle", "nacre", "holofoil", "labradorite", "opal", "dragon", "malachite",
	"lapis", "tigereye", "obsidian", "terrazzo", "burl", "kintsugi", "carbon", "forged", "jade", "carrara",
	"alabaster", "sealingwax", "snow", "soap", "lava", "circuit", "hexgrid", "galaxy", "crystal", "frosted",
	"ice", "seaglass", "honey", "bubble", "uranium", "velvetred", "velvetteal", "silk", "shotsilk", "denim",
	"tartan", "sequins", "brocade", "leather", "burlap", "felt", "ruby", "emerald", "sapphire", "amethyst",
	"citrine", "diamond", "candyblue", "chameleon", "blackpearl", "copperflake", "stealth", "crackle", "flames", "splatter",
	"camo", "racing", "hydro", "truck", "gold", "castiron", "rust", "tread", "knurl", "mercury",
	"chainmail", "mokume", "foil", "engraved", "spun", "casehardened", "bronze", "peacock", "morpho", "disc",
	"rainbowobsidian", "aura", "bornite", "petrol", "scarab", "pinkpearl", "marquina", "agate", "checker", "redgranite",
	"rosequartz", "zebrano", "oak", "inlay", "urushi", "delft", "tortoise", "jelly", "milk", "beeswax",
	"saltlamp", "coral", "ivory", "watermelon", "orange", "moonstone", "peppermint", "plasma", "embers", "neon",
	"runes", "code", "toxic", "gridlines", "deepsea", "moltengold", "starlines", "cobalt", "bottle", "smoked",
	"cranberry", "dichroic", "fluted", "hammeredglass", "seeded", "stained", "houndstooth", "leopard", "corduroy", "knit",
	"satin", "lame", "fleece", "quilted", "tweed", "pythonskin", "hivis", "aquamarine", "topaz", "peridot",
	"garnet", "blackdiamond", "alexandrite", "viper", "crocodile", "strawberry", "golfball", "basketball", "mud", "dryearth",
	"sandripples", "moss", "bark", "tyre", "stone", "brick", "cobble", "cobble_wet", "slate_wet", "mosaic",
	"granite", "parquet", "oak_veneer", "concrete", "slabs", "cast", "boards", "gravel", "brass", "iron",
}) do list.Add("OverrideMaterials", "luster_library/" .. n) end
if SERVER then return end
hook.Add("PopulatePropMenu", "LusterLibrary", function()
	local t = {}
	for i, n in ipairs({ "ball", "drape", "gem", "prism", "seat", "helmet", "exhaust", "decanter", "candles" }) do t[i] = { type = "model", model = "models/luster_show/" .. n .. ".mdl" } end
	spawnmenu.AddPropCategory("luster_library", "Luster Library", t, "icon16/palette.png")
end)
