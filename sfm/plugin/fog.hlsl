// Fog that the lamps of the scene light, with their shadows in it
#include "common_ps_fxc.h"
#include "common_flashlight_fxc.h"
sampler Picture : register(s0);
sampler Front : register(s1);   // normals in the world, distance ahead
sampler Gathered : register(s2);  // what was gathered from the lamps, half as large
sampler Clouds : register(s3);
sampler Shadow : register(s4);
sampler Cookie : register(s5);
float4 across : register(c0);   // axes of the camera. w: what turns places on the screen into places
float4 up : register(c1);
float4 back : register(c2);
float4 lens : register(c3);     // middle of the screen, how far it sees, steps
float4 eye : register(c4);      // where the camera is, how far there is fog
float4 a : register(c5);        // thickness, height of its ground, how much higher until a third is left, how much of the light goes on ahead
float4 b : register(c6);        // clouds, their size, dice
float4 c : register(c7);        // where the clouds have moved, size of a texel of the shadows
float4 tint : register(c8);     // of the fog, how bright it is by itself or lit by lamps
#if STEP == 2
#include "light_seen.h"
Light light : register(c9);      // one of Luster's own
#else
float4 lamp : register(c9);     // where it is, how far it reaches
float4 fall : register(c10);    // constant, linear, quadratic, casts shadows
float4 colour : register(c11);  // and whether it is shaped
float4 toLamp[4] : register(c12);
float4 toShape[3] : register(c16);
float4 smooth0 : register(c19);
float4 smooth1 : register(c20);
float4 smoothWidth : register(c21);
float4 shear : register(c22);
float4 shape : register(c23);
#endif

float4 At(float2 uv) { return tex2Dlod(Front, float4(uv, 0, 0)); }
float3 Way(float2 uv) { float2 at = ((uv - 0.5) * float2(2, -2) + lens.xy) * float2(across.w, up.w); return across.xyz * at.x + up.xyz * at.y - back.xyz; }
#include "air.h"
float Between(float3 p, float3 q) { return Between(p, q, a.xyz); }
float Here(float3 p)
{
	float much = a.z > 0 ? exp(-max(p.z - a.y, 0) / a.z) : 1;
	[branch] if (b.x > 0)
	{
		float3 at = (p + c.xyz) / (b.y * 8);
		float cloud = tex3Dlod(Clouds, float4(at, 0)).r * 0.6 + tex3Dlod(Clouds, float4(at * 2.7 + 0.31, 0)).r * 0.3 + tex3Dlod(Clouds, float4(at * 6.1 + 0.77, 0)).r * 0.1;
		much *= lerp(1, smoothstep(0.32, 0.68, cloud) * 2, b.x);
	}
	return much * a.x;
}

#if STEP == 0
float4 main(float2 uv : TEXCOORD0, float2 at : VPOS) : COLOR
{
	float ahead = At(uv).a * lens.z;
	float3 way = Way(uv);
	float along = length(way); way /= along;
	float near = 1, far = ahead > 0 ? min(ahead * along, eye.w) : eye.w;
	// only the part that the lamp can reach
	float4 from = float4(eye.xyz, 1);
	float2 x = float2(dot(from, toLamp[0]), dot(way, toLamp[0].xyz)), y = float2(dot(from, toLamp[1]), dot(way, toLamp[1].xyz)), w = float2(dot(from, toLamp[3]), dot(way, toLamp[3].xyz));
	float2 edge[5] = { x, w - x, y, w - y, w };
	for (int i = 0; i < 5; i++)
	{
		float t = -edge[i].x / (abs(edge[i].y) < 1e-7 ? 1e-7 : edge[i].y);
		if (edge[i].y > 0) near = max(near, t); else far = min(far, t);
	}
	float middle = dot(lamp.xyz - eye.xyz, way), off = length(eye.xyz + way * middle - lamp.xyz), reach = lamp.w * lamp.w - off * off;
	if (reach <= 0) return 0;
	reach = sqrt(reach);
	near = max(near, middle - reach); far = min(far, middle + reach);
	if (far <= near) return 0;
	// even steps as seen from the lamp, so there are more where it is bright
	off = max(off, 2);
	float first = atan((near - middle) / off), all = atan((far - middle) / off) - first;
	// all sixteen beginnings are in every square of four by four, which is what the last step takes together
	float2 cell = floor(fmod(at, 4)), half_ = fmod(cell, 2), rest = floor(cell / 2);
	float order = 4 * (2 * abs(half_.x - half_.y) + half_.y) + 2 * abs(rest.x - rest.y) + rest.y;
	float dice = frac((order + 0.5) / 16 + b.z), g = a.w;
	float3 sum = 0;
	[loop] for (int k = 0; k < 64; k++)
	{
		if (k >= lens.w) break;
		float part = tan(first + all * (k + dice) / lens.w), t = clamp(middle + off * part, near, far);
		float3 p = eye.xyz + way * t, to = p - lamp.xyz;
		float4 q = float4(p, 1), on = float4(dot(q, toLamp[0]), dot(q, toLamp[1]), dot(q, toLamp[2]), dot(q, toLamp[3]));
		float2 place = on.xy / on.w;
		float away = length(to), much = saturate(fall.x + fall.y / away + fall.z / (away * away)) * saturate((lamp.w - away) / (0.4 * lamp.w));
		[branch] if (fall.w > 0) much *= tex2Dlod(Shadow, float4(place, on.z / on.w - 0.0002, 0)).x;
		[branch] if (colour.w > 0) much *= uberlight(float3(dot(q, toShape[1]), dot(q, toShape[2]), dot(q, toShape[0])), smooth0.xyz, smooth1.xyz, smoothWidth.xyz, shear.xy, shape, shear.zw);
		float turn = 1 + g * g - 2 * g * dot(to, -way) / away;
		much *= (1 - g * g) / (4 * turn * sqrt(turn)) * Here(p) * off * (1 + part * part) * exp(-Between(eye.xyz, p) - Between(p, lamp.xyz));
		sum += tex2Dlod(Cookie, float4(place, 0, 0)).rgb * much;
	}
	return float4(sum * colour.rgb * tint.rgb * (tint.w * all / lens.w), 0);
}
#elif STEP == 2
// One place in the air for each pixel, where a light of Luster's own gives the most, and the way to the light. A ray says whether it gets there
struct Out { float4 place : COLOR0, way : COLOR1, light : COLOR2; };
Out main(float2 uv : TEXCOORD0, float2 at : VPOS)
{
	Out o = (Out)0;
	float ahead = At(uv).a * lens.z;
	float3 way = Way(uv);
	float along = length(way); way /= along;
	float near = 1, far = ahead > 0 ? min(ahead * along, eye.w) : eye.w;
	bool sun = abs(light.at.w - 1) < 0.5;
	float middle = dot(light.at.xyz - eye.xyz, way), off = max(length(eye.xyz + way * middle - light.at.xyz), max(light.x.w * 0.5, 2));
	float first = atan((near - middle) / off), all = atan((far - middle) / off) - first;
	float thick = max(a.x, 0.1 / far), lost = 1 - exp(-thick * (far - near));
	float2 dice = frac(Dice(at) + float2(b.z, c.w));
	float sum = 0, pick = dice.y, g = a.w;
	Seen found = (Seen)0;
	[loop] for (int k = 0; k < 64; k++)
	{
		if (k >= lens.w) break;
		float u = (k + dice.x) / lens.w, part = tan(first + all * u), t, much;
		if (sun) { t = near - log(1 - u * lost) / thick; much = lost / (thick * exp(-thick * (t - near))); }
		else { t = clamp(middle + off * part, near, far); much = all * off * (1 + part * part); }
		float3 p = eye.xyz + way * t;
		Seen s = See(light, p);
		float away = length(s.middle), turn = 1 + g * g - 2 * g * dot(s.middle, way) / away;
		much *= s.much * (s.round ? 1 : 4 / PI) * abs(dot(cross(s.x, s.y), s.middle)) / (away * away * away);
		much *= (1 - g * g) / (4 * turn * sqrt(turn)) * Here(p) * exp(-Between(eye.xyz, p) - (sun ? 0 : Between(p, light.at.xyz)));
		sum += much;
		bool this_ = much > 0 && pick * sum < much;
		if (this_) { found = s; o.place = float4(p, 1); }
		if (sum > 0) pick = this_ ? pick * sum / max(much, 1e-20) : (pick * sum - much) / max(sum - much, 1e-20);
	}
	if (sum <= 0) return (Out)0;
	o.way = float4(Some(found, light.at.w, frac(Dice(at + 31) + light.more.xy)), 1);
	o.light = float4(light.shine.rgb * tint.rgb * (tint.w * sum / lens.w), 0);
	return o;
}
#else
float4 main(float2 uv : TEXCOORD0) : COLOR
{
	float4 x = tex2Dlod(Picture, float4(uv, 0, 0));
	float ahead = At(uv).a * lens.z, all = 0, far = ahead > 0 ? ahead : 1e5;
	float3 way = Way(uv), light = 0;
	float along = length(way), left = exp(-Between(eye.xyz, eye.xyz + way / along * (ahead > 0 ? min(ahead * along, eye.w) : eye.w)));
	float2 size = c.xy, first = (floor(uv / size - 0.5) - 0.5) * size, part = frac(uv / size - 0.5);
	for (int i = 0; i < 16; i++)
	{
		float2 o = float2(i % 4, i / 4), to = first + o * size, of = saturate(2 - abs(o - 1 - part));
		float there = At(to).a * lens.z;
		float w = of.x * of.y * (1e-3 + saturate(1 - abs((there > 0 ? there : 1e5) - far) / (far * 0.05)));
		light += tex2Dlod(Gathered, float4(to, 0, 0)).rgb * w; all += w;
	}
	return float4(max(x.rgb, 0) * left + light / all + tint.rgb * tint.w * (1 - left), x.a);
}
#endif
