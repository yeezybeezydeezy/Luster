// Luster for SFM: metal and roughness, parallax and the layers of OpenPBR, lit by SFM's own lights.
// Drawn once for the ambient light and what is around, then once more for every light, added on top.
#ifdef VERTEX
#include "common_vs_fxc.h"

const float4 cTurn[2] : register(SHADER_SPECIFIC_CONST_0);
const float4 cEyeFar : register(SHADER_SPECIFIC_CONST_8); // view direction / far plane

struct V2P
{
	float4 pos : POSITION;
	float4 uv : TEXCOORD0;     // zw: lightmap
	float4 world : TEXCOORD1;  // w: depth
	float4 normal : TEXCOORD2; // w: depth on the screen
	float4 atten : TEXCOORD3;  // four lights, or xy: from one lightmap to the next
	float wrinkle : TEXCOORD4; // below 0 where a face is squeezed, above where it is stretched
};

V2P main(float4 pos : POSITION, float4 weights : BLENDWEIGHT, float4 indices : BLENDINDICES, float4 normal : NORMAL, float2 uv : TEXCOORD0,
	float2 light : TEXCOORD1, float2 next : TEXCOORD2, float4 flex : POSITION1, float3 flexNormal : NORMAL1)
{
	V2P o;
	float3 n, world, turned;
	DecompressVertex_Normal(normal, n);
	o.wrinkle = 0;
	#if !BRUSH
	ApplyMorph(flex, flexNormal, pos.xyz, n, o.wrinkle);
	#endif
	SkinPositionAndNormal(SKINNING, pos, n, weights, indices, world, turned);
	o.pos = mul(float4(world, 1), cViewProj);
	o.uv = float4(dot(float4(uv, 0, 1), cTurn[0]), dot(float4(uv, 0, 1), cTurn[1]), light);
	o.world = float4(world, dot(cEyeFar.xyz, world - cEyePos.xyz));
	o.normal = float4(turned, o.pos.z);
	#if BRUSH
	o.atten = float4(next, 0, 0);
	#else
	o.atten = float4(GetVertexAttenForLight(world, 0), GetVertexAttenForLight(world, 1), GetVertexAttenForLight(world, 2), GetVertexAttenForLight(world, 3));
	#endif
	return o;
}
#else
#include "common_ps_fxc.h"
#include "common_flashlight_fxc.h"
#include "common_lightmappedgeneric_fxc.h"
#include "shader_constant_register_map.h"

const float4 cModulate : register(PSREG_DIFFUSE_MODULATION); // w: lightmap scale
const float4 cTweaks : register(PSREG_ENVMAP_TINT__SHADOW_TWEAKS);
const float3 cCube[6] : register(PSREG_AMBIENT_CUBE);
const float4 cEye : register(PSREG_EYEPOS_SPEC_EXPONENT);
const float4 cFog : register(PSREG_FOG_PARAMS);
const float4 cAtten : register(PSREG_FLASHLIGHT_ATTENUATION);
const float4 cLamp : register(PSREG_FLASHLIGHT_POSITION_RIM_BOOST);
const float4x4 cToLamp : register(PSREG_FLASHLIGHT_TO_WORLD_TEXTURE);
PixelShaderLightInfo cLights[3] : register(PSREG_LIGHT_INFO_ARRAY);
#if UBERLIGHT
const float3 cSmooth0 : register(PSREG_UBERLIGHT_SMOOTH_EDGE_0);
const float3 cSmooth1 : register(PSREG_UBERLIGHT_SMOOTH_EDGE_1);
const float3 cSmoothWidth : register(PSREG_UBERLIGHT_SMOOTH_EDGE_OOW);
const float4 cShear : register(PSREG_UBERLIGHT_SHEAR_ROUND);
const float4 cShape : register(PSREG_UBERLIGHT_AABB);
const float4x4 cToShape : register(PSREG_UBERLIGHT_WORLD_TO_LIGHT);
#endif
const float4 cPlain : register(c50);    // roughness (below 0: without the alpha of the base), metal, depth of the relief, cut out below this alpha
const float4 cColour : register(c51);   // w: how solid
const float4 cGlow : register(c52);     // tint times scale, w: 1, or 2 when the base colour counts too. Below 0 one can see through it
const float4 cSpecular : register(c53); // w: reflectance from the front
const float4 cGrain : register(c54);    // brushed, along: cosine and sine, flakes
const float4 cCoat : register(c55);     // w: how much
const float4 cVarnish : register(c56);  // roughness, reflectance from the front, darkening, w: times the roughness of the base
const float4 cFuzz : register(c57);     // w: how much
const float4 cFilm : register(c58);     // how much, thickness in nanometres, ior. w: roughness of the fuzz
const float4 cUnder : register(c59);    // below the surface, or of the glass. w: how much
const float4 cAround : register(c60);   // smallest mip of the cubemap, its strength, contact shade, thickness of glass
const float4 cRoom : register(c61);     // how much the cubemap lights the matt part, how it is turned: cosine and sine, w: how much of a cut stone
const float4 cMaps : register(c62);     // 1 for a map with metal, roughness, occlusion, times its metal, times its occlusion

sampler Base : register(s0);
sampler Bump : register(s1);
samplerCUBE Probe : register(s2);
sampler Glow : register(s3);
sampler ShadowMap : register(s4);
sampler Turned : register(s5);
sampler Cookie : register(s6);
sampler Lightmap : register(s7);
sampler Arm : register(s10);
sampler Layers : register(s11);
sampler Frame : register(s12);
sampler Contact : register(s13);
#if WRINKLE
sampler Compress : register(s8);
sampler Stretch : register(s9);
sampler BumpCompress : register(s14);
sampler BumpStretch : register(s7);
#else
sampler InFront : register(s8); // what SFM's contact shade was made from: normals and depth
#endif

struct V2P
{
	float2 at : VPOS;
	float4 uv : TEXCOORD0; float4 world : TEXCOORD1; float4 normal : TEXCOORD2; float4 atten : TEXCOORD3;
	#if WRINKLE
	float wrinkle : TEXCOORD4;
	#endif
};

float Grey(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
float Dice(float2 p) { return frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.547); }
float Pow5(float x) { float y = x * x; return y * y * x; }
float HeightAt(float2 uv, float level)
{
	#if ARM
	return cMaps.x > 0 ? tex2Dlod(Bump, float4(uv, 0, level)).a : tex2Dlod(Arm, float4(uv, 0, level)).a;
	#else
	return tex2Dlod(Bump, float4(uv, 0, level)).a;
	#endif
}
// how much of a perfect mirror is left (Karis' fit of the split sum)
float3 Mirror(float3 f0, float rough, float nv)
{
	float4 r = rough * float4(-1, -0.0275, -0.572, 0.022) + float4(1, 0.0425, 1.04, -0.04);
	float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
	return f0 * (-1.04 * a + r.z) + (1.04 * a + r.w);
}
// What a thin film sends back with what is below it (Belcour and Barla 2017: the eye's three curves, seen as waves)
float3 Film(float3 f0, float nv, float thick, float ior)
{
	float in_ = sqrt(1 - (1 - nv * nv) / (ior * ior)), way = 2 * ior * thick * in_;
	float4 wave = cos(way * float4(0.01056, 0.01407, 0.01128, 0.01388)) * exp(-way * way * float4(1.71e-7, 1.79e-7, 3.67e-7, 2.61e-7));
	float3 seen = float3(dot(wave, float4(2.276, 0.414, -1.276, -0.414)), dot(wave, float4(-0.865, -0.157, 1.979, 0.044)), dot(wave, float4(0.052, 0.009, -0.224, 1.163)));
	float a = (ior - 1) / (ior + 1); a = sqrt(a * a + (1 - a * a) * Pow5(1 - nv));
	float3 root = sqrt(min(f0, 0.98)), below = (1 + root) / (1 - root), b = (below - ior) / (below + ior), both = 2 * a * b * seen;
	return saturate((a * a + b * b + both) / (1 + a * a * b * b + both));
}
// How much of the light the fuzz sends back (Zeltner, Burley and Chiang 2022, with the fits of MaterialX)
float FuzzBack(float x, float y)
{
	float s = y * (0.0206607 + 1.58491 * y) / (0.0379424 + y * (1.32227 + y));
	float m = y * (-0.193854 + y * (-1.14885 + y * (1.7932 - 0.95943 * y * y))) / (0.046391 + y);
	float o = y * (0.000654023 + (-0.0207818 + 0.119681 * y) * y) / (1.26264 + y * (-1.92021 + y)), d = (x - m) / s;
	return saturate(exp(-0.5 * d * d) / (s * 2.5066) + o);
}

struct Surface
{
	float3 colour, n, flat, v, f0, edge, under, along, nCoat;
	float rough, metal, nv, broad, slim, coat, coatRough, fuzz, below;
};

// c is what a white wall facing the light would show, so everything here is times pi
float3 Lit(Surface s, float3 l, float3 c, float3 through, float wide)
{
	float3 h = normalize(s.v + l);
	float nl = saturate(dot(s.n, l)), nh = saturate(dot(s.n, h)), lh = saturate(dot(l, h)), miss = Pow5(1 - lh);
	float3 f = max(s.f0 + (1 - s.f0) * miss - s.edge * lh * miss * (1 - lh), 0);
	float broad = min(s.broad + wide, 1), slim = min(s.slim + wide, 1), a2 = broad * slim, k = lh * lh * (1 - a2 * 0.25) + a2 * 0.25;
	float x = dot(s.along, h), q = x * x / (broad * broad) + max(1 - nh * nh - x * x, 0) / (slim * slim) + nh * nh;
	float3 shine = f * (nl / (4 * a2 * q * q * max(k, 0.02))) * (1 + s.f0 * s.rough * s.rough * 0.8); // the last part: what goes round between the bumps
	float3 dull = s.colour * (1 - s.metal) * (1 - Grey(f)) * nl;
	#if LAYERS
	// light that went in elsewhere comes out here: round the edge of the shadow, and from behind
	float side = dot(s.flat, l);
	float past = max(saturate((side + 0.5) / 2.25) - saturate(side) * 0.44, 0) + 1.2 * pow(saturate(dot(s.v, -normalize(l + s.n * 0.35))), 2);
	dull = lerp(dull, dull * 0.5 + s.colour * cUnder.rgb * nl * 0.5 * (1 - s.metal), s.below);
	float3 sum = (dull + shine) * s.under * c + s.colour * cUnder.rgb * s.under * through * (past * s.below * (1 - s.metal));
	// the coat on it
	float nc = saturate(dot(s.nCoat, l)), hc = saturate(dot(s.nCoat, h)), a = min(s.coatRough * s.coatRough + wide, 1); a *= a;
	float d = hc * hc * (a - 1) + 1;
	sum += (cVarnish.y + (1 - cVarnish.y) * miss) * (a / (4 * d * d * max(lh * lh * (1 - a * 0.25) + a * 0.25, 0.02)) * nc * s.coat * (1 - s.fuzz)) * c;
	// the fuzz on that: a cosine pulled towards the side the eye is on
	float u = cFilm.w, p = (2.58126 * s.nv + 0.813703 * u) * u / (1 + 0.310327 * s.nv * s.nv + 2.60994 * s.nv * u);
	float o = sqrt(1 - s.nv) * (u - 1) * u * u * u / (0.0000254053 + 1.71228 * s.nv - 1.71506 * s.nv * u + 1.34174 * u * u);
	float lx = dot(l, normalize(s.v - s.n * s.nv + 1e-4)), ly = 1 - lx * lx - nl * nl, e = p * lx + o * nl;
	e = p / max(e * e + p * p * max(ly, 0) + nl * nl, 1e-4);
	return sum + cFuzz.rgb * c * (s.fuzz * e * e * nl);
	#else
	return (dull + shine) * c;
	#endif
}

float3 Seen(float3 r, float rough) { r.xy = r.x * cRoom.yz + r.y * float2(-cRoom.z, cRoom.y); return texCUBElod(Probe, float4(r, sqrt(rough) * (cAround.x - 0.5) * 1.1 - 0.2)).rgb * (ENV_MAP_SCALE * cAround.y); }

float4 main(V2P i) : COLOR
{
	float3 eye = cEye.xyz - i.world.xyz; float far = length(eye);
	Surface s;
	s.v = eye / far; s.flat = normalize(i.normal.xyz);
	if (dot(s.flat, s.v) < 0) s.flat = -s.flat;

	// which way the texture runs over the surface
	float2 uv = i.uv.xy, ux = ddx(uv), uy = ddy(uv);
	float3 px = ddx(i.world.xyz), py = ddy(i.world.xyz), cx = cross(py, s.flat), cy = cross(s.flat, px);
	float3 t = cx * ux.x + cy * uy.x, b = cx * ux.y + cy * uy.y;
	float turn = dot(px, cx); turn = abs(turn) < 1e-12 ? 1e-12 : turn;
	float level = max(0.5 * log2(max(dot(ux, ux), dot(uy, uy)) * 1048576) - 1, 0), deep = cPlain.z, hollow = 1, h = 1;
	[branch] if (deep > 0)
	{
		// along the eye's ray until it is under the surface
		float up = max(dot(s.flat, s.v), 0.15), line_ = 1, before = 1, parts = floor(lerp(64, 24, up)), each = 1 / parts;
		float2 way = float2(dot(t, -s.v), dot(b, -s.v)) * (deep / (turn * up));
		[loop] for (int k = 0; k < 65; k++)
		{
			before = h; h = HeightAt(uv, level);
			if (h >= line_ || line_ <= 0) break;
			line_ -= each; uv += way * each;
		}
		float over = h - line_, below_ = line_ + each - before;
		uv -= way * each * (line_ < 1 ? saturate(over / max(over + below_, 1e-4)) : 0);
		h = HeightAt(uv, level);
		hollow = clamp(1 - (HeightAt(uv, level + 4) - h) * 1.1, 0.35, 1.08);
	}

	float4 base = tex2Dgrad(Base, uv, ux, uy), bump = tex2Dgrad(Bump, uv, ux, uy);
	#if WRINKLE
	float squeezed = saturate(-i.wrinkle), stretched = saturate(i.wrinkle), rest = 1 - squeezed - stretched;
	base.rgb = base.rgb * rest + tex2Dgrad(Compress, uv, ux, uy).rgb * squeezed + tex2Dgrad(Stretch, uv, ux, uy).rgb * stretched;
	bump = bump * rest + tex2Dgrad(BumpCompress, uv, ux, uy) * squeezed + tex2Dgrad(BumpStretch, uv, ux, uy) * stretched;
	#endif
	clip(base.a - cPlain.w);
	#if ARM
	float4 arm = tex2Dgrad(Arm, uv, ux, uy);
	arm.rb = saturate((cMaps.x > 0 ? arm.br : arm.rb) * cMaps.zy);
	hollow *= arm.r; s.rough = arm.g; s.metal = arm.b;
	#else
	s.rough = cPlain.x < 0 ? -cPlain.x : base.a * cPlain.x; s.metal = cPlain.y;
	#endif
	s.colour = base.rgb * cColour.rgb;
	float size = rsqrt(max(max(dot(t, t), dot(b, b)), 1e-20)); t *= size; b *= size;
	float3 q = float3(bump.xy * 2 - 1, 0); q.z = sqrt(saturate(1 - dot(q.xy, q.xy)));
	s.n = normalize(t * q.x + b * q.y + s.flat * max(q.z, 0.05));
	#if PASS == 2
	return float4(s.n, i.world.w);
	#else

	s.rough = clamp(s.rough * cVarnish.w, 0.045, 1);
	float3 bent = fwidth(s.n); s.rough = min(1, sqrt(s.rough * s.rough + min(dot(bent, bent) * 0.25, 0.2))); // no sparkle from far away
	s.f0 = lerp(cSpecular.w * cSpecular.rgb, s.colour, s.metal);
	s.edge = 17.65 * s.metal * (1 - cSpecular.rgb) * (s.f0 * 0.537 + 0.463); // metals take the colour of the shine near their edge
	s.under = 1; s.nCoat = s.n; s.coat = s.fuzz = s.below = 0; s.coatRough = 1;
	float solid = base.a * cColour.w, brushed = 0, glass = 0;
	#if LAYERS
	// Flakes of metal in the paint, each at a slant of its own. Never smaller than a pixel, and flatter the more of them share one
	[branch] if (cGrain.w > 0)
	{
		float up = max(log2(max(length(ux), length(uy)) * 2600) + 0.7, 0), step_ = floor(up); float2 cell = uv * 2600 * exp2(-step_), grain = floor(cell);
		float3 slant = float3(Dice(grain), Dice(grain + 17.3), Dice(grain + 41.7)) - 0.5;
		float one = (Dice(grain + 9.1) > 0.5 ? 0.25 + 0.75 * exp2(-up * 0.35) : 0) * saturate(1.8 - 2.6 * length(cell - grain - 0.5 - slant.yz * 0.4));
		s.n = normalize(s.n + slant * (cGrain.w * 0.45 * one)); s.rough *= 1 - 0.3 * one; s.f0 *= 1 + slant.x * cGrain.w * one * 0.9;
	}
	float4 much = tex2Dgrad(Layers, uv, ux, uy) * float4(cCoat.w, cFuzz.w, cUnder.w, 1); // coat, fuzz, below, how thick the film is
	s.coat = much.x; brushed = cGrain.x;
	s.coatRough = max(cVarnish.x, 0.03); s.nCoat = normalize(lerp(s.flat, s.n, smoothstep(0.04, 0.2, s.coatRough))); // a smooth lacquer levels itself
	float3 bentCoat = fwidth(s.nCoat); s.coatRough = min(1, sqrt(s.coatRough * s.coatRough + min(dot(bentCoat, bentCoat) * 0.25, 0.2)));
	float r2 = s.rough * s.rough, c2 = s.coatRough * s.coatRough;
	s.rough = lerp(s.rough, sqrt(sqrt(min(1, r2 * r2 + 2 * c2 * c2))), s.coat); // seen through a rough coat
	if (cGlow.w < 0) glass = much.z; else s.below = much.z; // below 0: one can see through it
	#endif
	s.nv = clamp(dot(s.n, s.v), 1e-3, 1);
	float broad = s.rough * s.rough;
	#if LAYERS
	[branch] if (cFilm.x > 0) s.f0 = lerp(s.f0, Film(s.f0, s.nv, much.w * cFilm.y, cFilm.z), cFilm.x);
	broad *= sqrt(2 / (1 + (1 - brushed) * (1 - brushed))); // OpenPBR's stretch: as wide as before in all
	float nc = saturate(dot(s.nCoat, s.v)), coatBack = Mirror(cVarnish.y, s.coatRough, nc).r;
	s.fuzz = FuzzBack(s.nv, cFilm.w) * much.y;
	// what the layers above leave of the plain surface. Some of it goes round inside the coat
	float turned = lerp(coatBack, 0.65, lerp(1, s.rough, s.metal));
	s.under = lerp(1, (1 - coatBack) * pow(max(cCoat.rgb, 1e-3), 0.5 + 0.5 / sqrt(1 - (1 - nc * nc) * 0.39)), s.coat);
	s.under *= lerp(1, (1 - turned) / (1 - turned * saturate(s.colour)), s.coat * cVarnish.z) * (1 - s.fuzz);
	#endif
	s.slim = max(broad * (1 - brushed), 0.002); s.broad = max(broad, 0.002);
	s.along = t * cGrain.y + b * cGrain.z; s.along = normalize(s.along - s.n * dot(s.n, s.along) + 1e-5);
	float body = cGlow.w < 0 ? solid * (1 - glass) : 1; // how much of the colour there is to light
	s.colour *= body;

	float contact = lerp(1, tex2D(Contact, ComputeScreenPos(i.at)).r, cAround.z);
	#if !WRINKLE // a model with glass in it is missing there, and would get the shade of what is behind it
	if (abs(tex2D(InFront, ComputeScreenPos(i.at)).a - i.world.w) > i.world.w * 0.01 + fwidth(i.world.w) * 2) contact = 1;
	#endif
	float3 color = 0;
	#if PASS == 0
	#if BRUSH
	float2 b1, b2, b3;
	b1 = i.uv.zw + i.atten.xy; b2 = b1 + i.atten.xy; b3 = b2 + i.atten.xy;
	float3 share = saturate(float3(dot(q, bumpBasis[0]), dot(q, bumpBasis[1]), dot(q, bumpBasis[2]))); share *= share;
	float3 light = (share.x * LightMapSample(Lightmap, b1) + share.y * LightMapSample(Lightmap, b2) + share.z * LightMapSample(Lightmap, b3)) / max(dot(share, 1), 1e-3) * cModulate.rgb;
	#else
	float3 light = PixelShaderAmbientLight(s.n, cCube);
	#if LAYERS && LIGHTS // the map's lamps as one, there is no room for four with all the layers
	float3 from = 0, sum = 0;
	for (int l = 0; l < LIGHTS; l++)
	{
		float3 one = PixelShaderGetLightColor(cLights, l) * i.atten[l];
		sum += one; from += PixelShaderGetLightVector(i.world.xyz, cLights, l) * Grey(one);
	}
	from = normalize(from + s.n * 1e-4);
	color = Lit(s, from, sum, sum, 0.002);
	#else
	for (int l = 0; l < LIGHTS; l++)
		color += Lit(s, normalize(PixelShaderGetLightVector(i.world.xyz, cLights, l)), PixelShaderGetLightColor(cLights, l) * i.atten[l], 0, 0.002);
	#endif
	#endif
	light += Seen(s.n, 1) * cRoom.x;
	float shade = min(hollow, 1) * contact;
	float3 r = reflect(-s.v, s.n), back = Mirror(s.f0, s.rough, s.nv); back *= 1 + s.f0 * (1 / Mirror(1, s.rough, s.nv).r - 1);
	float3 around = 0;
	#if LAYERS
	[branch] if (brushed > 0) // several looks along the brushed way
	{
		for (int k = -3; k < 4; k++) around += Seen(reflect(-s.v, normalize(s.n + s.along * (k * 0.4 * s.broad))), sqrt(s.slim)) * (1 - abs(k) * 0.2);
		around /= 4.6;
	}
	else
	#endif
		around = Seen(r, s.rough);
	float closed = saturate(pow(s.nv + shade, exp2(-16 * s.rough - 1)) - 1 + shade); // Lagarde's occlusion of reflections
	color += (light * s.colour * (1 - s.metal) * (1 - Grey(back)) * shade + around * back * closed) * s.under;
	#if LAYERS
	color += light * s.colour * cUnder.rgb * s.under * (0.35 * s.below * (1 - s.metal) * shade);
	color += Seen(reflect(-s.v, s.nCoat), s.coatRough) * (coatBack * s.coat * (1 - s.fuzz) * contact) + light * cFuzz.rgb * (s.fuzz * contact);
	#endif
	float4 glow = tex2Dgrad(Glow, uv, ux, uy);
	color += glow.rgb * cGlow.rgb * lerp(1, base.rgb, abs(cGlow.w) - 1);
	#else
	float3 L = cLamp.xyz - i.world.xyz;
	float far2 = dot(L, L), away = sqrt(far2); L /= away;
	float4 at = mul(float4(i.world.xyz, 1), cToLamp);
	clip(at.w);
	float fall = saturate(dot(cAtten.xyz, float3(1, 1 / away, 1 / far2)));
	float3 lamp = tex2D(Cookie, at.xy / at.w).rgb * cFlashlightColor.rgb * fall * RemapValClamped(away, cAtten.w, 0.6 * cAtten.w, 0, 1) * contact;
	#if UBERLIGHT
	lamp *= uberlight(mul(float4(i.world.xyz, 1), cToShape).yzx, cSmooth0, cSmooth1, cSmoothWidth, cShear.xy, cShape, cShear.zw);
	#endif
	float3 through = lamp;
	#if SHADOWS
	float dim = DoFlashlightShadow(ShadowMap, Turned, at.xyz / at.w, i.at, FILTER, cTweaks, true);
	lamp *= saturate(lerp(lerp(dim, 1, cTweaks.y), dim, fall));
	#if LAYERS
	float4 in_ = mul(float4(i.world.xyz + L * 6, 1), cToLamp); // thin parts let it through, thick ones don't
	through *= DoFlashlightShadow(ShadowMap, Turned, in_.xyz / in_.w, i.at, FILTER, cTweaks, true);
	#endif
	#endif
	float high = dot(s.flat, L);
	[branch] if (deep > 0 && high > 0.02)
	{
		// from the bottom of the relief towards the light
		float2 out_ = float2(dot(t, L), dot(b, L)) / size * (deep / (turn * max(high, 0.12)));
		float dark = 0;
		[loop] for (int j = 1; j < 17; j++) dark = max(dark, HeightAt(uv + out_ * (1 - h) * j / 17.0, level) - lerp(h, 1, j / 17.0));
		lamp *= 1 - saturate(dark * 6);
	}
	color = Lit(s, L, lamp * lerp(min(hollow, 1), 1, 0.5), through, min(1.5 / max(away, 12), 0.1) * 0.1);
	#endif

	float fog = CalcPixelFogFactor(PIXEL_FOG_TYPE_RANGE, cFog, cEye.xyz, i.world.xyz, i.normal.w);
	float alpha = 1;
	#if PASS == 0 && GLASS
	float3 left = 1 - (1 - back) * s.under;
	alpha = saturate(1 - (1 - body) * (1 - Grey(back)));
	#if LAYERS
	float3 ex = -ddx(s.v), ey = -ddy(s.v);
	[branch] if (glass > 0)
	{
		// where the eye's ray comes out behind it, in pixels from here. A rough one sees many places at once
		float3 to = refract(-s.v, s.n, 0.6667) * cAround.w - s.v * far;
		to = to / max(-dot(to, s.v), 1) + s.v;
		float2 step_ = float2(dot(to, ex) / max(dot(ex, ex), 1e-12), dot(to, ey) / max(dot(ey, ey), 1e-12)); step_ *= min(1, 300 / max(length(step_), 1e-3));
		float blur = min(s.rough * s.rough * (cAround.w + 4) / far / max(length(ex), 1e-6), 120), spin = frac(52.9829 * frac(dot(i.at, float2(0.06711, 0.00584)))) * 6.2832;
		float3 behind = 0;
		[loop] for (int k = 0; k < 24; k++)
		{
			float a = k * 2.4 + spin;
			behind += tex2Dlod(Frame, float4(saturate(ComputeScreenPos(i.at + step_ + float2(cos(a), sin(a)) * (sqrt((k + 0.5) / 24) * blur))), 0, 0)).rgb;
		}
		behind *= cUnder.rgb / (24 * LINEAR_LIGHT_SCALE);
		[branch] if (cRoom.w > 0)
		{
			// a cut stone sends most of what enters back out of its front, by way of the facets at its back. Every one of them turns it elsewhere
			float root = sqrt(cSpecular.w), ior = (1 + root) / (1 - root);
			float3 in_ = refract(-s.v, s.n, 1 / ior); in_ = float3(dot(in_, t), dot(in_, b), max(-dot(in_, s.n), 0.3));
			float2 cell = (uv * abs(turn) * size + in_.xy / in_.z * cAround.w * 0.5) / (cAround.w * 0.2); cell += dot(cell, 0.366);
			float2 facet = floor(cell); cell -= facet; facet += cell.x > cell.y ? float2(0.37, 0) : float2(0, 0.61);
			float3 dice = float3(Dice(facet), Dice(facet + 17.3), Dice(facet + 41.7));
			float2 out_ = ior * ((dice.xy - 0.5) * 1.1 - in_.xy);
			float3 back_ = 0;
			for (int c = 0; c < 3; c++) // blue is bent more than red
			{
				float2 w = out_ * (1 + (c - 1) * 0.035 * (ior - 1));
				back_[c] = Seen(normalize(t * w.x + b * w.y + s.n * sqrt(max(1 - dot(w, w), 0.02))), s.rough)[c];
			}
			behind = lerp(behind, back_ * pow(max(cUnder.rgb, 0.02), 0.6 + dice.z), cRoom.w * (dice.z > 0.15 ? 0.9 : 0.3));
		}
		color += behind * (1 - left) * glass * (1 - body);
		alpha = lerp(alpha, 1, glass);
	}
	#endif
	#endif
	return FinalOutput(float4(color, alpha), fog, PIXEL_FOG_TYPE_RANGE, TONEMAP_SCALE_LINEAR, false, i.normal.w);
	#endif
}
#endif
