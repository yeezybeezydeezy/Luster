-- Examples: three props in the spawn menu and fourteen materials in the Material tool
AddCSLuaFile()
for _, n in ipairs({ "simple", "brick", "plate", "glow", "glass", "carpaint", "carbon", "velvet", "brushed", "jade", "titanium", "frosted", "crystal", "bubble" }) do list.Add("OverrideMaterials", "luster_example/" .. n) end
if SERVER then return end
hook.Add("PopulatePropMenu", "Luster", function()
    local t = {}
    for i, n in ipairs({ "wine_barrel_01", "barrel_01", "boombox" }) do t[i] = { type = "model", model = "models/luster_props/" .. n .. ".mdl" } end
    spawnmenu.AddPropCategory("luster", "Luster", t, "icon16/contrast.png")
end)
