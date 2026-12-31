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
	float4 own : TEXCOORD4;    // the place on the model before it moves. w: below 0 where a face is squeezed, above where it is stretched
	float4 across : TEXCOORD5, down : TEXCOORD6, deep : TEXCOORD7; // the camera, for the pixel shader: x, y and w on the screen of a place
};

V2P main(float4 pos : POSITION, float4 weights : BLENDWEIGHT, float4 indices : BLENDINDICES, float4 normal : NORMAL, float2 uv : TEXCOORD0,
	float2 light : TEXCOORD1, float2 next : TEXCOORD2, float4 flex : POSITION1, float3 flexNormal : NORMAL1)
{
	V2P o;
	float3 n, world, turned;
	DecompressVertex_Normal(normal, n);
	o.own = float4(pos.xyz, 0);
	#if !BRUSH
	ApplyMorph(flex, flexNormal, pos.xyz, n, o.own.w);
	#endif
	SkinPositionAndNormal(SKINNING, pos, n, weights, indices, world, turned);
	o.pos = mul(float4(world, 1), cViewProj);
	o.uv = float4(dot(float4(uv, 0, 1), cTurn[0]), dot(float4(uv, 0, 1), cTurn[1]), light);
	o.world = float4(world, dot(cEyeFar.xyz, world - cEyePos.xyz));
	o.normal = float4(turned, o.pos.z);
	float4 cx = mul(float4(1, 0, 0, 0), cViewProj), cy = mul(float4(0, 1, 0, 0), cViewProj), cz = mul(float4(0, 0, 1, 0), cViewProj), cw = mul(float4(0, 0, 0, 1), cViewProj);
	o.across = float4(cx.x, cy.x, cz.x, cw.x); o.down = float4(cx.y, cy.y, cz.y, cw.y); o.deep = float4(cx.w, cy.w, cz.w, cw.w);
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
const float4 cMaps : register(c62);     // 1 for a map with metal, roughness, occlusion, times its metal, times its occlusion. w: 1 when the map has one light for all directions here
const float4 cWeather : register(c63);  // wet, dusty, snowed on, scratched
const float4 cBlood : register(c64);    // w: how much
const float4 cDust : register(c65);     // w: how large the patches are
const float4 cBurnt : register(c66);    // how much, embers, how much of what is on the screen it reflects, how far the camera sees
const float4 cChance : register(c67);   // xy: other numbers in every picture, how strongly flakes split the light, how wide the bands are
const float4 cWarp : register(c68);    // the light warp: how much, times this, 1 when it begins on the side away from the light, w: how much it decides there instead of the shadow

sampler Base : register(s0);
sampler Bump : register(s1);
samplerCUBE Probe : register(s2);
sampler Glow : register(s3);
sampler ShadowMap : register(s4);
sampler Turned : register(s5);
sampler Cookie : register(s6);
#if PASS == 1 // each pass has one that it doesn't need
sampler Warp : register(s3);
#else
sampler Warp : register(s6);
#endif
sampler Lightmap : register(s7);
sampler Arm : register(s10);
sampler Layers : register(s11);
sampler Frame : register(s12); // with LIVE the last picture SFM made
sampler Contact : register(s13);
sampler Random : register(s15);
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
	#if WRINKLE || WEATHER
	float4 own : TEXCOORD4;
	#endif
	#if LIVE
	float4 across : TEXCOORD5; float4 down : TEXCOORD6; float4 deep : TEXCOORD7;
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

#if WEATHER
// Clouds of random numbers. Green in the texture is red of the next layer
float Noise(float3 p)
{
	float3 i = floor(p), f = p - i; f *= f * (3 - 2 * f);
	float2 two = tex2Dlod(Random, float4((i.xy + float2(37, 17) * i.z + f.xy + 0.5) / 256, 0, 0)).rg;
	return lerp(two.x, two.y, f.z);
}
float2 Dice2(float3 i) { return tex2Dlod(Random, float4((i.xy + float2(37, 17) * i.z + 0.5) / 256, 0, 0)).rg; }
// 0 to 1, most of it around the middle
float Cloud(float3 p) { return saturate((Noise(p) * 0.52 + Noise(p * 2.03 + 7.1) * 0.27 + Noise(p * 4.1 + 3.7) * 0.14 + Noise(p * 8.3 + 1.9) * 0.07 - 0.5) * 1.6 + 0.5); }
// From nothing at 0 to everywhere at 1, first where the pattern is low
float Grown(float much, float pattern, float soft) { return smoothstep(0, soft, much * (1 + soft) - pattern); }
#endif

struct Surface
{
	float3 colour, n, flat, v, f0, edge, under, along, nCoat;
	float rough, metal, nv, broad, slim, coat, coatRough, fuzz, below, prism, glint;
};

#if LAYERS
// Flakes with fine grooves send every colour another way: blue next to the shine, red furthest out, then all of it again and fainter.
// u: how far the light is from the mirrored way, along the surface. 1 is a groove of 1000 nanometres
float3 Split(float u)
{
	// what screen red, green and blue get from each wavelength: bell curves through the CIE 1931 observer, a little wider, as no two flakes have quite the same lines
	float3 first = (u * 1000 - float3(609, 541, 451)) / float3(44, 40, 36), next = (u * 500 - float3(609, 541, 451)) / float3(44, 40, 36);
	float3 c = float3(1.0, 0.8, 0.95) * (exp(-0.5 * first * first) + 0.25 * exp(-0.5 * next * next));
	c.r += 0.08 * exp(-0.5 * pow((u * 1000 - 432) / 22, 2)); // violet
	return c;
}
#endif

// c is what a white wall facing the light would show, so everything here is times pi
float3 Lit(Surface s, float3 l, float3 c, float3 through, float wide)
{
	float3 h = normalize(s.v + l);
	float nl = saturate(dot(s.n, l)), nh = saturate(dot(s.n, h)), lh = saturate(dot(l, h)), miss = Pow5(1 - lh);
	float3 f = max(s.f0 + (1 - s.f0) * miss - s.edge * lh * miss * (1 - lh), 0);
	float broad = min(s.broad + wide, 1), slim = min(s.slim + wide, 1), a2 = broad * slim, k = lh * lh * (1 - a2 * 0.25) + a2 * 0.25;
	float x = dot(s.along, h), q = x * x / (broad * broad) + max(1 - nh * nh - x * x, 0) / (slim * slim) + nh * nh;
	float3 shine = f * (nl / (4 * a2 * q * q * max(k, 0.02))) * (1 + s.f0 * s.rough * s.rough * 0.8); // the last part: what goes round between the bumps
	float3 lit = nl;
	[branch] if (cWarp.x > 0) lit = lerp(nl, tex2Dlod(Warp, float4(cWarp.z > 0 ? dot(s.n, l) * 0.5 + 0.5 : nl, 0.5, 0, 0)).rgb * cWarp.y, cWarp.x);
	float3 dull = s.colour * (1 - s.metal) * (1 - Grey(f)) * lit;
	#if LAYERS
	// light that went in elsewhere comes out here: round the edge of the shadow, and from behind
	float side = dot(s.flat, l);
	float past = max(saturate((side + 0.5) / 2.25) - saturate(side) * 0.44, 0) + 1.2 * pow(saturate(dot(s.v, -normalize(l + s.n * 0.35))), 2);
	dull = lerp(dull, dull * 0.5 + s.colour * cUnder.rgb * lit * 0.5 * (1 - s.metal), s.below);
	float3 sum = (dull + shine) * s.under * c + s.colour * cUnder.rgb * s.under * through * (past * s.below * (1 - s.metal));
	// flakes that split the light, below the coat
	float3 far_ = s.v + l; far_ -= s.nCoat * dot(far_, s.nCoat);
	sum += Split(length(far_) / cChance.w * (1 + s.glint * 0.09)) * (s.prism * (1 + s.glint * 0.8) * saturate(dot(s.nCoat, l)) * (1 - 0.1 * s.coat)) * c;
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

#if LIVE
// What a ray from here meets among the things on the screen, or else what the cubemap shows. A rough surface sends every ray elsewhere,
// and SFM's many samples of a frame make one picture of them
float3 Live(V2P i, float3 n, float3 v, float rough)
{
	float2 dice = frac(float2(dot(i.at, float2(0.7548777, 0.5698403)), dot(i.at, float2(0.4301597, 0.2451223))) + Dice(floor(i.at / 7)) + cChance.xy);
	float a = rough * rough, turn = dice.x * 6.2832, up = sqrt((1 - dice.y) / (1 + (a * a - 1) * dice.y)), side = sqrt(saturate(1 - up * up)) * 0.85;
	float3 t = normalize(cross(n, abs(n.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0))), b = cross(n, t);
	float3 r = reflect(-v, n), way = reflect(-v, normalize(t * (cos(turn) * side) + b * (sin(turn) * side) + n * up));
	if (dot(way, n) < 0.01) way = r;
	float3 sky = Seen(r, rough);
	// from here to where the ray leaves the screen, in even steps on the screen
	float4 from = float4(i.world.xyz + n * (0.02 + 0.0008 * i.world.w * cBurnt.w), 1);
	float3 p0 = float3(dot(from, i.across), dot(from, i.down), dot(from, i.deep)), d = float3(dot(way, i.across.xyz), dot(way, i.down.xyz), dot(way, i.deep.xyz));
	float reach = min(3000, d.z < 0 ? (p0.z - 1) / -d.z : 3000);
	float3 p1 = p0 + d * reach, a0 = float3(p0.xy, 1) / p0.z, a1 = float3(p1.xy, 1) / p1.z, step_ = a1 - a0;
	float2 edge = (sign(step_.xy) - a0.xy) / (abs(step_.xy) < 1e-6 ? 1e-6 : step_.xy);
	step_ *= saturate(min(edge.x, edge.y)) / 56;
	float last = p0.z, hit = 0, at_ = 0, scene = 0;
	[loop] for (int k = 0; k < 56 && hit == 0; k++)
	{
		float where_ = k + frac(dice.x * 7.3 + dice.y) + 0.02; float3 a_ = a0 + step_ * where_;
		scene = tex2Dlod(InFront, float4(a_.xy * float2(0.5, -0.5) + 0.5, 0, 0)).a * cBurnt.w;
		float now = 1 / a_.z;
		if (scene > 0 && max(now, last) > scene && min(now, last) < scene + 3 + scene * 0.02) { hit = 1; at_ = where_; }
		last = now;
	}
	[branch] if (hit > 0)
	{
		float low = max(at_ - 1, 0), high = at_;
		[loop] for (int j = 0; j < 6; j++)
		{
			float mid = (low + high) * 0.5; float3 a_ = a0 + step_ * mid;
			if (1 / a_.z > tex2Dlod(InFront, float4(a_.xy * float2(0.5, -0.5) + 0.5, 0, 0)).a * cBurnt.w) high = mid; else low = mid;
		}
		float2 place = (a0 + step_ * high).xy;
		float4 there = tex2Dlod(InFront, float4(place * float2(0.5, -0.5) + 0.5, 0, 0));
		float2 rim = saturate((1 - abs(place)) * 12);
		float sure = rim.x * rim.y * saturate(0.3 - dot(there.xyz, way) * 4) * cBurnt.z;
		float3 light = min(max(tex2Dlod(Frame, float4(place * float2(0.5, -0.5) + 0.5, 0, 0)).rgb, 0), 40) / LINEAR_LIGHT_SCALE * cAround.y;
		sky = lerp(sky, light, sure);
	}
	return sky;
}
#endif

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
		bool under = false; // and no break: the compiler makes one that never happens
		[loop] for (int k = 0; k < 65 && !under; k++)
		{
			before = h; h = HeightAt(uv, level); under = h >= line_ || line_ <= 0;
			if (!under) { line_ -= each; uv += way * each; }
		}
		float over = h - line_, below_ = line_ + each - before;
		uv -= way * each * (line_ < 1 ? saturate(over / max(over + below_, 1e-4)) : 0);
		h = HeightAt(uv, level);
		hollow = clamp(1 - (HeightAt(uv, level + 4) - h) * 1.1, 0.35, 1.08);
	}

	float4 base = tex2Dgrad(Base, uv, ux, uy), bump = tex2Dgrad(Bump, uv, ux, uy);
	#if WRINKLE
	float squeezed = saturate(-i.own.w), stretched = saturate(i.own.w), rest = 1 - squeezed - stretched;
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
	float size = rsqrt(max(max(dot(t, t), dot(b, b)), 1e-20)) * (turn < 0 ? -1 : 1); t *= size; b *= size; // the screen's down is the world's up, so turn is below 0
	float3 q = float3(bump.xy * 2 - 1, 0); q.z = sqrt(saturate(1 - dot(q.xy, q.xy)));
	s.n = normalize(t * q.x + b * q.y + s.flat * max(q.z, 0.05));
	#if PASS == 2
	return float4(s.n, i.world.w);
	#else

	s.rough *= cVarnish.w;
	float bare = 1; // what is not covered by any weather. The layers of the material are only there
	float3 embers = 0;
	#if WEATHER
	float3 place = i.own.xyz / cDust.w;
	float big = Cloud(place * 0.09), small = Cloud(place * 0.6 + 11.3), run = Noise(float3(place.xy * 0.8, place.z * 0.06) + 31.7), relief = 0, much_;
	[branch] if (cBurnt.x > 0)
	{
		much_ = Grown(cBurnt.x, big * 0.7 + small * 0.3, 0.22);
		float ragged = small * 0.7, crack = max(saturate(1 - abs(Noise(place * 0.8 + ragged + 5.3) - 0.5) * 14), saturate(1 - abs(Noise(place * 1.9 + ragged + 25.1) - 0.5) * 11) * 0.7);
		s.colour = lerp(s.colour, (s.colour * 0.06 + 0.004) * (1 + small * 1.5), much_);
		s.rough = lerp(s.rough, 0.9 - 0.3 * small, much_); s.metal *= 1 - 0.85 * much_; bare *= 1 - much_;
		relief -= (crack * 0.12 + small * 0.1) * much_;
		embers = float3(1, 0.2, 0.025) * (cBurnt.y * much_ * (crack * crack * smoothstep(0.42, 0.62, Noise(place * 0.35 + 77)) * 6 + pow(much_ * (1 - much_) * 4, 4) * 0.35));
	}
	[branch] if (cWeather.w > 0)
	{
		// planes through the model at several slants, each one cuts the surface in a line
		float cut = 0, wide = max(length(px), length(py)) / cDust.w;
		for (int k = 0; k < 4; k++)
		{
			float3 way_ = normalize(float3(sin(k * 2.1 + 0.4), cos(k * 1.7 + 1.1), sin(k * 1.3 + 2.0) * 0.8)); float often = 0.9 + k * 0.55;
			float t_ = dot(place, way_) * often + (Noise(place * 0.15 + k * 9.1) - 0.5) * 0.8, row = floor(t_), dice = Dice(float2(row, k * 7.3)), thin = 0.012 + 0.03 * dice * dice;
			float line_ = saturate((thin + wide * often - abs(t_ - row - 0.2 - 0.6 * dice)) / (wide * often + 0.004)) * saturate(thin / (wide * often) + 0.25);
			cut = max(cut, line_ * (Dice(float2(row, k * 3.1 + 50)) < cWeather.w * 1.1) * smoothstep(0.62 - 0.3 * cWeather.w, 0.72 - 0.3 * cWeather.w, Noise(place * 0.35 + float3(row * 5.7, k * 13.7, 0))));
		}
		cut *= saturate(cWeather.w * 4);
		s.colour = lerp(s.colour, lerp(s.colour * 0.6 + 0.2, s.colour * 1.15 + 0.05, s.metal), cut * 0.85); s.rough = lerp(s.rough, max(s.rough, 0.42), cut); bare *= 1 - cut; relief -= cut * 0.03;
	}
	[branch] if (cBlood.w > 0)
	{
		much_ = big * 0.5 + run * 0.3 + small * 0.2;
		float spread = cBlood.w * lerp(0.55, 1, cBlood.w), thick = Grown(spread, much_ + 0.12, 0.35); much_ = Grown(spread, much_, 0.05);
		s.colour = lerp(s.colour, cBlood.rgb * lerp(1, 0.16, thick), much_ * (0.8 + 0.2 * thick)); s.metal *= 1 - much_; s.rough = lerp(s.rough, 0.3 - 0.18 * thick, much_); bare *= 1 - much_;
		relief += much_ * 0.05 + thick * 0.06;
	}
	[branch] if (cWeather.y > 0)
	{
		much_ = Grown(cWeather.y, saturate(small * 0.45 + big * 0.2 + 0.35 * (1 - s.n.z) * (1 - cWeather.y)), 0.75) * lerp(0.25, 0.95, cWeather.y * cWeather.y); // it lies on top first
		s.colour = lerp(s.colour, cDust.rgb * (0.85 + 0.3 * small), much_); s.metal *= 1 - much_; s.rough = lerp(s.rough, 0.95, much_); bare *= 1 - much_;
	}
	[branch] if (cWeather.x > 0)
	{
		much_ = Grown(cWeather.x, big * 0.5 + run * 0.5, 0.65);
		// drops: a ball in every cell of a grid
		float3 cell = i.own.xyz * 1.15, id = floor(cell); float2 dice_ = Dice2(id + 71); float r_ = dice_.x;
		float3 off_ = cell - id - 0.5 - (float3(Dice2(id + 17), dice_.y) - 0.5) * 0.45;
		float ball = sqrt(max(r_ * r_ * 0.09 - dot(off_, off_), 0)) * (r_ > 1 - cWeather.x * 0.75) * saturate(1.3 - s.flat.z);
		float pool = much_ * saturate(s.flat.z * 4 - 2.8) * smoothstep(0.62, 0.42, big);
		s.colour = lerp(s.colour, pow(max(s.colour, 1e-4), 1.35) * 0.72, much_ * (1 - s.metal)); // light is caught in the water
		s.n = normalize(lerp(s.n, s.flat, max(much_ * 0.45, pool * 0.97)));
		s.rough = lerp(s.rough, lerp(0.13, 0.05, pool), max(much_ * 0.93, ball > 0)); relief += ball * 0.5;
	}
	[branch] if (cWeather.z > 0)
	{
		much_ = smoothstep(0, 0.22, cWeather.z * 2 - (1 - s.n.z) * 1.35 - small * 0.55 - 0.15);
		s.colour = lerp(s.colour, float3(0.58, 0.62, 0.68), much_); s.metal *= 1 - much_; s.rough = lerp(s.rough, 0.75, much_); s.n = normalize(lerp(s.n, s.flat, much_ * 0.7)); bare *= 1 - much_; embers *= 1 - much_;
		relief += much_ * (0.4 + small * 0.6);
	}
	// what stands out turns the surface
	s.n = normalize(s.n - clamp((cx * ddx(relief) + cy * ddy(relief)) / turn, -1.5, 1.5));
	#endif
	s.rough = clamp(s.rough, 0.045, 1);
	float3 bent = fwidth(s.n); s.rough = min(1, sqrt(s.rough * s.rough + min(dot(bent, bent) * 0.25, 0.2))); // no sparkle from far away
	s.f0 = lerp(cSpecular.w * cSpecular.rgb, s.colour, s.metal);
	s.edge = 17.65 * s.metal * (1 - cSpecular.rgb) * (s.f0 * 0.537 + 0.463); // metals take the colour of the shine near their edge
	s.under = 1; s.nCoat = s.n; s.coat = s.fuzz = s.below = s.prism = s.glint = 0; s.coatRough = 1;
	float solid = base.a * cColour.w, brushed = 0, glass = 0;
	#if LAYERS
	// Flakes of metal in the paint, each at a slant of its own. Never smaller than a pixel, and flatter the more of them share one
	[branch] if (cGrain.w + cChance.z > 0)
	{
		float up = max(log2(max(length(ux), length(uy)) * 2600) + 0.7, 0), step_ = floor(up); float2 cell = uv * 2600 * exp2(-step_), grain = floor(cell);
		float3 slant = float3(Dice(grain), Dice(grain + 17.3), Dice(grain + 41.7)) - 0.5;
		float one = (Dice(grain + 9.1) > 0.5 ? 0.25 + 0.75 * exp2(-up * 0.35) : 0) * saturate(1.8 - 2.6 * length(cell - grain - 0.5 - slant.yz * 0.4));
		s.n = normalize(s.n + slant * (cGrain.w * 0.45 * one)); s.rough *= 1 - 0.3 * one; s.f0 *= 1 + slant.x * cGrain.w * one * 0.9; s.glint = slant.x * 2 * one;
	}
	float4 much = tex2Dgrad(Layers, uv, ux, uy) * float4(float3(cCoat.w, cFuzz.w, cUnder.w) * bare, 1); // coat, fuzz, below, how thick the film is
	s.coat = much.x; s.prism = cChance.z * bare; brushed = cGrain.x * bare;
	s.coatRough = max(cVarnish.x, 0.01); s.nCoat = normalize(lerp(s.flat, s.n, smoothstep(0.04, 0.2, s.coatRough))); // a smooth lacquer levels itself
	float3 bentCoat = fwidth(s.nCoat); s.coatRough = min(1, sqrt(s.coatRough * s.coatRough + min(dot(bentCoat, bentCoat) * 0.25, 0.2)));
	float r2 = s.rough * s.rough, c2 = s.coatRough * s.coatRough;
	s.rough = lerp(s.rough, sqrt(sqrt(min(1, r2 * r2 + 2 * c2 * c2))), s.coat); // seen through a rough coat
	if (cGlow.w < 0) glass = much.z; else s.below = much.z; // below 0: one can see through it
	#endif
	s.nv = clamp(dot(s.n, s.v), 1e-3, 1);
	float broad = s.rough * s.rough;
	#if LAYERS
	[branch] if (cFilm.x > 0) s.f0 = lerp(s.f0, Film(s.f0, s.nv, much.w * cFilm.y, cFilm.z), cFilm.x * bare);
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
	float3 light = cMaps.w > 0 ? LightMapSample(Lightmap, i.uv.zw) * cModulate.rgb : (share.x * LightMapSample(Lightmap, b1) + share.y * LightMapSample(Lightmap, b2) + share.z * LightMapSample(Lightmap, b3)) / max(dot(share, 1), 1e-3) * cModulate.rgb;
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
	#if LIVE
		around = Live(i, s.n, s.v, s.rough);
	#else
		around = Seen(r, s.rough);
	#endif
	float closed = saturate(pow(s.nv + shade, exp2(-16 * s.rough - 1)) - 1 + shade); // Lagarde's occlusion of reflections
	color += (light * s.colour * (1 - s.metal) * (1 - Grey(back)) * shade + around * back * closed) * s.under;
	#if LAYERS
	color += light * s.colour * cUnder.rgb * s.under * (0.35 * s.below * (1 - s.metal) * shade);
	[branch] if (s.prism > 0) // the same of everything around: for each colour a ring of places
	{
		float3 flat_ = s.nCoat * dot(s.v, s.nCoat) - s.v, side = normalize(flat_ + cross(s.nCoat, float3(0.0017, 0.0023, 0.0031))), up_ = cross(s.nCoat, side), ring = 0;
		for (int k = 0; k < 3; k++)
		{
			float3 way_ = side * cos(k * 2.0944) + up_ * sin(k * 2.0944);
			for (int m = 0; m < 3; m++)
			{
				float3 to_ = flat_ + way_ * ((m == 0 ? 0.609 : m == 1 ? 0.541 : 0.451) * cChance.w);
				float over_ = 1 - dot(to_, to_);
				if (over_ > 0) ring[m] += Seen(to_ + s.nCoat * sqrt(over_), 0.45)[m];
			}
		}
		color += ring * (s.prism * 0.02 * (1 - 0.1 * s.coat) * closed);
	}
	float3 inCoat = 0;
	#if LIVE
	[branch] if (s.coat > 0) inCoat = Live(i, s.nCoat, s.v, s.coatRough);
	#else
	inCoat = Seen(reflect(-s.v, s.nCoat), s.coatRough);
	#endif
	color += inCoat * (coatBack * s.coat * (1 - s.fuzz) * contact) + light * cFuzz.rgb * (s.fuzz * contact);
	#endif
	float4 glow = tex2Dgrad(Glow, uv, ux, uy);
	color += glow.rgb * cGlow.rgb * lerp(1, base.rgb, abs(cGlow.w) - 1) * bare + embers;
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
	lamp *= lerp(1, saturate(lerp(lerp(dim, 1, cTweaks.y), dim, fall)), saturate(max(dot(s.n, L) * 10, 1 - cWarp.w)));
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
			float2 cell = (uv * turn * size + in_.xy / in_.z * cAround.w * 0.5) / (cAround.w * 0.2); cell += dot(cell, 0.366);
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
