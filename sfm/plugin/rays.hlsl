// Rays through the real scene: its triangles are in a texture, in a tree of boxes. See geometry.h for how
#include "common_ps_fxc.h"
#include "common_flashlight_fxc.h"
sampler In0 : register(s0);
sampler In1 : register(s1);
sampler In2 : register(s2);
sampler In3 : register(s3);
sampler Tree : register(s6);     // boxes, and what is in them. See geometry.h
sampler About : register(s7);    // four texels for each triangle: where it is on its texture and on the light, normals, material
sampler Looks : register(s8);    // the textures of everything, 32 across and 16 down
sampler Light : register(s9);    // the map's own light
sampler Sixes : register(s10);   // light from six sides, for models
sampler Sky : register(s11);
float4 across : register(c0);    // axes of the camera. w: what turns places on the screen into places
float4 up : register(c1);
float4 back : register(c2);
float4 lens : register(c3);      // middle of the screen, how far it sees
float4 eye : register(c4);       // where the camera is, where rays begin in the tree
float4 a : register(c5);         // one over the heights of Tree, About, Light and Sixes
float4 b : register(c6);         // dice, brightness of the map's light, of the sky
float4 c : register(c7);         // how far rays go, how far corners are dark, how bright what shines by itself is, not the first hit
float4 more : register(c8);      // dice: whether to go on. yz: which of the pixels below one of the light, from the middle
float4 lamp : register(c9);      // as in fog.hlsl
float4 fall : register(c10);
float4 colour : register(c11);
float4 toLamp[4] : register(c12);
float4 toShape[3] : register(c16);
float4 smooth0 : register(c19);
float4 smooth1 : register(c20);
float4 smoothWidth : register(c21);
float4 shear : register(c22);
float4 shape : register(c23);

const static float WIDE = 2048;
float4 Texel(sampler s, float i, float high) { float row = floor(i / WIDE); return tex2Dlod(s, float4((i - row * WIDE + 0.5) / WIDE, (row + 0.5) * high, 0, 0)); }

float2 Dice(float2 at)
{
	float3 mix = frac(at.xyx * float3(0.1031, 0.1030, 0.0973));
	mix += dot(mix, mix.yzx + 33.33);
	return frac((mix.xx + mix.yz) * mix.zy);
}

// A normal in one number
float3 Unpack(float f) { float3 q; q.z = floor(f / 65536); f -= q.z * 65536; q.y = floor(f / 256); q.x = f - q.y * 256; return normalize((q - 128) / 127 + float3(0, 0, 1e-5)); }

// The same, finer: a side of an octahedron laid flat
float PackFine(float3 n)
{
	n /= abs(n.x) + abs(n.y) + abs(n.z);
	float2 q = n.z >= 0 ? n.xy : (1 - abs(n.yx)) * (n.xy >= 0 ? 1 : -1);
	q = floor(saturate(q * 0.5 + 0.5) * 4094 + 0.5);
	return q.x + q.y * 4096 + 1;
}
float3 UnpackFine(float f)
{
	f -= 1;
	float2 q; q.y = floor(f / 4096); q.x = f - q.y * 4096; q = q / 2047 - 1;
	float3 n = float3(q, 1 - abs(q.x) - abs(q.y));
	if (n.z < 0) n.xy = (1 - abs(n.yx)) * (n.xy >= 0 ? 1 : -1);
	return normalize(n);
}

#if STEP == 0
// Where the pixels are
float4 main(float2 uv : TEXCOORD0) : COLOR
{
	uv += more.yz;
	float4 here = tex2Dlod(In0, float4(uv, 0, 0));
	if (here.a <= 0) return 0;
	float2 at = ((uv - 0.5) * float2(2, -2) + lens.xy) * float2(across.w, up.w);
	return float4(eye.xyz + (across.xyz * at.x + up.xyz * at.y - back.xyz) * here.a * lens.z, PackFine(normalize(here.xyz)));
}
#elif STEP == 1
// Into any direction, more often straight up, as light comes in on something dull. In1: what is left of the light, if this is not the first time
float4 main(float2 uv : TEXCOORD0, float2 at : VPOS) : COLOR
{
	float4 here = tex2Dlod(In0, float4(uv, 0, 0));
	if (here.w <= 0) return 0;
	float3 n = UnpackFine(here.w), t = normalize(cross(n, abs(n.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0)));
	float2 r = frac(Dice(at) + b.xy);
	float turn = r.x * 6.2832, side = sqrt(r.y);
	float likely = 1;
	[branch] if (c.w > 0)
	{
		// The little that is left is followed less often, and counts for more then
		float4 left = tex2Dlod(In1, float4(uv, 0, 0));
		if (left.a > 1.5) return float4(n, 1); // a mirror has chosen already
		likely = saturate(max(left.r, max(left.g, left.b)) * 1.5 + 0.02);
		if (frac(Dice(floor(at / 8) + 37).x + more.x) > likely) return 0;
	}
	return float4(normalize((t * cos(turn) + cross(n, t) * sin(turn)) * side + n * sqrt(1 - r.y)), likely);
}
#elif STEP == 2 || STEP == 7
bool Inside(float3 box, float3 scale, float3 shift, float reach)
{
	float3 y = floor(box / 4096), x = (box - y * 4096) * scale + shift;
	y = y * scale + shift;
	float3 low = min(x, y), high = max(x, y);
	float near = max(low.x, max(low.y, low.z)), far = min(high.x, min(high.y, high.z));
	return near <= far && far > 0 && near < reach;
}
// Along each ray to the first triangle. In0: from where, In1: which way. Gives its number, the place on it, and how far. Models that stand in the map add 1 and the row of their lights to the first part of the place
float4 main(float2 uv : TEXCOORD0, float2 at : VPOS) : COLOR
{
	float4 from = tex2Dlod(In0, float4(uv, 0, 0)), way = tex2Dlod(In1, float4(uv, 0, 0));
	if (from.w <= 0 || way.w <= 0) return float4(-2, 0, 0, 0);
	float3 d = abs(way.xyz) < 1e-6 ? 1e-6 : way.xyz, o = from.xyz + UnpackFine(from.w) * (0.03 + length(from.xyz - eye.xyz) * 0.002), inv = 1 / d;
	#if STEP == 7
	o += normalize(way.xyz) * (way.w - 1); // hair counts the hair close to it by itself
	// Only whether there is anything before the light, so it needs to remember nothing
	#define REACH c.x
	#define FOUND now = 6e7; // more than DONE
	#else
	float4 hit = float4(-1, 0, 0, c.x);
	#define REACH hit.w
	#define FOUND hit = float4(-1 - e.w, six + u * 0.999, v, s);
	#endif
	float now = eye.w, then = 0, six = 0;
	const float3 d0 = d, o0 = o;
	float3 low0 = 0, step0 = 1, shift = 0, scale = 1; // the grid of the boxes: that of the whole scene, and how far along the ray its lines are
	[loop] for (int i = 0; i < 12; i++)
	{
		[loop] for (int k = 0; k < 250; k++)
		{
			if (now > 1.5e7)
			{
				if (now > 2.5e7) break;
				now = then; six = 0; // back from a model
				d = d0; o = o0; inv = 1 / d;
				shift = (low0 - o) * inv; scale = step0 * inv;
			}
			float4 e = Texel(Tree, now, a.x), f = Texel(Tree, now + 1, a.x), g = Texel(Tree, now + 2, a.x); // together they take hardly longer than one
			[branch] if (e.w >= 0)
			{
				// what is in a box comes right after it, and often that is a box again
				if (!Inside(e.xyz, scale, shift, REACH)) now = e.w;
				else if (f.w < 0) now += 1;
				else if (!Inside(f.xyz, scale, shift, REACH)) now = f.w;
				else if (g.w < 0) now += 2;
				else now = Inside(g.xyz, scale, shift, REACH) ? now + 3 : g.w;
			}
			else if (e.w > -0.4)
			{
				if (e.w > -0.2) now = e.x;
				else
				{
					if (six <= 0) { low0 = e.xyz; step0 = f.xyz; }
					shift = (e.xyz - o) * inv; scale = f.xyz * inv;
					now += 2;
				}
			}
			else if (e.w > -0.75)
			{
				float3 h = cross(f.xyz, g.xyz);
				then = now + 3; six = e.y + 1; now = e.x;
				o = float3(dot(f.xyz, o0) + f.w, dot(g.xyz, o0) + g.w, dot(h, o0) + e.z);
				d = float3(dot(f.xyz, d0), dot(g.xyz, d0), dot(h, d0));
				d = abs(d) < 1e-6 ? 1e-6 : d;
				inv = 1 / d;
			}
			else
			{
				float3 p = cross(d, g.xyz), t = o - e.xyz;
				float one = 1 / dot(f.xyz, p);
				float3 q = cross(t, f.xyz);
				float u = dot(t, p) * one, v = dot(d, q) * one, s = dot(g.xyz, q) * one;
				bool there = u >= 0 && v >= 0 && u + v <= 1 && s > 0 && s < REACH;
				[branch] if (there && f.w > 0)
				{
					// What is half there stops half of the rays
					float4 l = Texel(About, (-1 - e.w) * 4, a.y), m = Texel(About, (-1 - e.w) * 4 + 1, a.y);
					float2 on = l.xy * (1 - u - v) + l.zw * u + m.xy * v, tile = float2(f.w - 1 - floor((f.w - 1) / 32) * 32, floor((f.w - 1) / 32));
					there = tex2Dlod(Looks, float4((tile + clamp(frac(on), 0.002, 0.998)) / float2(32, 16), 0, 0)).a > frac(Dice(at + 71).x + b.x + now * 0.618034);
				}
				if (there) FOUND
				now += 3; // past the end, if it was the last thing to look for
			}
		}
		if (now > 2.5e7) break;
	}
	#if STEP == 7
	return now > 5e7 ? 0 : -1;
	#else
	return hit;
	#endif
}
#elif STEP == 3
// What is there. In0: hits, In1: which way, In2: what is left of the light so far, In3: from where
struct Out { float4 place : COLOR0; float4 left : COLOR1; float4 light : COLOR2; };
Out main(float2 uv : TEXCOORD0)
{
	Out x = (Out)0;
	float4 hit = tex2Dlod(In0, float4(uv, 0, 0)), way = tex2Dlod(In1, float4(uv, 0, 0));
	float3 left = c.w > 0 ? tex2Dlod(In2, float4(uv, 0, 0)).rgb / max(way.w, 0.02) : 1;
	if (hit.x < -1.5) return x;
	[branch] if (hit.x < 0)
	{
		float3 sky = texCUBElod(Sky, float4(way.xyz, 0)).rgb;
		x.light.rgb = sky * sky * b.w * left;
		return x;
	}
	float i = floor(hit.x + 0.5) * 4;
	float4 p = Texel(About, i, a.y), q = Texel(About, i + 1, a.y), r = Texel(About, i + 2, a.y), s = Texel(About, i + 3, a.y);
	float stands = floor(hit.y);
	hit.y = (hit.y - stands) / 0.999;
	float3 w = float3(1 - hit.y - hit.z, hit.yz);
	float2 t = p.xy * w.x + p.zw * w.y + q.xy * w.z, l = q.zw * w.x + r.xy * w.y + r.zw * w.z;
	float3 n = normalize(Unpack(s.x) * w.x + Unpack(s.y) * w.y + Unpack(s.z) * w.z);
	[branch] if (stands > 0)
	{
		l.x = stands - 1;
		float3 g = tex2Dlod(Sixes, float4(6.5 / 8, (l.x + 0.5) * a.w, 0, 0)).xyz, h = tex2Dlod(Sixes, float4(7.5 / 8, (l.x + 0.5) * a.w, 0, 0)).xyz;
		n = g * n.x + h * n.y + cross(g, h) * n.z;
	}
	float kind = floor(s.w), about = floor((s.w - kind) * 8 + 0.5); // 1: shines by itself, 2: bumps with shadows, 4: six lights
	float2 tile = float2(kind - floor(kind / 32) * 32, floor(kind / 32));
	float4 look = tex2Dlod(Looks, float4((tile + clamp(frac(t), 0.002, 0.998)) / float2(32, 16), 0, 0));
	look.rgb *= look.rgb;
	float3 light;
	[branch] if (about >= 4)
	{
		about -= 4;
		float3 m = n * n, y = (n < 0) + float3(0, 2, 4);
		light = tex2Dlod(Sixes, float4((y.x + 0.5) / 8, (l.x + 0.5) * a.w, 0, 0)).rgb * m.x + tex2Dlod(Sixes, float4((y.y + 0.5) / 8, (l.x + 0.5) * a.w, 0, 0)).rgb * m.y + tex2Dlod(Sixes, float4((y.z + 0.5) / 8, (l.x + 0.5) * a.w, 0, 0)).rgb * m.z;
	}
	else
		light = l.x < 0 ? 0 : tex2Dlod(Light, float4(l.x / 1024, l.y * a.z, 0, 0)).rgb;
	if (dot(n, way.xyz) > 0) n = -n;
	x.left = float4(left * look.rgb, 1);
	x.light = float4(x.left.rgb * (light * b.z * (about >= 2 ? 1.73 : 1) + (frac(about / 2) > 0 ? look.a * c.z : 0)), saturate(1 - hit.w / c.y));
	[branch] if (about > 2.5)
	{
		// Goes on from a mirror as if nothing had been there
		x.left = float4(left * look.rgb, 2);
		x.light = float4(0, 0, 0, x.light.a);
		n = reflect(way.xyz, n);
	}
	x.place = float4(tex2Dlod(In3, float4(uv, 0, 0)).xyz + way.xyz * hit.w, PackFine(n));
	return x;
}
#elif STEP == 4
// The light of one lamp. In0: places, In1: what is left
sampler Shadow : register(s4);
sampler Cookie : register(s5);
float4 main(float2 uv : TEXCOORD0) : COLOR
{
	float4 here = tex2Dlod(In0, float4(uv, 0, 0));
	if (here.w <= 0 || tex2Dlod(In1, float4(uv, 0, 0)).a > 1.5) return 0;
	float3 n = UnpackFine(here.w), to = lamp.xyz - here.xyz;
	float away = length(to), much = saturate(dot(n, to) / away) * saturate(fall.x + fall.y / away + fall.z / (away * away)) * saturate((lamp.w - away) / (0.4 * lamp.w));
	float4 q = float4(here.xyz, 1), on = float4(dot(q, toLamp[0]), dot(q, toLamp[1]), dot(q, toLamp[2]), dot(q, toLamp[3]));
	if (on.w <= 0 || much <= 0) return 0;
	float2 place = on.xy / on.w;
	if (max(abs(place.x - 0.5), abs(place.y - 0.5)) > 0.5) return 0;
	[branch] if (fall.w > 0) much *= tex2Dlod(Shadow, float4(place, on.z / on.w - 0.0003, 0)).x;
	[branch] if (colour.w > 0) much *= uberlight(float3(dot(q, toShape[1]), dot(q, toShape[2]), dot(q, toShape[0])), smooth0.xyz, smooth1.xyz, smoothWidth.xyz, shear.xy, shape, shear.zw);
	return float4(tex2Dlod(Cookie, float4(place, 0, 0)).rgb * colour.rgb * tex2Dlod(In1, float4(uv, 0, 0)).rgb * much, 0);
}
#elif STEP == 5
// A texture into its place among the others. eye: its tint and how solid it is, a: how it is turned, b: how much of its height it goes on for
float4 main(float2 uv : TEXCOORD0) : COLOR
{
	uv = uv * 2 - 1;
	uv = 0.5 + 0.5 * float2(dot(uv, a.xy), dot(uv, a.zw));
	uv.y = min(uv.y * b.x, 0.999);
	float4 x = tex2D(In0, uv);
	return float4(sqrt((x.rgb < 0.04045 ? x.rgb / 12.92 : pow((x.rgb + 0.055) / 1.055, 2.4)) * eye.rgb), x.a * eye.w);
}
#else
// Adds light from further on. The shade in corners is that of the first hit
float4 main(float2 uv : TEXCOORD0) : COLOR { return float4(tex2Dlod(In0, float4(uv, 0, 0)).rgb, 0); }
#endif
