// Lights of Luster's own, as Blender's are. What they give without anything in the way is worked out exactly, a ray to some place on each of them says
// whether it gets there, and all samples together make the soft edge of the shadow
sampler Places : register(s0);   // where the pixels are and how they lie, as in rays.hlsl
sampler Colours : register(s1);  // of the textures. For light that comes from another surface: what is left of it
sampler Mirrors : register(s2);  // as in reflect.hlsl
sampler Coats : register(s3);
sampler Matrix : register(s4);   // see shine.h
sampler Much : register(s5);
float4 a : register(c0);         // dice, how shiny SFM's own materials are, how rough
float4 eye : register(c1);       // where the camera is, how many lights there are
float4 air : register(c3);       // fog
float4 b : register(c2);         // one more of the dice
#include "light_seen.h"
#include "air.h"
Light light[16] : register(c8);

float3 UnpackFine(float f)
{
	f -= 1;
	float2 q; q.y = floor(f / 4096); q.x = f - q.y * 4096; q = q / 2047 - 1;
	float3 n = float3(q, 1 - abs(q.x) - abs(q.y));
	if (n.z < 0) n.xy = (1 - abs(n.yx)) * (n.xy >= 0 ? 1 : -1);
	return normalize(n);
}
float Most(float3 x) { return max(x.r, max(x.g, x.b)); }

float3 Edge(float3 p, float3 q)
{
	// angle / sine / two pi, without losing the small ones
	float x = dot(p, q), y = abs(x), v = (0.8543985 + (0.4965155 + 0.0145206 * y) * y) / (3.4175940 + (4.1616724 + y) * y);
	return cross(p, q) * (x > 0 ? v : 0.5 / sqrt(max(1 - x * x, 1e-7)) - v);
}
// How much of a ball is above the horizon, by the height of its middle and how much of the sky it fills
float Above(float z, float much)
{
	much = clamp(much, 1e-7, 0.9999);
	float k = 1 - z * z / much;
	[branch] if (k <= 0) return max(z, 0) * much;
	float rest = 1 / much - 1;
	return saturate(((z * acos(clamp(-z * sqrt(rest / max(1 - z * z, 1e-6)), -1, 1)) - sqrt(k * rest)) * much + atan(sqrt(k / max(rest, 1e-7)))) / PI);
}
// The part of a cosine lobe a shape fills. m: turns places into those of the lobe
float Part(Seen s, float3x3 m)
{
	float3 middle = mul(m, s.middle), x = mul(m, s.x), y = mul(m, s.y), sum = 0;
	[branch] if (s.round)
	{
		const int SIDES = 12;
		const float OUT = 1.0235; // so that it is as large as the ellipse
		float3 last = normalize(middle + x * OUT);
		[unroll] for (int i = 1; i <= SIDES; i++)
		{
			float2 turn; sincos(2 * PI * i / SIDES, turn.y, turn.x);
			float3 now = normalize(middle + (x * turn.x + y * turn.y) * OUT);
			sum += Edge(last, now); last = now;
		}
	}
	else
	{
		float3 c0 = normalize(middle + x + y), c1 = normalize(middle - x + y), c2 = normalize(middle - x - y), c3 = normalize(middle + x - y);
		sum = Edge(c0, c1) + Edge(c1, c2) + Edge(c2, c3) + Edge(c3, c0);
	}
	float all = length(sum);
	return Above(sum.z / max(all, 1e-9) * (dot(sum, middle) < 0 ? -1 : 1), all);
}
float3x3 Cosine(float3 n) { float3 s, t; Basis(n, s, t); return float3x3(s, t, n); }

struct Out { float4 way : COLOR0, light : COLOR1; };
#if STEP == 0
// What one light gives a pixel, and the way to it. That is as long as the ray to it has to be
// whole: what it throws back of everything around it
float3 Shine(Seen s, float3 n, float3 v, float3 straight, float rough, out float3 whole)
{
	float nv = saturate(dot(n, v));
	float2 at = float2(rough, sqrt(1 - nv)) * (31.0 / 32) + 0.5 / 32;
	float4 m = tex2Dlod(Matrix, float4(at, 0, 0)), much = tex2Dlod(Much, float4(at, 0, 0));
	float3 x = normalize(v - n * dot(n, v) + float3(1e-5, 0, 0)), y = cross(n, x);
	float3x3 turn = mul(float3x3(m.x, 0, m.y, 0, 1, 0, m.z, 0, m.w), float3x3(x, y, n));
	float3 once = straight * much.x + much.y, average = straight + (1 - straight) / 21;
	float lost = 1 - much.x - much.y;
	whole = once * (1 + average * lost / (1 - average * lost)); // also what bounces more than once in the roughness
	return whole * Part(s, turn);
}
// Hair as SFMHair's own shader does it: reflected, straight through, once around inside, and from hair to hair
float3 Hair(float4 own, float4 more, float3 colour, float3 v, float3 l, float wide)
{
	float3 t = float3(more.xy * 2 - 1, 0), f = own.rgb * 2 - 1, s = -log(max(colour, 1e-4)) / 3.3;
	t.z = 1 - abs(t.x) - abs(t.y);
	if (t.z < 0) t.xy = (1 - abs(t.yx)) * (t.xy >= 0 ? 1 : -1);
	t = normalize(t);
	float rough = sqrt(pow(max((own.a - 0.1) / 0.9, 0.03), 2) + wide * wide), shine = (more.a - 0.1) * 10;
	float sl = dot(t, l), sv = dot(t, v), vl = dot(v, l), cv2 = max(1 - sv * sv, 1e-3), cl2 = max(1 - sl * sl, 1e-3), icv = rsqrt(cv2), icl = rsqrt(cl2), cl = cl2 * icl;
	float cphi = clamp((vl - sl * sv) * icl * icv, -1, 1), chalf = sqrt(0.5 + 0.5 * cphi), cd = sqrt(saturate(0.5 + 0.5 * (cl * cv2 * icv + sl * sv)));
	float n = -log(clamp((more.b + 3 * dot(f, l)) * 2.1 - 0.2, 0.05, 1)) / 0.4 * (0.15 + 0.85 * cl) + 0.9; n /= 1 + 0.07 * n;
	float sum = sl + sv, xr = (sum + 0.09) / rough, xt = (sum - 0.035) / (0.5 * rough + 0.03), xb = (sum - 0.14) / (2 * rough);
	float k = 1 - cd * chalf, k2 = k * k, g = 1 - cd, g2 = g * g;
	float r = exp(-0.5 * xr * xr - n) * 0.41 / (2.5066 * rough) * chalf * (0.0465 + 0.9535 * k2 * k2 * k);
	float tt = exp(-0.5 * xt * xt - 3.65 * cphi - 3.96 - n) * (0.86 / (2.5066 * (0.5 * rough + 0.03))) * (1 - g2);
	float trt = exp(-0.5 * xb * xb + 12.25 * cphi - 11.92 - n) / (2.5066 * 2 * rough) * (0.064 + 0.45 * g2 * (1 - g2));
	float cone = saturate(1 - sum * sum * 0.55), around = saturate(saturate(0.92 * dot(normalize(f + 1e-4), l) + 0.08) + saturate(-vl) * exp(-n)) * 0.86 * (0.27 + 0.76 * cone * cone);
	float3 tint = exp(s * s * (-1.87 * rsqrt(1 - 0.416 * sv * sv)));
	return PI * (r * shine * light[0].more.y + tint * (tt + tint * trt * shine) * light[0].more.y) + exp(-s * (3.3 + 0.5 * min(n, 2.4)) - 0.2 * n) * around * light[0].more.x;
}
Out main(float2 uv : TEXCOORD0, float2 at : VPOS)
{
	Out o = (Out)0;
	float4 here = tex2Dlod(Places, float4(uv, 0, 0)), look = tex2Dlod(Colours, float4(uv, 0, 0));
	if (here.w <= 0 || Most(look.rgb) < 0.005) return o;
	float3 n = UnpackFine(here.w), colour = saturate((look.rgb - 0.01) / 0.98), v = normalize(eye.xyz - here.xyz);
	Light l = light[0];
	Seen s = See(l, here.xyz);
	[branch] if (s.much > 0)
	{
		colour *= colour;
		float4 own = tex2Dlod(Mirrors, float4(uv, 0, 0));
		float4 more = tex2Dlod(Coats, float4(uv, 0, 0)); bool hair = more.a > 0.05 && more.a < 0.45;
		float3 coat = more.rgb, straight = own.a > 0.05 ? own.rgb * own.rgb : a.z * 0.08;
		float rough = own.a > 0.05 ? saturate((own.a - 0.1) / 0.9) : a.w; float3 whole = 0;
		if (own.a <= 0.05) coat = 0;
		[branch] if (hair)
		{
			float3 to = normalize(s.middle);
			o.light.rgb = Part(s, Cosine(to)) * Hair(own, more, colour, v, to, 0.3 * (length(s.x) + length(s.y)) / length(s.middle));
		}
		else
		{
		float3 shines = Shine(s, n, v, straight, rough, whole);
		o.light.rgb = colour * l.more.x * (1 - saturate(Most(whole))) * Part(s, Cosine(n)) + l.more.y * shines; // what is thrown back isn't left for the colour
		[branch] if (coat.x > 0)
		{
			shines = coat.x * Shine(s, n, v, coat.z, coat.y, whole);
			o.light.rgb = o.light.rgb * (1 - coat.x * saturate(whole.x)) + l.more.y * shines;
		}
		}
		if (hair) o.way.w = 0.9;
		o.light.rgb *= l.shine.rgb * s.much * (air.x > 0 && abs(l.at.w - 1) > 0.5 ? exp(-Between(here.xyz, l.at.xyz, air.xyz)) : 1); // a sun already stands for what gets here
	}
	if (Most(o.light.rgb) > 1e-5) o.way = float4(Some(s, l.at.w, frac(Dice(at) + a.xy)), 1 + o.way.w); else o.way = 0;
	return o;
}
#elif STEP == 1
// For light from one surface to the next: one of the lights for each pixel, a bright one more often
Out main(float2 uv : TEXCOORD0, float2 at : VPOS)
{
	Out o = (Out)0;
	float4 here = tex2Dlod(Places, float4(uv, 0, 0)), left = tex2Dlod(Colours, float4(uv, 0, 0));
	if (here.w <= 0 || left.a > 1.5) return o;
	float3 n = UnpackFine(here.w), colour = 0;
	float pick = frac(Dice(at + 19).x + b.x), all = 0, taken = 0;
	float kind = 0; Seen found = (Seen)0;
	[unroll] for (int i = 0; i < 16; i++)
	{
		[branch] if (i < eye.w)
		{
			// About how much it gives is enough to choose by
			Seen s = See(light[i], here.xyz);
			float area = length(s.x) * length(s.y) * PI, far = length(s.middle);
			float much = Most(light[i].shine.rgb) * light[i].more.x * s.much * area / (PI * far * far + area) * (saturate(dot(s.middle, n) / far) + 0.05);
			all += much;
			if (much > 0)
			{
				if (pick * all < much) { pick = pick * all / much; taken = much; found = s; colour = light[i].shine.rgb * light[i].more.x * s.much; kind = light[i].at.w; if (air.x > 0 && abs(kind - 1) > 0.5) colour *= exp(-Between(here.xyz, light[i].at.xyz, air.xyz)); }
				else pick = (pick * all - much) / max(all - much, 1e-20);
			}
		}
	}
	[branch] if (taken > 0)
	{
		o.light.rgb = colour * left.rgb * Part(found, Cosine(n)) * all / taken;
		o.way = float4(Some(found, kind, frac(Dice(at) + a.xy)), 1);
	}
	return o;
}
#else
// Of that, what nothing is in the way of. Places: what the rays have hit
float4 main(float2 uv : TEXCOORD0) : COLOR
{
	float hit = tex2Dlod(Places, float4(uv, 0, 0)).x;
	return hit > -1.5 && hit < -0.5 ? float4(tex2Dlod(Colours, float4(uv, 0, 0)).rgb, 0) : 0;
}
#endif
