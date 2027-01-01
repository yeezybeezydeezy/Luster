"""The settings of Luster's lights, named as in Blender. build.py writes them into the plugin as well."""
import collections

KINDS = ("Point", "Sun", "Spot", "Area, rectangle", "Area, ellipse")
BALLS, AREAS, ALL = (0, 2), (3, 4), (0, 1, 2, 3, 4)

# key: group, label, lowest, highest, default, help, which kinds have it
KEYS = collections.OrderedDict([
    ("$lightkind", ("Light", "Kind", 0, 4, 0, "", ())),
    ("$lightpower", ("Light", "Power", 0, 2000, 100, "In watts, as Blender counts them: 100 lights a small room", (0, 2, 3, 4))),
    ("$lightstrength", ("Light", "Strength", 0, 20, 3, "1 is a dull day, 5 is bright sun", (1,))),
    ("$lightexposure", ("Light", "Exposure", -10, 10, 0, "In stops: each one is twice as bright", ALL)),
    ("$lightred", ("Colour", "Red", 0, 1, 1, "", ALL)),
    ("$lightgreen", ("Colour", "Green", 0, 1, 1, "", ALL)),
    ("$lightblue", ("Colour", "Blue", 0, 1, 1, "", ALL)),
    ("$lightusetemperature", ("Colour", "Use temperature", 0, 1, 0, "How much of the colour of the temperature is mixed in", ALL)),
    ("$lighttemperature", ("Colour", "Temperature", 1000, 15000, 6500, "1900 candle, 2700 light bulb, 5500 noon, 6500 white, 10000 blue sky", ALL)),
    ("$lightradius", ("Shape", "Radius", 0, 100, 4, "In units, 39 are a metre. Large ones have soft shadows and wide highlights", BALLS)),
    ("$lightangle", ("Shape", "Angle", 0, 90, 0.526, "How large the sun is in the sky, in degrees. Larger ones have softer shadows", (1,))),
    ("$lightwidth", ("Shape", "Width", 0.1, 1000, 40, "In units", AREAS)),
    ("$lightheight", ("Shape", "Height", 0.1, 1000, 40, "In units", AREAS)),
    ("$lightspotsize", ("Shape", "Cone", 1, 179, 45, "In degrees", (2,))),
    ("$lightspotblend", ("Shape", "Soft edge of the cone", 0, 1, 0.15, "", (2,))),
    ("$lightsoftfalloff", ("Shape", "Soft falloff", 0, 1, 1, "Keeps what is very close from being far too bright", BALLS)),
    ("$lightnormalize", ("Light", "Same power for every size", 0, 1, 1, "0 makes larger ones brighter", ALL)),
    ("$lightdiffuse", ("Influence", "Diffuse", 0, 4, 1, "", ALL)),
    ("$lightspecular", ("Influence", "Highlights", 0, 4, 1, "", ALL)),
    ("$lightvolume", ("Influence", "Fog", 0, 4, 1, "How much it lights the fog of the render settings", ALL)),
    ("$lightbounce", ("Influence", "Bounce light", 0, 4, 1, "How much of it goes on to other surfaces, and is seen in mirrors", ALL)),
    ("$lightshadow", ("Influence", "Shadow", 0, 1, 1, "", ALL)),
    ("$lightdistance", ("Influence", "Ends at", 0, 10000, 0, "In units. 0 for no end, as in the real world", (0, 2, 3, 4))),
])
